find_package(Threads REQUIRED)
_huxerui_select_framework_target(_pdf_test_framework)
set(PDF_FIXTURE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/fixtures" CACHE PATH
    "Directory containing PDF test fixtures; override for device or simulator runs")
add_executable(pdf_document_tests document_test.cpp)
target_link_libraries(pdf_document_tests PRIVATE HuxerUI::PDF Threads::Threads)
target_compile_definitions(pdf_document_tests PRIVATE
    PDF_FIXTURE_DIR="${PDF_FIXTURE_DIR}"
    PDF_EXPECTED_VERSION="${PROJECT_VERSION}")
huxerui_pdf_copy_runtime(pdf_document_tests)
add_test(NAME pdf.document COMMAND pdf_document_tests)
set_tests_properties(pdf.document PROPERTIES TIMEOUT 60)

add_executable(pdf_view_tests view_test.cpp)
target_link_libraries(pdf_view_tests PRIVATE HuxerUI::PDF ${_pdf_test_framework})
target_compile_definitions(pdf_view_tests PRIVATE PDF_FIXTURE_DIR="${PDF_FIXTURE_DIR}")
if(TARGET HuxerUI::testing)
    target_compile_definitions(pdf_view_tests PRIVATE PDF_HAS_UI_TESTING=1)
    target_link_libraries(pdf_view_tests PRIVATE HuxerUI::testing)
endif()
huxerui_pdf_copy_runtime(pdf_view_tests)
add_test(NAME pdf.view COMMAND pdf_view_tests)
set_tests_properties(pdf.view PROPERTIES TIMEOUT 60)
foreach(_target IN ITEMS pdf_document_tests pdf_view_tests)
    if(TARGET ${_target})
        target_compile_options(${_target} PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
    endif()
endforeach()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT CMAKE_CROSSCOMPILING)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PDF_PANGO REQUIRED IMPORTED_TARGET pangocairo fontconfig)
    # A separate process is essential: ELF interposition starts before main().
    add_executable(pdf_font_reference linux_fonts.cpp)
    add_executable(pdf_font_tests linux_fonts.cpp)
    foreach(_target IN ITEMS pdf_font_reference pdf_font_tests)
        target_compile_features(${_target} PRIVATE cxx_std_20)
        target_link_libraries(${_target} PRIVATE PkgConfig::PDF_PANGO ${CMAKE_DL_LIBS})
    endforeach()
    target_link_options(pdf_font_tests PRIVATE "LINKER:--as-needed")
    target_link_libraries(pdf_font_tests PRIVATE HuxerUI::PDF)
    target_compile_definitions(pdf_font_tests PRIVATE PDF_FIXTURE_DIR="${PDF_FIXTURE_DIR}")
    add_dependencies(pdf_font_tests pdf_font_reference)
    add_test(NAME pdf.linux.fonts COMMAND "${CMAKE_COMMAND}"
        "-DREFERENCE=$<TARGET_FILE:pdf_font_reference>" "-DLINKED=$<TARGET_FILE:pdf_font_tests>"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/compare_fonts.cmake")
    set_tests_properties(pdf.linux.fonts PROPERTIES TIMEOUT 60 SKIP_REGULAR_EXPRESSION "Skipping pixel comparison")
    if(TARGET huxerui_pdfium_runtime)
        add_test(NAME pdf.linux.exports COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/linux_exports.py" "${CMAKE_NM}"
            "${_pdf_sdk_library}" "$<TARGET_FILE:PDFium::PDFium>")
    endif()
endif()
