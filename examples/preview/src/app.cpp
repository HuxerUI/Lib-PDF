#include <huxerui/huxerui.h>
#include <huxerui/pdf.h>
#include <pdf_demo_resources.h>
#include "app.h"

#include <algorithm>
#include <vector>

using namespace huxerui;
using namespace huxerui::pdf;

namespace {

#ifndef PDF_PREVIEW_VERSION
#define PDF_PREVIEW_VERSION "0.0.0"
#endif
#ifndef PDF_PREVIEW_PLATFORM
#define PDF_PREVIEW_PLATFORM "Unknown"
#endif

/// Full identity as one literal so packaged binaries can be grepped for it.
constexpr std::string_view kBuildLabel = "v" PDF_PREVIEW_VERSION " · " PDF_PREVIEW_PLATFORM;

/// Short identity shown under the title: version and build platform.
std::string BuildLabel() {
  return std::string(kBuildLabel);
}

#ifdef PDF_PREVIEW_MOBILE_SMOKE
void ReportMobileSmoke(const ApplicationHandle& application, const PdfSnapshot& snapshot) {
  if (snapshot.status != PdfStatus::Ready || !snapshot.output || !snapshot.output->image.HasValue()) return;
  const File result(application.Directories().cache_directory, "pdf-preview-result.txt");
  if (result.Exists()) return;
  const auto& image = snapshot.output->image;
  (void)result.WriteString(std::string("The PDF field guide|") +
      std::to_string(snapshot.metadata ? snapshot.metadata->pages : 0) + "|" +
      std::to_string(snapshot.output->page) + "|" +
      std::to_string(image.PixelWidth()) + "x" + std::to_string(image.PixelHeight()) + "|" + BuildLabel());
}
#else
void ReportMobileSmoke(const ApplicationHandle&, const PdfSnapshot&) {}
#endif

Task<void> InspectPage(PdfSession session, int page, std::string query,
                      State<std::string> text, State<std::size_t> matches, State<std::string> notice) {
  auto extracted = co_await session.ReadTextAsync(page);
  if (!extracted.Succeeded()) { notice = extracted.Error().message; co_return; }
  auto preview = std::move(extracted).Value();
  if (preview.size() > 12000) {
    std::size_t end = 12000;
    while ((static_cast<unsigned char>(preview[end]) & 0xC0) == 0x80) --end;
    preview.resize(end);
    preview += "\n\n[Text preview truncated]";
  }
  text = std::move(preview);
  auto found = co_await session.SearchAsync(page, query);
  if (found.Succeeded()) { matches = found->size(); notice = query.empty() ? "Ready" : "Search complete"; }
  else { notice = found.Error().message; }
}

Task<void> ChooseDocument(std::shared_ptr<FilePicker> picker, State<PdfSource> source, State<PdfOptions> options,
                          float page_width, State<std::string> name, State<bool> choosing, State<std::string> notice) {
  choosing = true;
  try {
    auto selected = co_await picker->OpenFileAsync({.name = "PDF documents", .extensions = {"pdf"}, .content_types = {"application/pdf"}});
    if (selected) {
      name = selected->Name();
      source = PdfSource(*selected); // The library retains the grant and reads it with the input limit.
      options = PdfOptions{.page_width = page_width};
      notice = "Opening document...";
    } else { notice = "Open canceled"; }
  } catch (const std::exception& error) { notice = error.what(); }
  choosing = false;
}

[[huxerui::composable]] View Workspace(State<bool> dark) {
  const bool compact = UseViewportClass() != ViewportClass::Expanded;
  const float page_width = compact ? 330.0F : 600.0F;
  auto source = UseState(PdfSource(pdf_demo::raw::guide_pdf));
  auto options = UseState(PdfOptions{.page_width = page_width});
  auto session = UsePdf(source, options);
  const auto snapshot = session.Snapshot();
  auto name = UseState(std::string("HuxerUI PDF field guide.pdf"));
  auto query = UseState(TextEditingValue::FromText("PDF"));
  auto applied_query = UseState(std::string{});
  auto password = UseState(TextEditingValue{});
  auto page_text = UseState(std::string{});
  auto matches = UseState(std::size_t{0});
  auto notice = UseState(std::string("Loading sample..."));
  auto choosing = UseState(false);
  auto show_text = UseState(false);
  const auto tasks = UseTaskScope();
  const auto picker = UseService<FilePicker>();
  const auto application = UseApplication();
  ReportMobileSmoke(application, snapshot);
  const auto image = snapshot.output ? snapshot.output->image : ImageAsset{};
  const std::string requested_query = applied_query;

  Lifecycle([=] {
    TaskHandle request;
    if (snapshot.output && snapshot.status == PdfStatus::Ready)
      request = tasks.Launch(InspectPage(session, snapshot.output->page, requested_query, page_text, matches, notice));
    return [request] { request.Cancel(); };
  }, image, requested_query, snapshot.status);

  const PdfOptions intent = options;
  const bool pending_display = snapshot.output && (snapshot.output->page != intent.page || snapshot.output->zoom != intent.zoom
      || snapshot.output->rotation != intent.rotation || snapshot.output->annotations != intent.annotations);
  const bool busy = choosing || snapshot.status == PdfStatus::Loading || snapshot.status == PdfStatus::Rendering
      || (snapshot.status == PdfStatus::Ready && pending_display);
  const bool ready = snapshot.status == PdfStatus::Ready && !busy;
  const bool needs_password = snapshot.error && snapshot.error->code == PdfErrorCode::Password;
  const auto& theme = UseTheme();
  const auto search = [=] { if (ready) applied_query = query->text; };
  const auto open_document = [=] {
    tasks.Launch(ChooseDocument(picker, source, options, page_width, name, choosing, notice));
  };
  const auto load_sample = [=](bool journal) {
    source = journal ? PdfSource(pdf_demo::raw::atlas_pdf) : PdfSource(pdf_demo::raw::guide_pdf);
    options = PdfOptions{.page_width = page_width, .reload = options->reload + 1};
    name = journal ? "The Open Road.pdf" : "HuxerUI PDF field guide.pdf";
    query = TextEditingValue::FromText(journal ? "" : "PDF");
    show_text = false;
    applied_query = std::string{};
  };
  const auto toggle_theme = [dark] { dark = !dark; };

  View page = snapshot.output ? PdfPage(session).With(Frame{
      .width = image.IntrinsicSize().width, .height = image.IntrinsicSize().height}) :
      Text(busy ? "Preparing your document..." : "Open a PDF to get started.").With(Padding(32.0F));
  const auto make_page_panel = [&] {
    if (compact)
      return View(ScrollView(std::move(page)).ScrollAxis(Axis::Horizontal)
          .With(ScrollBar{}, Background(theme.colors.surface_container_low), CornerRadius(12.0F)));
    View horizontal_page = ScrollView(std::move(page)).ScrollAxis(Axis::Horizontal).With(ScrollBar{});
    return View(ScrollView(std::move(horizontal_page))
        .With(Grow{}, ScrollBar{}, Background(theme.colors.surface_container_low), CornerRadius(12.0F)));
  };
  View page_panel = make_page_panel();
  View details = Column{
    Text(snapshot.metadata && !snapshot.metadata->title.empty() ? snapshot.metadata->title : name, TextRole::Title),
    Text(snapshot.metadata && !snapshot.metadata->author.empty() ? "By " + snapshot.metadata->author : "Author not specified"),
    Text(snapshot.metadata ? std::to_string(snapshot.metadata->pages) + " pages" : "No document loaded"),
    Text(snapshot.output ? std::to_string(static_cast<int>(snapshot.output->size.width)) + " x " +
        std::to_string(static_cast<int>(snapshot.output->size.height)) + " pt" : ""),
    Text("Rotation: " + std::to_string(static_cast<int>(intent.rotation) * 90) + "°"),
    Divider(),
    TextField(query).Label("Find text").Placeholder("Search this page")
        .OnChanged([query](const TextEditingValue& value) { query = value; }).OnSubmitted(search).With(Enabled{ready}),
    Button("Search").OnClick(search).With(Enabled{ready}),
    Text(requested_query.empty() ? "Enter a query to find text." : std::to_string(matches) +
        (matches == 1 ? " match" : " matches") + " for \"" + requested_query + "\" on this page."),
  }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch));
  View inspector = show_text ?
      SelectionArea(Text(page_text->empty() ? "No extractable text on this page." : page_text.Get())).Key("page-text-preview") : details;
  View inspector_tabs = SegmentedButton({"Document", "Page text"}, show_text ? 1 : 0)
      .OnChanged([show_text](std::size_t index) { show_text = index == 1; });
  View inspector_panel = compact ?
      View(Column{inspector_tabs, std::move(inspector)}.With(Padding(18.0F), Spacing(18.0F),
          Background(theme.colors.surface), CornerRadius(12.0F), CrossAlign(CrossAxisAlignment::Stretch))) :
      View(Column{inspector_tabs, ScrollView(std::move(inspector)).With(Grow{}, ScrollBar{})}
          .With(Frame{.width = 302.0F}, Padding(18.0F), Spacing(18.0F), Background(theme.colors.surface),
              CornerRadius(12.0F), CrossAlign(CrossAxisAlignment::Stretch)));

  View unlock = needs_password ? View(Flow{
    TextField(password).Label("Document password").Secure()
        .OnChanged([password](const TextEditingValue& value) { password = value; }).With(Grow{}, Enabled{!busy}),
    Button("Unlock").OnClick([=] {
      options.Update([&](PdfOptions& next) { next.open.password = password->text; ++next.reload; });
      password = TextEditingValue{};
    }).With(Enabled{!busy}),
  }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Center))) : View{};

  std::string status = snapshot.error ? snapshot.error->message : notice;
  if (snapshot.status == PdfStatus::Loading) status = "Opening document...";
  if (snapshot.status == PdfStatus::Rendering || pending_display) status = "Preparing page...";
  const std::string build_label = BuildLabel();
  View title_block = Column{
      Text(pdf_demo::strings::title, TextRole::Title),
      Text(name.Get(), TextRole::Label).With(Foreground(theme.colors.on_surface_variant)),
  }.With(Spacing(4.0F));
  const auto tool = [&](StringVariant label) {
    return Button(std::move(label)).With(Background(theme.colors.surface), Foreground(theme.colors.on_surface));
  };
  View header = compact ?
      View(Column{
          std::move(title_block),
          Flow{
              Button("Open PDF").OnClick(open_document).With(Enabled{!busy && picker && picker->CanOpenFiles()}),
              tool("Load sample").OnClick([=] { load_sample(false); }).With(Enabled{!busy}),
              Button("Travel journal").OnClick([=] { load_sample(true); }).With(Enabled{!busy}),
              tool(dark ? "Light theme" : "Dark theme").OnClick(toggle_theme),
          }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
      }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))) :
      View(Row{
          std::move(title_block).With(Grow{}),
          Button("Open PDF").OnClick(open_document).With(Enabled{!busy && picker && picker->CanOpenFiles()}),
          tool("Load sample").OnClick([=] { load_sample(false); }).With(Enabled{!busy}),
          Button("Travel journal").OnClick([=] { load_sample(true); }).With(Enabled{!busy}),
          tool(dark ? "Light theme" : "Dark theme").OnClick(toggle_theme),
      }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Center)));
  View content = compact ?
      View(Column{std::move(page_panel), std::move(inspector_panel)}
          .With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))) :
      View(Row{std::move(page_panel), std::move(inspector_panel)}
          .With(Grow{}, Spacing(18.0F), CrossAlign(CrossAxisAlignment::Stretch)));
  std::vector<View> children{
    std::move(header),
    Flow{
      tool("Previous").OnClick([=] { options.Update([](PdfOptions& next) { --next.page; }); })
          .With(Enabled{ready && intent.page > 0}),
      Text(snapshot.metadata ? "Page " + std::to_string(snapshot.output ? snapshot.output->page + 1 : 0) + " / " +
          std::to_string(snapshot.metadata->pages) : "Page - / -"),
      tool("Next").OnClick([=] { options.Update([](PdfOptions& next) { ++next.page; }); })
          .With(Enabled{ready && snapshot.metadata && intent.page + 1 < snapshot.metadata->pages}),
      tool("Zoom out").OnClick([=] { options.Update([](PdfOptions& next) { next.zoom = std::max(0.25F, next.zoom / 1.25F); }); })
          .With(Enabled{ready && intent.zoom > 0.25F}),
      tool(std::to_string(static_cast<int>(intent.zoom * 100 + 0.5F)) + "%").OnClick([=] {
        options.Update([](PdfOptions& next) { next.zoom = 1; });
      }).With(Enabled{ready}),
      tool("Zoom in").OnClick([=] { options.Update([](PdfOptions& next) { next.zoom = std::min(3.0F, next.zoom * 1.25F); }); })
          .With(Enabled{ready && intent.zoom < 3.0F}),
      tool("Rotate 90°").OnClick([=] { options.Update([](PdfOptions& next) {
        next.rotation = static_cast<PageRotation>((static_cast<int>(next.rotation) + 1) % 4);
      }); }).With(Enabled{ready}),
      tool(intent.annotations ? "Annotations: on" : "Annotations: off").OnClick([=] {
        options.Update([](PdfOptions& next) { next.annotations = !next.annotations; });
      }).With(Enabled{ready}),
    }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
    std::move(unlock),
    std::move(content),
    Text((busy ? "Working · " : "") + status + "     /     " + build_label, TextRole::Label),
  };
  if (compact) {
      View body = Column{Views{children}}.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch));
      return View(ScrollView(std::move(body)).With(ScrollBar{}, Padding(16.0F), Background(theme.colors.background)));
  }
  return View(Column{std::move(children[0]), std::move(children[1]), std::move(children[2]),
      std::move(children[3]), std::move(children[4])}.With(Padding(20.0F), Spacing(14.0F),
      CrossAlign(CrossAxisAlignment::Stretch), Background(theme.colors.background)));
}

View App() {
  auto dark = UseState(false);
  return Theme(dark ? MaterialDarkThemeDefinition() : ThemeDefinition{}, Scope([dark] { return Workspace(dark); }));
}
} // namespace

const Application application{App, {
  .window = {.title = "PDF Preview " PDF_PREVIEW_VERSION, .initial_size = {1280.0F, 860.0F},
      .minimum_size = Size{960.0F, 640.0F}},
  .show_debug_overlay = false,
}};

const huxerui::Application& PdfPreviewApplication() { return application; }
