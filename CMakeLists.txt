cmake_minimum_required(VERSION 3.16)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# What CI and the packages build for, and Homebrew's libraries on their system. Qt 6.8 itself supports macOS
# 12 and later: for an older system, give its version and libraries built for it.
set(CMAKE_OSX_DEPLOYMENT_TARGET "15.0" CACHE STRING "The oldest macOS QInk runs on")

file(READ src/version.h ver)

string(REGEX MATCH "MAJOR_VERSION ([0-9]*)" _ ${ver})
set(ver_major ${CMAKE_MATCH_1})

string(REGEX MATCH "MINOR_VERSION ([0-9]*)" _ ${ver})
set(ver_minor ${CMAKE_MATCH_1})

string(REGEX MATCH "PATCH_VERSION ([0-9]*)" _ ${ver})
set(ver_patch ${CMAKE_MATCH_1})

string(REGEX MATCH "VERSION_SUFFIX \"([^\"]*)\"" _ ${ver})
set(ver_suffix ${CMAKE_MATCH_1})
set(QINK_VERSION "${ver_major}.${ver_minor}.${ver_patch}")
# Shown by Windows and macOS for the program, plain ASCII for Windows's resource compiler.
set(QINK_COPYRIGHT "Copyright 2015-2021 Thomas Leitz and MrWriter contributors, 2026 Majd Abu Diab. GPL-3.0-or-later.")

project(QInk VERSION ${QINK_VERSION})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_INCLUDE_CURRENT_DIR ON)

message("                     -=   QInk ${QINK_VERSION}${ver_suffix}   =-")
message("0xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx0")
message(",                                                          ,")
message(",         ........................................         ,")
message(",      ...                                         ..      ,")
message(",    ..                                              ..    ,")
message(",   .                    .:cccc                        .   ,")
message(",   .                cONMMMMMMMNOoc:                   ..  ,")
message(",  .              c0MMMMMN0OoooO0NMMMNo.                .  ,")
message(",  .            :NMMMMNc           .oNMMO.              .  ,")
message(",  .           oMMMMMc                .NMMc             .  ,")
message(",  .          oMMMMMo                   OMMc            .  ,")
message(",  .         :MM0 oc                     NMM            .  ,")
message(",  .         0MM.                        cMMc           .  ,")
message(",  .         MMN                ;l       :MMo           .  ,")
message(",  .         MMN              lkkkkx.    :MMo           .  ,")
message(",  .         NMM             lkkkkkkkk.  OMM.           .  ,")
message(",  .         cMMO             .dkkkkkkkk;NM0            .  ,")
message(",  .          OMMo               dkkkkkkkkl             .  ,")
message(",  .           oMM0.               lkkk;;kkkl           .  ,")
message(",  .            .0MMNo.            :Olkkkl;kkkd         .  ,")
message(",  .              .oNMMMNOOooooO0NMMMO.;kkkxkkkk        .  ,")
message(",  .                  :cOO0NNN00Ooc.     .xkkkd;xk      .  ,")
message(",   .                                      .;.kkkkl    ..  ,")
message(",   .                                          .;;l;   .   ,")
message(",    ..                                              ..    ,")
message(",      ..                                          ..      ,")
message(",         ........................................         ,")
message(",                                                          ,")
message("o,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,,o")

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)


# Qt 6.8 LTS is the oldest Qt QInk supports, and the one CI builds and tests with everywhere
# (ADR 0017).
find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Core Gui Svg)
find_package(ZLIB REQUIRED)
# Reads and writes .qink files, which are ZIP archives (ADR 0031).
find_package(libzip CONFIG REQUIRED)
# Reads and draws PDF pages (poppler-qt6, which installs pkg-config files only) and writes PDFs with
# notes over the original pages (qpdf), roadmap item 14.
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLER_QT6 REQUIRED IMPORTED_TARGET poppler-qt6)
find_package(qpdf CONFIG REQUIRED)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if (CMAKE_BUILD_TYPE)
  message("build type: ${CMAKE_BUILD_TYPE}")
endif() # else chosen as it is built (Visual Studio, Xcode)

# Off, so that a newer compiler's new warnings do not keep anyone from building QInk; CI has it on.
option(QINK_WERROR "Treat compiler warnings as errors" OFF)

# Compiler settings shared by every QInk target.
function(qink_target_defaults target)
  if (MSVC)
    # C4702, unreachable code, comes from Qt's own headers as the optimizer sees them
    # (qstringalgorithms.h), and cannot be fixed here; it is told where code is generated, not where
    # it is included, so that marking those headers as the system's does not keep it quiet.
    target_compile_options(${target} PRIVATE /W4 /permissive- /wd4702 $<$<BOOL:${QINK_WERROR}>:/WX>)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wold-style-cast $<$<BOOL:${QINK_WERROR}>:-Werror>)
  endif()
  # What QInk does is printed by debug builds only (README, Debug output), as Qt sets QT_NO_DEBUG.
  target_compile_definitions(${target} PRIVATE $<$<NOT:$<CONFIG:Debug>>:QT_NO_DEBUG_OUTPUT>)
endfunction()

# Document model: pages, strokes, text, images, selection, the editing model with its undo commands,
# and the .qink/.xoj/.xopp/PDF file formats.
# A static library so that the application and the unit tests share the same code.
add_library(QInkCore STATIC
    src/core/editing/commands.cpp
    src/core/editing/commands.h
    src/core/editing/editor.cpp
    src/core/editing/editor.h
    src/core/formats/gzip.cpp
    src/core/formats/safewrite.cpp
    src/core/formats/pdfexport.cpp
    src/core/formats/pdfexport.h
    src/core/formats/pdfexport_p.h
    src/core/formats/pdfreader.cpp
    src/core/formats/pdfreader.h
    src/core/formats/gzip.h
    src/core/formats/safewrite.h
    src/core/formats/loadprogress.cpp
    src/core/formats/loadprogress.h
    src/core/formats/fontattributes.cpp
    src/core/formats/fontattributes.h
    src/core/formats/numbertext.cpp
    src/core/formats/numbertext.h
    src/core/formats/sizelimit.cpp
    src/core/formats/sizelimit.h
    src/core/formats/clipboardformat.cpp
    src/core/formats/clipboardformat.h
    src/core/formats/container.cpp
    src/core/formats/container.h
    src/core/formats/qinkdoc.cpp
    src/core/formats/qinkdoc.h
    src/core/formats/readthreads.cpp
    src/core/formats/readthreads.h
    src/core/formats/recovery.cpp
    src/core/formats/recovery.h
    src/core/formats/recoverywriter.cpp
    src/core/formats/recoverywriter.h
    src/core/formats/xmlpieces.cpp
    src/core/formats/xmlpieces.h
    src/core/formats/strokepoints.cpp
    src/core/formats/strokepoints.h
    src/core/formats/xmlbounds.cpp
    src/core/formats/xmlbounds.h
    src/core/formats/xmltext.cpp
    src/core/formats/xmltext.h
    src/core/formats/xopp.cpp
    src/core/formats/xopp.h
    src/core/formats/xopppictures.cpp
    src/core/formats/xopppictures.h
    src/core/geometry.cpp
    src/core/geometry.h
    src/core/logging.cpp
    src/core/logging.h
    src/core/model/document.cpp
    src/core/model/document.h
    src/core/model/element.cpp
    src/core/model/element.h
    src/core/model/elementlist.h
    src/core/model/image.cpp
    src/core/model/image.h
    src/core/model/page.cpp
    src/core/model/page.h
    src/core/model/pagelist.cpp
    src/core/model/pagelist.h
    src/core/model/pagebackground.cpp
    src/core/model/pagebackground.h
    src/core/model/selection.cpp
    src/core/model/selection.h
    src/core/model/pdfsource.cpp
    src/core/model/pdfsource.h
    src/core/model/stroke.cpp
    src/core/model/stroke.h
    src/core/model/strokeoutline.cpp
    src/core/model/strokeoutline.h
    src/core/model/text.cpp
    src/core/model/text.h
    src/core/view/canvasplace.cpp
    src/core/view/canvasplace.h
    src/core/view/pagelayout.cpp
    src/core/view/pagelayout.h
    src/version.h
    )
target_include_directories(QInkCore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(QInkCore PUBLIC Qt6::Core Qt6::Gui PRIVATE ZLIB::ZLIB libzip::zip PkgConfig::POPPLER_QT6 qpdf::libqpdf)
qink_target_defaults(QInkCore)

# Application: widgets, input handling and dialogs. Everything but
# main() and the resources is a static library, so that tests can use the widgets.
add_library(QInkApp STATIC
    src/app/appsettings.cpp
    src/app/appsettings.h
    src/app/canvas/canvasclipboard.cpp
    src/app/canvas/canvasclipboard.h
    src/app/canvas/frameclock.cpp
    src/app/canvas/frameclock.h
    src/app/canvas/pagerenderer.cpp
    src/app/canvas/pagedrawqueue.cpp
    src/app/canvas/pagedrawqueue.h
    src/app/canvas/pdfrenderqueue.cpp
    src/app/canvas/pdfrenderqueue.h
    src/app/canvas/pengestures.cpp
    src/app/canvas/pengestures.h
    src/app/canvas/pagerenderer.h
    src/app/canvas/picturedrops.cpp
    src/app/canvas/picturedrops.h
    src/app/canvas/tools/canvastool.h
    src/app/canvas/tools/canvastools.cpp
    src/app/canvas/tools/canvastools.h
    src/app/canvas/tools/erasertool.cpp
    src/app/canvas/tools/erasertool.h
    src/app/canvas/tools/handtool.cpp
    src/app/canvas/tools/handtool.h
    src/app/canvas/tools/highlightertool.cpp
    src/app/canvas/tools/highlightertool.h
    src/app/canvas/tools/pentool.cpp
    src/app/canvas/tools/pentool.h
    src/app/canvas/tools/selecttool.cpp
    src/app/canvas/tools/selecttool.h
    src/app/canvas/tools/shapegeometry.cpp
    src/app/canvas/tools/shapegeometry.h
    src/app/canvas/tools/shapetool.cpp
    src/app/canvas/tools/shapetool.h
    src/app/canvas/tools/texttool.cpp
    src/app/canvas/tools/texttool.h
    src/app/canvas/tools/tooloverlay.cpp
    src/app/canvas/tools/tooloverlay.h
    src/app/canvas/widget.cpp
    src/app/canvas/widget.h
    src/app/input/glide.cpp
    src/app/input/glide.h
    src/app/input/penbuttons.cpp
    src/app/input/penbuttons.h
    src/app/input/penproximity.cpp
    src/app/panels/dragpicture.cpp
    src/app/panels/dragpicture.h
    src/app/panels/listgesture.cpp
    src/app/panels/listgesture.h
    src/app/panels/panellist.cpp
    src/app/panels/panellist.h
    src/app/panels/pagelist.cpp
    src/app/panels/pagelist.h
    src/app/panels/savedlist.cpp
    src/app/panels/savedlist.h
    src/app/panels/sidepanel.cpp
    src/app/panels/sidepanel.h
    src/app/panels/snippetstore.cpp
    src/app/panels/snippetstore.h
    src/app/input/penproximity.h
    src/app/input/pointerinput.cpp
    src/app/input/pointerinput.h
    src/app/input/tabletapplication.cpp
    src/app/input/tabletapplication.h
    src/app/input/wheelacceleration.cpp
    src/app/input/wheelacceleration.h
    src/app/penpresets.cpp
    src/app/penpresets.h
    src/app/ui/autosave.cpp
    src/app/ui/autosave.h
    src/app/ui/backgroundopen.cpp
    src/app/ui/backgroundopen.h
    src/app/ui/colorbutton.cpp
    src/app/ui/colorbutton.h
    src/app/ui/documenttabs.cpp
    src/app/ui/documenttabs.h
    src/app/ui/tabmover.cpp
    src/app/ui/tabmover.h
    src/app/ui/dropdownbutton.cpp
    src/app/ui/dropdownbutton.h
    src/app/ui/helpbrowser.cpp
    src/app/ui/helpbrowser.h
    src/app/ui/icons.cpp
    src/app/ui/icons.h
    src/app/ui/mainwindow.cpp
    src/app/ui/mainwindow.h
    src/app/ui/menubutton.cpp
    src/app/ui/menubutton.h
    src/app/ui/pagesettingsdialog.cpp
    src/app/ui/documentsession.cpp
    src/app/ui/documentsession.h
    src/app/ui/panelcontroller.cpp
    src/app/ui/panelcontroller.h
    src/app/ui/passwordprompt.cpp
    src/app/ui/passwordprompt.h
    src/app/ui/plaintext.cpp
    src/app/ui/plaintext.h
    src/app/ui/recoverydialog.cpp
    src/app/ui/recoverydialog.h
    src/app/ui/statusdisplay.cpp
    src/app/ui/statusdisplay.h
    src/app/ui/statuslabel.cpp
    src/app/ui/statuslabel.h
    src/app/canvas/realsize.cpp
    src/app/canvas/realsize.h
    src/app/canvas/ruler.cpp
    src/app/canvas/ruler.h
    src/app/canvas/rulercontroller.cpp
    src/app/canvas/rulercontroller.h
    src/app/canvas/rulerlayer.cpp
    src/app/canvas/rulerlayer.h
    src/app/canvas/touchgestures.cpp
    src/app/canvas/touchgestures.h
    src/app/canvas/viewscroller.cpp
    src/app/canvas/viewscroller.h
    src/app/canvas/viewzoom.cpp
    src/app/canvas/viewzoom.h
    src/app/ui/realsizedialog.cpp
    src/app/ui/realsizedialog.h
    src/app/ui/statustext.cpp
    src/app/ui/statustext.h
    src/app/ui/windowactions.cpp
    src/app/ui/windowactions.h
    src/app/ui/pagesettingsdialog.h
    src/app/ui/quickmenu.cpp
    src/app/ui/quickmenu.h
    src/app/ui/quickmenu.ui
    )
target_link_libraries(QInkApp PUBLIC QInkCore Qt6::Widgets Qt6::Core Qt6::Gui)
# Draws the bundled toolbar icons (src/app/ui/icons.cpp).
target_link_libraries(QInkApp PRIVATE Qt6::Svg)
# The toolbar icons QInk shows where the desktop theme has none (artwork/toolbar/README.md),
# in the library so that the tests have them too.
file(GLOB toolbar_icons CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/artwork/toolbar/*.svg)
qt_add_resources(QInkApp toolbar_icons PREFIX /toolbar BASE ${CMAKE_SOURCE_DIR}/artwork/toolbar FILES ${toolbar_icons})
qink_target_defaults(QInkApp)

set(SOURCES
    artwork/myresource.qrc
    src/main.cpp
    )
if (WIN32)
  set(qink_file_flags 0x0L)
  if (ver_suffix)
    set(qink_file_flags VS_FF_PRERELEASE)
  endif()
  configure_file(artwork/windows/QInk.rc.in QInk.rc @ONLY)
  list(APPEND SOURCES ${CMAKE_CURRENT_BINARY_DIR}/QInk.rc)
endif()

# QInk's licence, that of Qt and of the Breeze icons compiled in, and who made what: they go with every
# copy of the program, in a folder of licences that the packages put those of the libraries in too.
set(qink_licenses LICENSE NOTICE.txt artwork/toolbar/LICENSE.LGPL-3.0)

# The application: qink on Linux, as commands are named there; QInk.app and QInk.exe elsewhere.
if (APPLE)
  set(osx_icon "${CMAKE_SOURCE_DIR}/artwork/macos/QInk.icns")
  set_source_files_properties(${osx_icon} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources")
  set_source_files_properties(${qink_licenses} PROPERTIES MACOSX_PACKAGE_LOCATION "Resources/licenses/qink")
  configure_file(artwork/macos/Info.plist.in Info.plist @ONLY)
  add_executable(qink MACOSX_BUNDLE ${osx_icon} ${qink_licenses} ${SOURCES})
  set_target_properties(qink PROPERTIES
      BUNDLE True
      MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist
  )
else()
  add_executable(qink ${SOURCES})
endif()

if (APPLE OR WIN32)
  set_target_properties(qink PROPERTIES OUTPUT_NAME QInk)
endif()
if (WIN32)
  set_target_properties(qink PROPERTIES WIN32_EXECUTABLE true)
endif()

target_link_libraries(qink PRIVATE QInkApp)
qink_target_defaults(qink)

# Installation: the application with its licences, and on Linux its desktop entry, its description for
# software centres, its icon and file types, all named by its app ID. On Windows QInk.exe goes into the top of the installation folder, as Windows
# applications are laid out, with the compiler's runtime libraries next to it.
include(GNUInstallDirs)
if (WIN32)
  set(qink_bindir .)
  set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${qink_bindir})
  include(InstallRequiredSystemLibraries)
else()
  set(qink_bindir ${CMAKE_INSTALL_BINDIR})
endif()
install(TARGETS qink
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${qink_bindir})
if (WIN32)
  install(FILES ${qink_licenses} DESTINATION licenses/qink)
elseif (NOT APPLE) # there they are in the bundle
  install(FILES ${qink_licenses} DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/qink)
endif()
if (UNIX AND NOT APPLE)
  set(app_id io.github.majd04_ad.QInk)
  install(FILES artwork/${app_id}.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES artwork/${app_id}.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
  install(FILES artwork/${app_id}.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
  install(FILES artwork/sources/qink.svg
      DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
      RENAME ${app_id}.svg)
  install(FILES artwork/icons/QInk128.png
      DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/128x128/apps
      RENAME ${app_id}.png)
endif()

# Unit tests (Qt Test), run with ctest.
option(BUILD_TESTING "Build the unit tests" ON)
if (BUILD_TESTING)
  enable_testing()
  add_subdirectory(tests)
endif()
