cmake_minimum_required(VERSION 3.22)
project(Folio VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Svg Sql PrintSupport Test Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MU_DEPS REQUIRED IMPORTED_TARGET freetype2 harfbuzz libjpeg libopenjp2 jbig2dec zlib)
find_library(MUPDF_LIB mupdf REQUIRED)
find_library(MUPDF_THIRD_LIB mupdf-third)
find_library(MUJS_LIB mujs)
find_library(GUMBO_LIB gumbo)

# core: MuPDF wrapper and services; no widgets in here
file(GLOB CORE_SRC CONFIGURE_DEPENDS src/core/*.cpp)
file(GLOB UI_SRC CONFIGURE_DEPENDS src/ui/*.cpp src/ui/*/*.cpp src/features/*.cpp src/features/*/*.cpp)

add_library(folio_core STATIC ${CORE_SRC})
target_include_directories(folio_core PUBLIC src)
target_link_libraries(folio_core PUBLIC Qt6::Core Qt6::Gui Qt6::Sql
  ${MUPDF_LIB} ${MUPDF_THIRD_LIB} ${MUJS_LIB} ${GUMBO_LIB} PkgConfig::MU_DEPS pthread m)

# app: widgets + features (features self-register from static initialisers, so this is an OBJECT library)
qt_add_resources(FOLIO_RES resources/folio.qrc)
add_library(folio_app OBJECT ${UI_SRC} ${FOLIO_RES})
target_include_directories(folio_app PUBLIC src)
target_link_libraries(folio_app PUBLIC folio_core Qt6::Widgets Qt6::Svg Qt6::PrintSupport Qt6::Network)

add_executable(folio src/main.cpp $<TARGET_OBJECTS:folio_app>)
target_link_libraries(folio PRIVATE folio_app)

enable_testing()
file(GLOB TEST_SRC CONFIGURE_DEPENDS tests/unit/test_*.cpp tests/gui/test_*.cpp)
foreach(t ${TEST_SRC})
  get_filename_component(tn ${t} NAME_WE)
  file(GLOB SUPPORT_SRC CONFIGURE_DEPENDS tests/support/*.cpp)
  add_executable(${tn} ${t} ${SUPPORT_SRC} $<TARGET_OBJECTS:folio_app>)
  target_include_directories(${tn} PRIVATE tests/support)
  target_link_libraries(${tn} PRIVATE folio_app Qt6::Test)
  add_test(NAME ${tn} COMMAND ${tn})
  set_tests_properties(${tn} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;FOLIO_DATA_DIR=${CMAKE_BINARY_DIR}/testdata" TIMEOUT 300)
endforeach()

install(TARGETS folio RUNTIME DESTINATION bin)
