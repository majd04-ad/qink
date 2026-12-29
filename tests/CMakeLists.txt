find_package(Qt6 6.8 REQUIRED COMPONENTS Test)

# Every test writes its whole QTest output to test-logs/<test>.txt as well as to the console: on
# Windows the console output never reaches ctest's log, and CI prints the files of failed tests.
set(QINK_TEST_LOGS "${CMAKE_BINARY_DIR}/test-logs")
file(MAKE_DIRECTORY "${QINK_TEST_LOGS}")
# A program that hangs (a dialog nobody answers) fails by itself. Sanitizer builds need longer.
set(QINK_TEST_TIMEOUT 300 CACHE STRING "Seconds a test program may take")
# Gives a test its environment and time limit. Where it can, each run has a home of its own, where
# Qt's test mode keeps the settings: runs side by side do not see each other's.
function(qink_test_environment name executable environment)
  if(WIN32 OR APPLE)
    # There the settings are in the user's folder whatever HOME says: never two runs at once. On macOS
    # test mode finds its folder by HOME: with another, it would use the user's own settings.
    set_tests_properties(${name} PROPERTIES RESOURCE_LOCK ${executable}_settings)
  else()
    set(home "${CMAKE_BINARY_DIR}/test-homes/${name}")
    file(MAKE_DIRECTORY "${home}")
    list(APPEND environment "HOME=${home}")
  endif()
  set_tests_properties(${name} PROPERTIES ENVIRONMENT "${environment}" TIMEOUT ${QINK_TEST_TIMEOUT})
endfunction()

# The programs that take longest, mostly waiting, run in this many parts side by side (runpart.cmake).
# Not on Windows and macOS, where runs of a program wait for each other (qink_test_environment).
set(QINK_PARTS_tst_commands 6)
set(QINK_PARTS_tst_penbuttons 3)
set(QINK_PARTS_tst_dragging 2)
set(QINK_PARTS_tst_drawing 3)
set(QINK_PARTS_tst_fileformat 3)

# Runs a test program on the offscreen platform, so that no display is needed.
# scale: of the display. Scaled runs get a screen large enough for the tests' windows: Qt delivers
# no touch outside the screen, and the usual one is 800 x 800 pixels whatever the scale.
function(qink_test_run name executable scale)
  if(scale EQUAL 1)
    set(environment "QT_QPA_PLATFORM=offscreen")
  else()
    # By its name in the working directory: a Windows path has a colon, which ends the option.
    set(environment "QT_QPA_PLATFORM=offscreen:configfile=largescreen.json;QT_SCALE_FACTOR=${scale}")
  endif()
  set(parts 1)
  if(DEFINED QINK_PARTS_${executable} AND NOT WIN32 AND NOT APPLE)
    set(parts ${QINK_PARTS_${executable}})
  endif()
  if(parts EQUAL 1)
    add_test(NAME ${name}
      COMMAND ${executable} -o "${QINK_TEST_LOGS}/${name}.txt,txt" -o "-,txt"
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data")
    qink_test_environment(${name} ${executable} "${environment}")
    return()
  endif()
  foreach(part RANGE 1 ${parts})
    set(run ${name}_part${part})
    add_test(NAME ${run}
      COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:${executable}> -DPART=${part} -DPARTS=${parts}
        "-DLOG=${QINK_TEST_LOGS}/${run}.txt" -P "${CMAKE_CURRENT_SOURCE_DIR}/runpart.cmake"
      WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data")
    qink_test_environment(${run} ${executable} "${environment}")
  endforeach()
endfunction()

# Adds a Qt Test executable tests/<name>.cpp linked against the given libraries,
# run by ctest.
function(qink_add_test name)
  add_executable(${name} ${name}.cpp)
  target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
  target_compile_definitions(${name} PRIVATE QINK_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")
  qink_target_defaults(${name})
  qink_test_run(${name} ${name} 1)
endfunction()

# PDFs made with qpdf for the tests that read, draw and export them.
add_library(qink_pdffixtures STATIC pdffixtures.cpp pdffixtures.h)
target_link_libraries(qink_pdffixtures PUBLIC Qt6::Core Qt6::Gui PRIVATE qpdf::libqpdf)
qink_target_defaults(qink_pdffixtures)

qink_add_test(tst_fileformat QInkCore libzip::zip qink_pdffixtures PkgConfig::POPPLER_QT6 qpdf::libqpdf ZLIB::ZLIB) # libzip to look into the archives it writes, poppler and qpdf into the PDFs, zlib to compare gzip with
qink_add_test(tst_qinkformat QInkCore libzip::zip)
qink_add_test(tst_pictures QInkCore)
qink_add_test(tst_damagedfiles QInkCore)
qink_add_test(tst_model QInkCore)
qink_add_test(tst_xopp QInkCore qink_pdffixtures)
qink_add_test(tst_editor QInkCore)
qink_add_test(tst_recovery QInkCore qink_pdffixtures)
qink_add_test(tst_commands QInkApp qink_pdffixtures)
qink_add_test(tst_settings QInkApp)
qink_add_test(tst_pen QInkApp)
qink_add_test(tst_penbuttons QInkApp)
qink_add_test(tst_touch QInkApp)
qink_add_test(tst_glide QInkApp)
qink_add_test(tst_rulerinput QInkApp)
qink_add_test(tst_zoom QInkApp)
qink_add_test(tst_toolbars QInkApp)
qink_add_test(tst_dragging QInkApp)
qink_add_test(tst_icons QInkApp)
qink_add_test(tst_shapes QInkApp)
qink_add_test(tst_ruler QInkApp)
qink_add_test(tst_pdf QInkCore qink_pdffixtures PkgConfig::POPPLER_QT6)
qink_add_test(tst_drawing QInkApp)
target_sources(tst_commands PRIVATE cursors.qrc)
target_sources(tst_pen PRIVATE cursors.qrc)
target_sources(tst_penbuttons PRIVATE cursors.qrc)
target_sources(tst_touch PRIVATE cursors.qrc)
target_sources(tst_glide PRIVATE cursors.qrc)
target_sources(tst_rulerinput PRIVATE cursors.qrc)
target_sources(tst_zoom PRIVATE cursors.qrc)
target_sources(tst_toolbars PRIVATE cursors.qrc)
target_sources(tst_dragging PRIVATE cursors.qrc)
target_sources(tst_icons PRIVATE cursors.qrc)

# The canvas again at the usual display scales. At 125%, 150% and 175% a pixel is not a whole number
# of points, and the canvas can start between two pixels; at 200% edges fall on whole pixels.
foreach(percent 125 150 175 200)
  math(EXPR whole "${percent} / 100")
  math(EXPR rest "${percent} % 100")
  qink_test_run(tst_commands_scaled${percent} tst_commands ${whole}.${rest})
  qink_test_run(tst_pen_scaled${percent} tst_pen ${whole}.${rest})
  qink_test_run(tst_penbuttons_scaled${percent} tst_penbuttons ${whole}.${rest})
  qink_test_run(tst_touch_scaled${percent} tst_touch ${whole}.${rest})
  qink_test_run(tst_glide_scaled${percent} tst_glide ${whole}.${rest})
  qink_test_run(tst_rulerinput_scaled${percent} tst_rulerinput ${whole}.${rest})
  qink_test_run(tst_zoom_scaled${percent} tst_zoom ${whole}.${rest})
  qink_test_run(tst_toolbars_scaled${percent} tst_toolbars ${whole}.${rest})
  qink_test_run(tst_dragging_scaled${percent} tst_dragging ${whole}.${rest})
endforeach()
qink_test_run(tst_drawing_scaled125 tst_drawing 1.25)
qink_test_run(tst_drawing_scaled150 tst_drawing 1.5)

# QInk from start to end, run as a program: a crash as it ends shows in its exit status only.
add_executable(tst_quit tst_quit.cpp)
target_link_libraries(tst_quit PRIVATE QInkApp)
target_sources(tst_quit PRIVATE cursors.qrc)
qink_target_defaults(tst_quit)
foreach(mode drawing windows files asking)
  add_test(NAME tst_quit_${mode} COMMAND tst_quit ${mode})
  qink_test_environment(tst_quit_${mode} tst_quit "QT_QPA_PLATFORM=offscreen")
endforeach()
