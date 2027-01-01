#include <dlfcn.h>
#include <fontconfig/fontconfig.h>
#include <pango/pangocairo.h>
#include <numeric>
#include <vector>
#include "test.h"
#ifdef PDF_FIXTURE_DIR
#include <huxerui/pdf/document.h>
#endif

namespace {
bool HasVariableFont(const char* family) {
  auto* pattern = FcPatternBuild(nullptr, FC_FAMILY, FcTypeString, family,
                                 FC_VARIABLE, FcTypeBool, FcTrue, nullptr);
  auto* fields = FcObjectSetBuild(FC_FAMILY, nullptr);
  auto* fonts = FcFontList(nullptr, pattern, fields);
  const bool found = fonts && fonts->nfont > 0;
  if (fonts) FcFontSetDestroy(fonts);
  FcObjectSetDestroy(fields);
  FcPatternDestroy(pattern);
  return found;
}

void RenderWeights(const char* family, const char* text) {
  std::cout << family << '\n';
  int previous = 0;
  for (auto weight : {PANGO_WEIGHT_NORMAL, PANGO_WEIGHT_MEDIUM, PANGO_WEIGHT_SEMIBOLD}) {
    std::vector<unsigned char> pixels(512 * 64);
    auto* surface = cairo_image_surface_create_for_data(pixels.data(), CAIRO_FORMAT_A8, 512, 64, 512);
    auto* cr = cairo_create(surface);
    auto* layout = pango_cairo_create_layout(cr);
    auto* font = pango_font_description_new();
    pango_font_description_set_family(font, family);
    pango_font_description_set_absolute_size(font, 32 * PANGO_SCALE);
    pango_font_description_set_weight(font, weight);
    pango_layout_set_font_description(layout, font);
    pango_layout_set_text(layout, text, -1);
    CHECK(pango_layout_get_unknown_glyphs_count(layout) == 0);
    pango_cairo_show_layout(cr, layout);
    CHECK(cairo_status(cr) == CAIRO_STATUS_SUCCESS);
    cairo_surface_flush(surface);
    pango_font_description_free(font);
    g_object_unref(layout);
    cairo_destroy(cr);
    cairo_surface_destroy(surface);

    const int ink = std::accumulate(pixels.begin(), pixels.end(), 0);
    auto* digest = g_compute_checksum_for_data(G_CHECKSUM_SHA256, pixels.data(), pixels.size());
    std::cout << weight << ' ' << ink << ' ' << digest << '\n';
    g_free(digest);
    CHECK(ink > previous);
    previous = ink;
  }
}
} // namespace

int main() { return Run([] {
#ifdef PDF_FIXTURE_DIR
  const auto doc = huxerui::pdf::PdfDocument::Open(PDF_FIXTURE_DIR "/sample.pdf");
  CHECK(doc.Text(0).find("中文") != std::string::npos);
  CHECK(doc.Render(0, {.width = 300}).height == 400);
#endif
  Dl_info provider{};
  CHECK(dladdr(dlsym(RTLD_DEFAULT, "FT_Load_Glyph"), &provider));
  std::cerr << "FT_Load_Glyph from " << provider.dli_fname << '\n';
  if (HasVariableFont("Noto Sans CJK SC"))
    RenderWeights("Noto Sans CJK SC", "中文字体渲染测试 正文标题");
  else if (HasVariableFont("Noto Sans"))
    RenderWeights("Noto Sans", "Regular Medium SemiBold");
  else
    std::cout << "No variable font (Noto Sans CJK SC or Noto Sans)\n";
  CHECK(std::string(provider.dli_fname).find("libfreetype.so") != std::string::npos);
}); }
