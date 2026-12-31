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

# Not for Claude: running build/bin/qink, even with --version, works on the real settings and files.
# Check behaviour with the tests. The user runs the app:
#   QT_QPA_PLATFORM=wayland ./build/bin/qink
#   QT_SCALE_FACTOR=1.25 QT_QPA_PLATFORM=wayland ./build/bin/qink   (fractional scale)

# Format C++ files (KDE style from .clang-format)
clang-format -i $(git ls-files 'src/*.cpp' 'src/*.h' 'tests/*.cpp' 'tests/*.h')
```

---

## 3. Repository Layout
What each file does is told by the comment at the top of its header. What the files do not tell:
- `src/core/` (`QInkCore`: model, formats, editing, page positions) has no widgets (Qt Core and Gui only) and includes nothing from `src/app/` (`QInkApp`: canvas, input, panels, windows). Project headers are included by their path from `src/` (`#include "core/model/stroke.h"`).
- `src/app/canvas/widget` is as large as the view, the scroll bars saying which part of the document it shows. Canvas positions and view positions are converted by `toView` and `fromView` only (ADR 0053).
- One class per tool in `src/app/canvas/tools/`, behind `CanvasTool`, reaching the canvas through `ToolHost`.
- A PDF's bytes (`pdfsource`) and the pages (`pagelist`) are shared between copies: the bytes never change, the pages are copied when changed.
- Files are replaced in one step, or in place without losing what they had, through `safewrite` (ADR 0049), and written as they are made (ADR 0051).
- Names shown in message boxes and dialogs go through `plaintext`, so that they are never read as HTML.
- `src/version.h` is read by CMake and the release workflow.
- `docs/QInkDoc.html` is made from `docs/QInkDoc.md` by `docs/make_doc.sh` and compiled into the app. `docs/line-based-file-format.md` is a draft that was never built. How a release is made: `docs/releasing.md`.
- The AppStream metainfo names `docs/screenshots/notes-small.png` by its commit, and gets each new version in its releases.
- An ADR that changes an older one is named in the older one's Status line.
- Tests run on the `offscreen` platform through `ctest`; those of the canvas and the windows (`QINK_SCALED_TESTS` in `tests/CMakeLists.txt`) and `tst_drawing` run again at other display scales (`tst_pen_scaled125` and so on). Each `tst_*.cpp` is about one subject, told at its top. `tests/*.h` holds the shared helpers (windows and canvases to test with, dialogs answered, writes that fail, no memory, drag events): look there before writing one. What only tests need of a class's private parts goes through `tests/testaccess.h`.
- `NOTICE.txt` says whose work QInk and its packages contain, under which licences; it goes with every copy.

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
- **Text & XML Serialization:** Use UTF-8 `QXmlStreamReader`, `QXmlStreamWriter`, and `QStringConverter`.
- **Containers & Regex:** Prefer `QRegularExpression` for pattern matching, standard containers (`std::vector`) for non-Qt data structures, and `qsizetype` for Qt container indexing.

### Ownership, Naming & Header Order
- **Memory Management:** Rely on Qt parent-child ownership for `QObject` and `QWidget` hierarchies, and `std::unique_ptr` or value semantics for non-`QObject` model objects. Raw `new` is only valid when ownership is immediately transferred to a parent `QObject` or layout.
- **Naming Conventions:**
  - Classes, Structs & Enums: `PascalCase` (`PageRenderer`, `QuickMenu`)
  - Methods & Local Variables: `camelCase` (`emptyOverlay`, `penWidth`)
  - Member Variables: `m_camelCase` (`m_document`, `m_undoStack`)
  - Constants & Enumerators: `PascalCase` or `kCamelCase`
- **Include Order:** Order includes from most specific to most general:
  1. Corresponding module `.h` file
  2. Project headers (`"..."`)
  3. Qt headers (`<QWidget>`, `<QPainter>`)
  4. C++ standard library headers (`<memory>`, `<vector>`)

---

## 5. Wayland, HiDPI & UI/UX Guardrails
- **Wayland Popup Positioning:** Never position floating menus or radial selectors (such as `QuickMenu`) using global screen coordinates (`move(QCursor::pos())`) or frameless top-level tool windows. Always parent popups to an active `QWidget` and present them as `Qt::Popup` (`xdg_popup`) via `popup()` and `mapToGlobal()` so Wayland compositors place them accurately across multi-monitor and fractional-scaling setups.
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
1. **Plan Before Broad Changes:** Before altering core abstractions, inspect affected headers and callers and outline a concise file-by-file plan.
2. **Atomic Conventional Commits:** Keep commits focused on single logical changes using standard prefixes:
   - `build:` CMake configuration, dependencies, packaging
   - `fix(wayland):` / `fix(input):` scoped bug fixes
   - `feat(ui):` / `feat(canvas):` scoped feature additions
   - `refactor:` internal restructuring with no behavior change
   - `perf(core):` / `perf(canvas):` faster or smaller, with no other behavior change
   - `test:` unit and integration tests
   - `docs:` documentation and ADRs
3. **Mandatory Build & Test Gate:** Never complete a task with compiler errors, new warnings, or failing tests. After C++ or CMake changes, run `cmake --build build` and `ctest --test-dir build` before committing or reporting the work done.
4. **File Format Stability:** Maintain strict backward compatibility with `.qink` (and the older `.moj`) documents, and keep importing `.xoj` and importing and exporting `.xopp` (`src/core/formats/xopp.cpp`). `docs/file-format.md` describes the `.qink` format whole. Any schema extension must increment an explicit version attribute (`DOC_VERSION`; `DOC_READ_VERSION` too if an older QInk must not open such a file) while preserving read compatibility with existing files, be written into `docs/file-format.md`, and keep a file of the new version in `tests/data/format/`; the files kept there never change.
5. **Architecture Decision Records (`docs/adr/`):** Document major architectural choices (such as external rendering libraries, undo-stack changes, or storage extensions) as numbered Markdown records (`0001-title.md`) capturing context, decision, and trade-offs.
6. **New Features in Their Own Class:** A new feature gets a class of its own; `Widget` and `MainWindow` only make it and pass calls and signals on. Every plan says in which class and file the feature lives.

---

## 7. Explicit Confirmation Required
Request confirmation before performing any of the following:
- Adding external dependencies beyond core `Qt6` modules.
- Modifying `.qink` or `.xoj` XML schemas or default file extensions.
- Replacing the overlay pixmap canvas rendering pipeline.
- Removing legacy upstream modules or altering GPL-3.0 license headers.