cmake_minimum_required(VERSION 3.22)
project(Folio VERSION 0.3.7 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core DBus Gui Widgets Svg Sql PrintSupport Test Network Qml Quick QuickControls2 QuickTest)
find_package(PkgConfig REQUIRED)
find_package(OpenSSL 3.0 REQUIRED)   # certificate signatures (Apache-2.0), see THIRD-PARTY-NOTICES.md
pkg_check_modules(MU_DEPS REQUIRED IMPORTED_TARGET freetype2 harfbuzz libjpeg libopenjp2 jbig2dec zlib)
find_library(MUPDF_LIB mupdf REQUIRED)
find_library(MUPDF_THIRD_LIB mupdf-third)
find_library(MUJS_LIB mujs)
find_library(GUMBO_LIB gumbo)

# core: MuPDF wrapper and services; no widgets in here
file(GLOB CORE_SRC CONFIGURE_DEPENDS src/core/*.cpp)
include(cmake/features.cmake)
file(GLOB UI_SRC CONFIGURE_DEPENDS src/ui/*.cpp src/ui/*/*.cpp)
list(APPEND UI_SRC ${FOLIO_FEATURES_SHELL} ${FOLIO_FEATURES_VIEW} ${FOLIO_FEATURES_ORGANISE} ${FOLIO_FEATURES_ANNOTATE}
     ${FOLIO_FEATURES_FILLSIGN} ${FOLIO_FEATURES_EDIT} ${FOLIO_FEATURES_APP})

add_library(folio_core STATIC ${CORE_SRC})
target_include_directories(folio_core PUBLIC src)
target_link_libraries(folio_core PUBLIC Qt6::Core Qt6::DBus Qt6::Gui Qt6::Network Qt6::Sql
  ${MUPDF_LIB} ${MUPDF_THIRD_LIB} ${MUJS_LIB} ${GUMBO_LIB} PkgConfig::MU_DEPS OpenSSL::Crypto pthread m)

# optional OCR (Tesseract, Apache-2.0): without it the OCR command reports that it is unavailable
pkg_check_modules(TESS IMPORTED_TARGET tesseract lept)
if(TESS_FOUND)
  target_link_libraries(folio_core PUBLIC PkgConfig::TESS)
  target_compile_definitions(folio_core PUBLIC FOLIO_HAVE_TESSERACT)
endif()

# app: widgets + features (features self-register from static initialisers, so this is an OBJECT library)
file(GLOB ICON_SVGS CONFIGURE_DEPENDS resources/icons/*.svg)
set(QRC_BODY "<RCC><qresource prefix=\"/\">\n<file alias=\"logo.svg\">${CMAKE_SOURCE_DIR}/assets/branding/folio-symbol.svg</file>\n<file alias=\"logo-dark.svg\">${CMAKE_SOURCE_DIR}/assets/branding/folio-symbol-dark.svg</file>\n<file alias=\"wordmark.svg\">${CMAKE_SOURCE_DIR}/assets/branding/folio-logo-horizontal.svg</file>\n<file alias=\"app-icon.svg\">${CMAKE_SOURCE_DIR}/assets/branding/app-icon-tile.svg</file>\n")
foreach(svg ${ICON_SVGS})
  get_filename_component(svgn ${svg} NAME)
  string(APPEND QRC_BODY "<file alias=\"icons/${svgn}\">${svg}</file>\n")
endforeach()
file(GLOB DATA_FILES CONFIGURE_DEPENDS resources/data/*)
foreach(df ${DATA_FILES})
  get_filename_component(dfn ${df} NAME)
  string(APPEND QRC_BODY "<file alias=\"data/${dfn}\">${df}</file>\n")
endforeach()
# QML module Folio.Ui: every qml/**/*.qml is a type named after its file; Theme.qml is the singleton.
file(GLOB_RECURSE QML_FILES CONFIGURE_DEPENDS RELATIVE ${CMAKE_SOURCE_DIR}/qml ${CMAKE_SOURCE_DIR}/qml/*.qml)
set(QMLDIR_BODY "module Folio.Ui\n")
foreach(q ${QML_FILES})
  get_filename_component(qn ${q} NAME_WE)
  string(APPEND QRC_BODY "<file alias=\"qt/qml/Folio/Ui/${q}\">${CMAKE_SOURCE_DIR}/qml/${q}</file>\n")
  if(qn STREQUAL "Theme")
    string(APPEND QMLDIR_BODY "singleton Theme 1.0 ${q}\n")
  else()
    string(APPEND QMLDIR_BODY "${qn} 1.0 ${q}\n")
  endif()
endforeach()
file(WRITE ${CMAKE_BINARY_DIR}/qmldir "${QMLDIR_BODY}")
string(APPEND QRC_BODY "<file alias=\"qt/qml/Folio/Ui/qmldir\">${CMAKE_BINARY_DIR}/qmldir</file>\n")
string(APPEND QRC_BODY "</qresource></RCC>\n")
file(WRITE ${CMAKE_BINARY_DIR}/folio.qrc "${QRC_BODY}")
qt_add_resources(FOLIO_RES ${CMAKE_BINARY_DIR}/folio.qrc)
add_library(folio_app OBJECT ${UI_SRC} ${FOLIO_RES})
target_include_directories(folio_app PUBLIC src)
target_link_libraries(folio_app PUBLIC folio_core Qt6::Widgets Qt6::Svg Qt6::PrintSupport Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)

add_executable(folio src/main.cpp $<TARGET_OBJECTS:folio_app>)
target_compile_definitions(folio PRIVATE FOLIO_VERSION="${PROJECT_VERSION}")
target_link_libraries(folio PRIVATE folio_app)
target_link_options(folio PRIVATE -rdynamic)   # function names in crash reports (core/diag)

enable_testing()
file(GLOB TEST_SRC CONFIGURE_DEPENDS tests/unit/test_*.cpp)
foreach(g ${FOLIO_GUI_TESTS})
  list(APPEND TEST_SRC ${CMAKE_SOURCE_DIR}/${g})
endforeach()
foreach(t ${TEST_SRC})
  get_filename_component(tn ${t} NAME_WE)
  file(GLOB SUPPORT_SRC CONFIGURE_DEPENDS tests/support/*.cpp)
  add_executable(${tn} ${t} ${SUPPORT_SRC} $<TARGET_OBJECTS:folio_app>)
  target_include_directories(${tn} PRIVATE tests/support)
  target_link_libraries(${tn} PRIVATE folio_app Qt6::Test)
  add_test(NAME ${tn} COMMAND ${tn})
  set_tests_properties(${tn} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;FOLIO_DATA_DIR=${CMAKE_BINARY_DIR}/testdata/${tn}" TIMEOUT 300)   # own data dir per test: signature DB and settings are shared state
endforeach()

# Tests that assert wall-clock latency (p95 scroll/click) or time real animations are not run beside other tests:
# under `ctest -j` the CPU contention alone makes them fail (test_organise_gui, test_profile_ui).
foreach(tn test_organise_gui test_profile_ui test_quality_perf test_shell)
  if(TEST ${tn})
    set_tests_properties(${tn} PROPERTIES RUN_SERIAL TRUE)
  endif()
endforeach()

# Qt Quick Test: tests/qml/tst_*.qml against the Folio.Ui module
add_executable(test_qml tests/qml/main.cpp $<TARGET_OBJECTS:folio_app>)
target_link_libraries(test_qml PRIVATE folio_app Qt6::QuickTest)
add_test(NAME test_qml COMMAND test_qml -input ${CMAKE_SOURCE_DIR}/tests/qml)
set_tests_properties(test_qml PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;FOLIO_DATA_DIR=${CMAKE_BINARY_DIR}/testdata" TIMEOUT 300)

# ---- install (cmake --install --prefix <dir>): binary, desktop entry, AppStream metadata, hicolor icons, licences
include(GNUInstallDirs)
install(TARGETS folio RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/folio.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/io.github.dbuffoni.Folio.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(DIRECTORY packaging/icons/hicolor/ DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor)
install(FILES LICENSE THIRD-PARTY-NOTICES.md docs/LICENSING.md DESTINATION ${CMAKE_INSTALL_DOCDIR})
