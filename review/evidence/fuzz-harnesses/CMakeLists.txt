cmake_minimum_required(VERSION 3.16)
# libFuzzer harnesses for QInk's readers of untrusted data. They link a QInkCore built with
# -fsanitize=fuzzer-no-link,address,undefined (see README.md).
project(QInkFuzz CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

set(QINK_SRC "" CACHE PATH "QInk checkout")
set(QINK_FUZZ_BUILD "" CACHE PATH "build folder of QInk made with -fsanitize=fuzzer-no-link,address,undefined")

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui)
find_package(ZLIB REQUIRED)
find_package(libzip CONFIG REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER_QT6 REQUIRED IMPORTED_TARGET poppler-qt6)
find_package(qpdf CONFIG REQUIRED)

add_library(QInkCore STATIC IMPORTED)
set_target_properties(QInkCore PROPERTIES IMPORTED_LOCATION ${QINK_FUZZ_BUILD}/lib/libQInkCore.a)
target_include_directories(QInkCore INTERFACE ${QINK_SRC}/src)
target_link_libraries(QInkCore INTERFACE Qt6::Core Qt6::Gui ZLIB::ZLIB libzip::zip PkgConfig::POPPLER_QT6 qpdf::libqpdf)

set(san -fsanitize=fuzzer,address,undefined -fno-omit-frame-pointer -O1 -g)
function(qink_fuzzer name source)
  add_executable(${name} ${source})
  target_compile_options(${name} PRIVATE -fPIC -Wall -Wextra ${san})
  target_compile_definitions(${name} PRIVATE ${ARGN})
  target_link_options(${name} PRIVATE ${san})
  target_link_libraries(${name} PRIVATE QInkCore)
endfunction()

foreach(name qink_open qink_wrapped docxml xopp xoj xmlpieces gzip clipboard image pdf recovery_json background numbertext render)
  qink_fuzzer(fuzz_${name} fuzz_${name}.cpp)
endforeach()
qink_fuzzer(fuzz_roundtrip_qink fuzz_roundtrip.cpp KIND_QINK)
qink_fuzzer(fuzz_roundtrip_xoj fuzz_roundtrip.cpp KIND_XOJ)
qink_fuzzer(fuzz_roundtrip_xopp fuzz_roundtrip.cpp KIND_XOPP)

# Seed inputs for the corpora: make_seeds <folder>. Uses the fixtures of the project's tests
# (tests/pdffixtures.h, tests/pdffixtures.cpp and tests/photofixture.h).
if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/seedgen/make_seeds.cpp)
  add_executable(make_seeds seedgen/make_seeds.cpp ${QINK_SRC}/tests/pdffixtures.cpp)
  target_include_directories(make_seeds PRIVATE ${QINK_SRC}/tests)
  target_compile_definitions(make_seeds PRIVATE QINK_TEST_DATA_DIR="${QINK_SRC}/tests/data")
  target_compile_options(make_seeds PRIVATE -fPIC -fsanitize=address,undefined -g)
  target_link_options(make_seeds PRIVATE -fsanitize=address,undefined)
  target_link_libraries(make_seeds PRIVATE QInkCore)
endif()
