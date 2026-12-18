cmake_minimum_required(VERSION 3.16)
# Evidence kit for the QInk 1.0 review: builds test programs against a PREBUILT QInk build folder,
# so that proving a finding costs one compile and one link, and never touches the project's files
# or its build folders. Use build-evidence.sh rather than calling cmake by hand.
project(QInkEvidence CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

set(QINK_SRC /home/user/qink CACHE PATH "QInk checkout")
set(QINK_BUILD ${QINK_SRC}/build CACHE PATH "prebuilt QInk build folder to link against")
set(QINK_SAN none CACHE STRING "sanitizers the prebuilt folder was built with: none, asan or tsan")
set(EVIDENCE_SOURCES "" CACHE STRING "absolute paths of the test .cpp files, separated by ;")
set(EVIDENCE_EXTRA_SOURCES "" CACHE STRING "more sources compiled into every program (optional)")

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Core Gui Svg Test)
find_package(ZLIB REQUIRED)
find_package(libzip CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER_QT6 REQUIRED IMPORTED_TARGET poppler-qt6)
find_package(qpdf CONFIG REQUIRED)

if (QINK_SAN STREQUAL "asan")
  set(san_flags -fsanitize=address,undefined -fno-omit-frame-pointer -O1)
elseif (QINK_SAN STREQUAL "tsan")
  set(san_flags -fsanitize=thread -fno-omit-frame-pointer -O1)
else()
  set(san_flags "")
endif()

add_library(QInkCore STATIC IMPORTED)
set_target_properties(QInkCore PROPERTIES IMPORTED_LOCATION ${QINK_BUILD}/lib/libQInkCore.a)
target_include_directories(QInkCore INTERFACE ${QINK_SRC}/src)
target_link_libraries(QInkCore INTERFACE Qt6::Core Qt6::Gui ZLIB::ZLIB libzip::zip PkgConfig::POPPLER_QT6 qpdf::libqpdf)

# The toolbar icons' resource initialiser is an object file beside the library.
file(GLOB_RECURSE qink_resource_objects ${QINK_BUILD}/CMakeFiles/QInkApp_resources_*.dir/*.o)
add_library(QInkApp STATIC IMPORTED)
set_target_properties(QInkApp PROPERTIES IMPORTED_LOCATION ${QINK_BUILD}/lib/libQInkApp.a)
target_include_directories(QInkApp INTERFACE ${QINK_SRC}/src ${QINK_BUILD}/QInkApp_autogen/include)
target_link_libraries(QInkApp INTERFACE QInkCore Qt6::Widgets Qt6::Svg)

add_library(qink_pdffixtures STATIC IMPORTED)
set_target_properties(qink_pdffixtures PROPERTIES IMPORTED_LOCATION ${QINK_BUILD}/lib/libqink_pdffixtures.a)
target_include_directories(qink_pdffixtures INTERFACE ${QINK_SRC}/tests)
target_link_libraries(qink_pdffixtures INTERFACE Qt6::Core Qt6::Gui qpdf::libqpdf)

foreach(source IN LISTS EVIDENCE_SOURCES)
  get_filename_component(name ${source} NAME_WE)
  # The resource objects as sources: linked before the libraries, whose symbols they need.
  add_executable(${name} ${source} ${EVIDENCE_EXTRA_SOURCES} ${QINK_SRC}/tests/cursors.qrc ${qink_resource_objects})
  target_compile_options(${name} PRIVATE -fPIC -Wall -Wextra -Wpedantic ${san_flags})
  target_link_options(${name} PRIVATE ${san_flags})
  target_include_directories(${name} PRIVATE ${QINK_SRC}/tests)
  target_compile_definitions(${name} PRIVATE QINK_TEST_DATA_DIR="${QINK_SRC}/tests/data")
  target_link_libraries(${name} PRIVATE QInkApp qink_pdffixtures QInkCore Qt6::Test)
endforeach()
