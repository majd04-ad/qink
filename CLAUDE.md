# CLAUDE.md

This file provides architectural, coding, and project management guidance for Claude Code (`claude.ai/code`) when working in the **QInk** repository.

## 1. Project Identity & Core Principles
- **Project:** **QInk** (formerly MrWriter; app ID `io.github.majd04_ad.QInk`), a low-latency, stylus-first digital blackboard and handwriting application built with modern C++20 and Qt6 (`QtWidgets`).
- **License & Attribution:** **GPL-3.0-or-later**. Always preserve existing upstream copyright headers (`Thomas Leitz`) in modified files, and prepend new copyright notices above upstream headers when creating or substantially refactoring modules.
- **Architectural Tenet:** Keep runtime dependencies strictly minimal: today `Qt6::Core`, `Qt6::Gui`, `Qt6::Widgets`, `Qt6::Svg` (for the icons, ADR 0015), zlib and libzip (`.qink` files are ZIP archives, ADR 0031), poppler-qt6 (reads and draws PDF pages) and qpdf (writes PDFs with notes over their pages) (plus `Qt6::Test` for the tests). The oldest Qt supported is **6.8** (LTS), which CI builds with on Linux, macOS and Windows alike (ADR 0017): Qt API added after 6.8 needs a fallback, so check when an API arrived before using it. Preserve the double-buffered overlay pixmap canvas architecture unless an explicit architectural change is approved.

---

## 2. Build, Test & Verification Commands
Always configure out-of-tree and export `compile_commands.json` so the `clangd` language server resolves symbols accurately.

```bash
# Configure (Debug with full compiler warnings and compile commands)
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

# Build application and test targets (Generator agnostic)
cmake --build build

# Run unit tests
ctest --test-dir build --output-on-failure

# Run natively on Wayland
QT_QPA_PLATFORM=wayland ./build/bin/qink

# Run with fractional scale verification
QT_SCALE_FACTOR=1.25 QT_QPA_PLATFORM=wayland ./build/bin/qink

# Format C++ files (KDE style from .clang-format)
clang-format -i $(git ls-files 'src/*.cpp' 'src/*.h' 'tests/*.cpp' 'tests/*.h')
```

---

## 3. Repository Layout
- `src/` — The C++ sources, in two halves that build as two static libraries. Project headers are included by their path from `src/` (`#include "core/model/stroke.h"`).
  - `core/` — The `QInkCore` library, without widgets (Qt Core and Gui only): the document model in `model/` (`document`, `page`, `pagelist`: the pages, shared with copies until changed, `pagebackground`: the paper, Xournal++'s styles, `element`, `elementlist`: a page's elements, to read only, `stroke`, `strokeoutline`: a stroke as one path to fill, `text`, `image`, `selection`, and `pdfsource`: a PDF a page shows, its bytes shared and never changed), the file formats in `formats/` (`qinkdoc`, `xopp`, `xopppictures`: the pictures of a `.xopp`, taken out of its XML and kept once (ADR 0052), `gzip`, `safewrite`: files replaced in one step, or in place without losing what they had (ADR 0049), written as they are made (ADR 0051), `pdfreader`: PDFs' page sizes and pictures of their pages, with poppler, and `pdfexport`: Export PDF, the notes laid over the PDF's pages with qpdf, `container`: ZIP archives, as `.qink` files are, read in memory and written to a device, `fontattributes`: a text's font as attributes, and Qt's font strings in older files, `xmltext`: the characters XML cannot hold, cleaned from texts and files, `xmlbounds`: which XML is read at all, `xmlpieces` and `readthreads`: a document's XML cut into pieces of pages, each read on a thread, `loadprogress`: how far reading has come, and Cancel, `sizelimit`: how large a document may be, `numbertext` and `strokepoints`: the numbers of files, written, read and put right, and `clipboardformat`: pages and elements on the system clipboard as QInk XML, for any QInk; `recovery`: the copies of unsaved work, their descriptions, locks and leftovers, and `recoverywriter`, the thread that writes them and the files a window saves), the editing model in `editing/` (`editor`: document, selection and undo stack, with its undo `commands`), where the pages lie on the canvas, and the canvas in the view of it, in `view/` (`pagelayout`, `canvasplace`), plus polygon helpers (`geometry`, with `Lasso`: which points a lasso contains) and the `logging` categories. Nothing in `core/` includes anything from `app/`.
  - `app/` — The `QInkApp` library: the canvas in `canvas/` (`widget`: the canvas, as large as the view, the scroll bars saying which part of the document it shows; canvas positions and view positions are converted by `toView` and `fromView` only, ADR 0053; `pagerenderer`, which owns its page buffers; `pagedrawqueue`, which draws pages on worker threads, for the canvas and for the thumbnails; `frameclock`: a tick for each frame the screen takes; `realsize`: the zoom at which paper has its real size; `ruler` and `rulerlayer`: the ruler and the layer it lies on; `pdfrenderqueue`, which draws PDF pages on a thread of its own and keeps their pictures; and in `tools/` one class per tool behind the `CanvasTool` interface, reaching the canvas through `ToolHost`: `pentool`, `highlightertool`, `shapetool`, `erasertool`, `selecttool`, `texttool`, `handtool`; `shapegeometry`: the points of each shape; and `tooloverlay`, the overlay the highlighter and shape tools show their gestures on, which the canvas keeps ready), input in `input/` (`pointerinput`: tablet, mouse and touch events as the canvas acts on them; `penproximity`; `penbuttons`: what the pen's buttons do; `glide` and `wheelacceleration`: how scrolling moves on and speeds up; and `tabletapplication`, which runs QInk and owns its main windows, ADR 0044), the side panel in `panels/` (`sidepanel`: the dock and its tabs; `panellist`: a list read by pen, mouse and finger as the canvas is, through `listgesture`; `pagelist`: the Pages tab; `savedlist`: the Saved tab, showing the drawings `snippetstore` keeps, one file each in the data folder, for all QInk windows; `dragpicture`: what is dragged, following the pen over the window), windows and dialogs in `ui/` (`mainwindow`, `quickmenu`, `colorbutton`, `dropdownbutton`: a toolbar button whose arrow opens its list, below the icon in a vertical toolbar, `pagesettingsdialog`, `realsizedialog`: measuring the screen, `statustext` and `statuslabel`: what the status bar says, and its parts, `backgroundopen`: files read and exports written on a thread while the window stays painted, `autosave`: when a window's copy of unsaved work is written, `recoverydialog`: the copies offered at start, `passwordprompt`: asks a PDF's password, `plaintext`: message boxes and dialogs that show names as they are, never as HTML, `helpbrowser`, which shows the manual with the icons the window shows, and `icons`: the theme's icons, or QInk's own in the palette's colours), the settings file (`appsettings`), and the pen colours, widths and line patterns the main window offers (`penpresets`).
  - `main.cpp` and `version.h` (read by CMake and the release workflow) stay at the top. The `qink` executable is `main.cpp` and the resources, linked with `QInkApp`. Binaries go to `build/bin/`.
- `artwork/` — The Qt resource manifest (`myresource.qrc`: the cursor images in `images/`, the manual and the window icon), the toolbar icons shown where the desktop theme has none (`toolbar/`: Breeze SVGs and four put together from their parts, compiled into `QInkApp`; see its `README.md`), application icons (Linux, macOS `.icns`, Windows `.ico`, made from `sources/qink.svg` by `sources/make_app_icons.py`), the freedesktop `.desktop` file, MIME types and AppStream metainfo (a new version is added to its releases), and the macOS `Info.plist.in` and Windows `QInk.rc.in`, which CMake fills in with the version, and the Windows installer (`windows/QInk.iss`, Inno Setup, ADR 0054).
- `docs/` — The user manual (`QInkDoc.md`, rendered to the bundled `QInkDoc.html` by `make_doc.sh`), the description of the `.qink` format (`file-format.md`), a draft of another format that was never built (`line-based-file-format.md`), how a release is made (`releasing.md`), the pictures of the window (`screenshots/`: `notes.png` for the README, `notes-small.png` for the AppStream metainfo, which names it by its commit), and Architecture Decision Records (`docs/adr/`; one that changes an older one is named in the older one's Status line).
- `tests/` — Headless `Qt6::Test` unit tests run by `ctest` on the `offscreen` platform: reading PDFs (`tst_pdf`), the `.qink` format as described, with files kept from earlier versions (`tst_qinkformat`), file formats and PDF export (`tst_fileformat`), Xournal++ import and export (`tst_xopp`), pictures as a document holds them, with their limits and placeholders (`tst_pictures`), damaged and crafted files (`tst_damagedfiles`), the document model (`tst_model`), the editing model and undo commands without a canvas (`tst_editor`), copies of unsaved work and the thread writing them (`tst_recovery`), the undo commands, main window, page renderer and canvas on a real `Widget`, and when copies of unsaved work are written and offered (`tst_commands`), pen, eraser end, pen buttons (and the tools they lend), mouse and touch input on a real main window, its tool and pen actions and the quick menu's buttons, the side panel's lists, and `PointerInput` and `ListGesture` alone (`tst_input`), settings (`tst_settings`), the points of each shape (`tst_shapes`), the ruler (`tst_ruler`), how strokes look and how pages, edits and thumbnails are drawn on worker threads (`tst_drawing`, with `lookcompare.h` and the reference pictures in `tests/data/look/`), the icons, with no icon theme (`tst_icons`), and QInk run from start to end, whose exit status tells of a crash as it quits (`tst_quit`, not a Qt Test); `tst_commands_scaled125`, `150`, `175` and `200`, and likewise `tst_input_scaled…`, run the canvas tests again at those display scales, and `tst_drawing_scaled125` and `150` the drawing tests, on a large offscreen screen (`tests/data/largescreen.json`). Sample documents in `tests/data/`; `pagesummary.h` describes a page as text for comparing pages; `answermodals.h` answers the dialogs a test opens, and closes and fails on those it does not; `canvasview.h` gives the canvas's positions as its widget's and pictures of what is in view; `dragevents.h` makes drag events as every supported Qt takes them; `qinkfiledata.h` gives a document's file as bytes; `failedwrites.h` makes writes stop part way, without a device or root's say in it, and folders no file can be made in; `nomemory.h` is an element there is no memory to write or draw; `photofixture.h` makes JPEGs with an EXIF orientation, as cameras write them; `pdffixtures` makes the PDFs the tests use, with qpdf.
- `NOTICE.txt` — whose work QInk and its packages contain, under which licences; it goes with every copy.
- `.github/workflows/` — CI: build and test on Linux, macOS and Windows (`build.yml`), and the release packages for version tags (`release.yml`, ADR 0012).
- `.github/scripts/` — How CI and the packages build libzip, poppler and qpdf; `check-install.sh`: the installed desktop entry, metainfo, file types and licences are right; `check-installer.ps1`: the Windows installer installs, updates and uninstalls; `apprun-hook.sh`: what the AppImage sets before QInk starts.

---

## 4. C++20 & Qt6 Coding Standards

### Language & Compiler Hygiene
- Target **C++20** (`CMAKE_CXX_STANDARD 20`, `CMAKE_CXX_STANDARD_REQUIRED ON`).
- Compile with `-Wall -Wextra -Wpedantic -Wshadow -Wold-style-cast` (`/W4 /permissive-` with MSVC), as `CMakeLists.txt` does. CI builds with `-DQINK_WERROR=ON`: a warning on any system fails it.
- **Zero Warning Suppression:** Fix all compiler and Qt deprecation warnings at their source; never silence warnings with preprocessor macros or `#pragma` directives.

### Modern Qt6 Idioms
- **Signals & Slots:** Exclusively use compile-time checked pointer-to-member syntax:
  ```cpp
  connect(sender, &Sender::signalName, receiver, &Receiver::slotName);
  ```
  Never use string-based `SIGNAL(...)` or `SLOT(...)` macros.
- **Stylus & Pointer Input:** Read stylus coordinates and tilt via `QTabletEvent::position()`, `globalPosition()`, `pressure()`, `xTilt()`, `yTilt()`, and `pointingDevice()->pointerType()`.
- **Hover & Enter Events:** Match Qt6 event signatures strictly (`void enterEvent(QEnterEvent *event) override`).
- **Text & XML Serialization:** Use UTF-8 `QXmlStreamReader`, `QXmlStreamWriter`, and `QStringConverter`.
- **Containers & Regex:** Prefer `QRegularExpression` for pattern matching, standard containers (`std::vector`, `std::list`) for non-Qt data structures, and `qsizetype` for Qt container indexing.

### Ownership, Naming & Header Order
- **Memory Management:** Rely on Qt parent-child ownership for `QObject` and `QWidget` hierarchies, and `std::unique_ptr` or value semantics for non-`QObject` model objects. Raw `new` is only valid when ownership is immediately transferred to a parent `QObject` or layout.
- **Naming Conventions:**
  - Classes, Structs & Enums: `PascalCase` (`StrokeCanvas`, `QuickMenu`)
  - Methods & Local Variables: `camelCase` (`updateOverlayPixmap`, `strokeWidth`)
  - Member Variables: `m_camelCase` (`m_activeTool`, `m_undoStack`)
  - Constants & Enumerators: `PascalCase` or `kCamelCase`
- **Include Order:** Order includes from most specific to most general:
  1. Corresponding module `.h` file
  2. Project headers (`"..."`)
  3. Qt headers (`<QWidget>`, `<QPainter>`)
  4. C++ standard library headers (`<memory>`, `<vector>`)

---

## 5. Wayland, HiDPI & UI/UX Guardrails
- **Wayland Popup Positioning:** Never position floating menus or radial selectors (such as `Quickmenu`) using global screen coordinates (`move(QCursor::pos())`) or frameless top-level tool windows. Always parent popups to an active `QWidget` and present them as `Qt::Popup` (`xdg_popup`) via `popup()` and `mapToGlobal()` so Wayland compositors place them accurately across multi-monitor and fractional-scaling setups.
- **Fractional HiDPI & Crisp Rendering:**
  - Qt 6 defaults to Pass-Through fractional scaling natively. Do not manually force integer rounding.
  - Perform all stroke geometry and canvas rendering in logical `qreal` coordinates, scaling backing pixmaps by `devicePixelRatioF()` so strokes remain crisp at arbitrary fractional display scales.
- **Theme-Native Styling:**
  - Never hardcode light-mode hex colors (`#ffffff`, `#000000`) in UI chrome. Derive surfaces, borders, and accents from `QPalette` roles (`QPalette::Window`, `QPalette::Base`, `QPalette::Highlight`) so the interface adapts natively to desktop dark and light themes.
  - Use scalable SVG icons (`Qt::Svg`) and `QIcon::fromTheme(...)` with bundled SVG fallbacks.
- **XDG Base Directory Compliance:** Store configuration in `QStandardPaths::AppConfigLocation` and autosave/crash-recovery snapshots in `QStandardPaths::AppDataLocation`. Never write dotfiles directly into `$HOME`.

---

## 6. Project Management & Workflow Rules

### Execution Discipline
1. **Plan Before Broad Changes:** Before modifying more than 3 files or altering core abstractions, inspect affected headers and callers and outline a concise file-by-file plan.
2. **Atomic Conventional Commits:** Keep commits focused on single logical changes using standard prefixes:
   - `build:` CMake configuration, dependencies, packaging
   - `fix(wayland):` / `fix(input):` scoped bug fixes
   - `feat(ui):` / `feat(canvas):` scoped feature additions
   - `refactor:` internal restructuring with no behavior change
   - `test:` unit and integration tests
   - `docs:` documentation and ADRs
3. **Mandatory Build & Test Gate:** Never complete a task with compiler errors, new warnings, or failing tests. Run `cmake --build build` and `ctest --test-dir build` after every C++ or CMake edit.
4. **File Format Stability:** Maintain strict backward compatibility with `.qink` (and the older `.moj`) documents, and keep importing `.xoj` and importing and exporting `.xopp` (`src/core/formats/xopp.cpp`). `docs/file-format.md` describes the `.qink` format whole. Any schema extension must increment an explicit version attribute (`DOC_VERSION`; `DOC_READ_VERSION` too if an older QInk must not open such a file) while preserving read compatibility with existing files, be written into `docs/file-format.md`, and keep a file of the new version in `tests/data/format/`; the files kept there never change.
5. **Architecture Decision Records (`docs/adr/`):** Document major architectural choices (such as external rendering libraries, undo-stack changes, or storage extensions) as numbered Markdown records (`0001-title.md`) capturing context, decision, and trade-offs.

---

## 7. Explicit Confirmation Required
Request confirmation before performing any of the following:
- Adding external dependencies beyond core `Qt6` modules.
- Modifying `.qink` or `.xoj` XML schemas or default file extensions.
- Replacing the overlay pixmap canvas rendering pipeline.
- Removing legacy upstream modules or altering GPL-3.0 license headers.