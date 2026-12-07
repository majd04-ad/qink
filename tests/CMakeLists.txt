find_package(Qt6 6.8 REQUIRED COMPONENTS Test)

# Adds a Qt Test executable tests/<name>.cpp linked against the given libraries,
# run by ctest on the offscreen platform so that no display is needed.
function(qink_add_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
  target_compile_definitions(${name} PRIVATE QINK_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
  qink_target_defaults(${name})
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

qink_add_test(tst_fileformat QInkCore)
qink_add_test(tst_model QInkCore)
qink_add_test(tst_xopp QInkCore)
qink_add_test(tst_editor QInkCore)
qink_add_test(tst_commands QInkApp)
qink_add_test(tst_settings QInkApp)
qink_add_test(tst_input QInkApp)
qink_add_test(tst_icons QInkApp)
qink_add_test(tst_shapes QInkApp)
qink_add_test(tst_ruler QInkApp)
target_sources(tst_commands PRIVATE cursors.qrc)
target_sources(tst_input PRIVATE cursors.qrc)
target_sources(tst_icons PRIVATE cursors.qrc)

# The canvas again at a display scale of 125%, where a pixel is not a whole number of points.
add_test(NAME tst_commands_scaled COMMAND tst_commands)
set_tests_properties(tst_commands_scaled PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
# Again at a fractional display scale, where the canvas can start between two pixels.
add_test(NAME tst_input_scaled COMMAND tst_input)
set_tests_properties(tst_input_scaled PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
# Both runs keep settings in the same test settings file: never at the same time.
set_tests_properties(tst_input tst_input_scaled PROPERTIES RESOURCE_LOCK tst_input_settings)
