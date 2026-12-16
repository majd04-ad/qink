find_package(Qt6 6.8 REQUIRED COMPONENTS Test)

# Every test writes its whole QTest output to test-logs/<test>.txt as well as to the console: on
# Windows the console output never reaches ctest's log, and CI prints the files of failed tests.
set(QINK_TEST_LOGS "${CMAKE_BINARY_DIR}/test-logs")
file(MAKE_DIRECTORY "${QINK_TEST_LOGS}")
function(qink_test_logged name executable)
  add_test(NAME ${name} COMMAND ${executable} -o "${QINK_TEST_LOGS}/${name}.txt,txt" -o "-,txt")
endfunction()

# Adds a Qt Test executable tests/<name>.cpp linked against the given libraries,
# run by ctest on the offscreen platform so that no display is needed.
function(qink_add_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
  target_compile_definitions(${name} PRIVATE QINK_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
  qink_target_defaults(${name})
  qink_test_logged(${name} ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

# PDFs made with qpdf for the tests that read, draw and export them.
add_library(qink_pdffixtures STATIC pdffixtures.cpp pdffixtures.h)
target_link_libraries(qink_pdffixtures PUBLIC Qt6::Core Qt6::Gui PRIVATE qpdf::libqpdf)
qink_target_defaults(qink_pdffixtures)

qink_add_test(tst_fileformat QInkCore libzip::zip qink_pdffixtures PkgConfig::POPPLER_QT6 qpdf::libqpdf) # libzip to look into the archives it writes, poppler and qpdf into the PDFs
qink_add_test(tst_model QInkCore)
qink_add_test(tst_xopp QInkCore qink_pdffixtures)
qink_add_test(tst_editor QInkCore)
qink_add_test(tst_recovery QInkCore qink_pdffixtures)
qink_add_test(tst_commands QInkApp qink_pdffixtures)
qink_add_test(tst_settings QInkApp)
qink_add_test(tst_input QInkApp)
qink_add_test(tst_icons QInkApp)
qink_add_test(tst_shapes QInkApp)
qink_add_test(tst_ruler QInkApp)
qink_add_test(tst_pdf QInkCore qink_pdffixtures PkgConfig::POPPLER_QT6)
qink_add_test(tst_drawing QInkApp)
target_sources(tst_commands PRIVATE cursors.qrc)
target_sources(tst_input PRIVATE cursors.qrc)
target_sources(tst_icons PRIVATE cursors.qrc)

# The canvas again at a display scale of 125%, where a pixel is not a whole number of points.
qink_test_logged(tst_commands_scaled tst_commands)
set_tests_properties(tst_commands_scaled PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
# Again at a fractional display scale, where the canvas can start between two pixels.
qink_test_logged(tst_input_scaled tst_input)
set_tests_properties(tst_input_scaled PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
# Both runs keep settings in the same test settings file: never at the same time.
set_tests_properties(tst_input tst_input_scaled PROPERTIES RESOURCE_LOCK tst_input_settings)
