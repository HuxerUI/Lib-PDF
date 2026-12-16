cmake_minimum_required(VERSION 3.20)
if(CMAKE_HOST_APPLE AND NOT CMAKE_SYSTEM_NAME AND NOT CMAKE_TOOLCHAIN_FILE
        AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET AND "$ENV{MACOSX_DEPLOYMENT_TARGET}" STREQUAL "")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS deployment target")
endif()
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION" PDF_PREVIEW_VERSION LIMIT_COUNT 1)
string(STRIP "${PDF_PREVIEW_VERSION}" PDF_PREVIEW_VERSION)
project(example_pdf VERSION ${PDF_PREVIEW_VERSION} LANGUAGES NONE)
include("${CMAKE_CURRENT_SOURCE_DIR}/HuxerUIProject.cmake")

set(_pdf_demo_sources src/app.cpp)
if(WIN32)
    file(GLOB APP_PLATFORM_SOURCE_FILES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows/*.cc"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/windows/*.cxx")
    list(APPEND _pdf_demo_sources ${APP_PLATFORM_SOURCE_FILES})
elseif(APPLE AND NOT IOS)
    file(GLOB APP_PLATFORM_SOURCE_FILES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/*.cc"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/macos/*.cxx")
    list(APPEND _pdf_demo_sources ${APP_PLATFORM_SOURCE_FILES})
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    file(GLOB APP_PLATFORM_SOURCE_FILES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/linux/*.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/linux/*.cc"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/linux/*.cxx")
    list(APPEND _pdf_demo_sources ${APP_PLATFORM_SOURCE_FILES})
elseif(ANDROID)
    # MainActivity loads the application shared library declared by app.cpp.
elseif(IOS)
    # The Xcode shell links the static application core declared by app.cpp.
elseif(NOT HUXERUI_LIBRARY_GRAPH_ONLY)
    message(FATAL_ERROR "The PDF preview provides Windows, macOS, Linux, Android, and iOS entry points")
endif()

huxerui_add_app(example_pdf
    SOURCES ${_pdf_demo_sources}
    BUNDLE_NAME "PDF Preview"
    BUNDLE_IDENTIFIER "org.huxerui.lib.pdf.preview")
huxerui_add_resources(example_pdf
    ROOT resources
    NAMESPACE pdf_demo)
if(COMMAND huxerui_configure_project_app)
    huxerui_configure_project_app(example_pdf)
endif()
if(TARGET HuxerUI::PDF)
    huxerui_use_library(example_pdf TARGET HuxerUI::PDF)
else()
    huxerui_use_library(example_pdf TARGET HuxerUI::PDF PATH "${CMAKE_CURRENT_SOURCE_DIR}/../..")
endif()
if(HUXERUI_LIBRARY_GRAPH_ONLY)
    return()
endif()
option(PDF_PREVIEW_MOBILE_SMOKE "Write the first rendered sample page result for mobile CI" OFF)
if(PDF_PREVIEW_MOBILE_SMOKE)
    target_compile_definitions(example_pdf PRIVATE PDF_PREVIEW_MOBILE_SMOKE=1)
endif()
if(WIN32)
    set(PDF_PREVIEW_PLATFORM "Windows")
elseif(ANDROID)
    set(PDF_PREVIEW_PLATFORM "Android")
elseif(IOS)
    set(PDF_PREVIEW_PLATFORM "iOS")
elseif(APPLE)
    set(PDF_PREVIEW_PLATFORM "macOS")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(PDF_PREVIEW_PLATFORM "Linux")
else()
    set(PDF_PREVIEW_PLATFORM "Unknown")
endif()
target_compile_definitions(example_pdf PRIVATE
    PDF_PREVIEW_VERSION="${PROJECT_VERSION}"
    PDF_PREVIEW_PLATFORM="${PDF_PREVIEW_PLATFORM}")
target_compile_options(example_pdf PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
target_include_directories(example_pdf PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
if(WIN32)
    add_custom_command(TARGET example_pdf POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION" "$<TARGET_FILE_DIR:example_pdf>/VERSION"
        VERBATIM)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_custom_command(TARGET example_pdf POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../../VERSION" "$<TARGET_FILE_DIR:example_pdf>/VERSION"
        VERBATIM)
endif()
huxerui_pdf_copy_runtime(example_pdf)

if(HUXERUI_PDF_BUILD_TESTS AND TARGET HuxerUI::testing)
    add_executable(pdf_demo_tests tests/smoke.cpp src/app.cpp)
    huxerui_enable_codegen(pdf_demo_tests)
    target_link_libraries(pdf_demo_tests PRIVATE HuxerUI::PDF HuxerUI::testing)
    target_include_directories(pdf_demo_tests PRIVATE "$<TARGET_PROPERTY:example_pdf,INCLUDE_DIRECTORIES>")
    target_compile_definitions(pdf_demo_tests PRIVATE PDF_DEMO_PACKAGE="$<TARGET_FILE_DIR:example_pdf>/example_pdf.resources")
    target_compile_options(pdf_demo_tests PRIVATE "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")
    add_dependencies(pdf_demo_tests example_pdf)
    huxerui_pdf_copy_runtime(pdf_demo_tests)
    add_test(NAME pdf.demo COMMAND pdf_demo_tests)
    set_tests_properties(pdf.demo PROPERTIES TIMEOUT 60)
endif()
