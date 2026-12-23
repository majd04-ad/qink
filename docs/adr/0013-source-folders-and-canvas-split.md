# 13. Source folders, and splitting the canvas

- Status: Accepted; the PKGBUILD it speaks of is not in the repository
- Date: 2026-12-05

## Context

All sources sat in one `src/` folder, although CMake already built them as two
libraries: `QInkCore` without widgets and `QInkApp` with them (ADR 0004, 0007).
The canvas `Widget` held a third of the code (2,642 lines in `widget.cpp`) and
did at least a dozen jobs: page positions, rendering page buffers, turning
tablet, mouse and touch events into input, edits such as select all and paste,
every tool, zoom and page navigation. Its document, page buffers and zoom were
public members that the main window and the tests changed directly.

## Decision

- `src/` is split by library: `core/` (`model/`, `formats/`, `editing/`,
  `view/`, plus `geometry` and `logging`) and `app/` (`canvas/`, `input/`,
  `ui/`, plus `appsettings`). `main.cpp` and `version.h` stay at the top, since
  CMake, the release workflow and the PKGBUILD read `version.h` there. Project
  headers are included by their path from `src/`; nothing in `core/` includes
  `app/`. `tools.*` became `core/geometry.*`.
- The canvas's members are private; the main window and tests use accessors
  (`editor()`, `zoom()`, `pageBuffers()`, ...), and Clone Window copies a
  canvas through `Widget::cloneFrom`.
- `QInkDoc::PageLayout` (core) knows where a document's pages lie on the
  canvas at a zoom: page tops, the page at a height, canvas and page
  positions, and the canvas size, all with page heights rounded up to whole
  pixels.
- `Editor` (ADR 0011) gains the edits the canvas used to build itself: select
  all, release, paste, cut, delete, send to back, and the selections for an
  image or text from the system clipboard. Each is one undo step.
- `PageRenderer` (app) owns the page buffers and renders pages, dirty regions,
  the grid, strokes being drawn and empty shape overlays. The canvas passes it
  the zoom, display scale and grid with each call, and still copies the
  buffers to the screen itself. The double-buffered overlay design is
  unchanged; only its owner is.
- `PointerInput` (app) turns tablet and mouse events into one `PointerEvent`
  (press, move or release), leaves the mouse out while the pen is near or
  down, and gives one finger's scroll distance. The canvas acts on
  `PointerEvent`s in `handlePointer`.

## Consequences

- The layers show in the folders and in every include. Code that needs no
  widgets (`PageLayout`, the edits) is tested without a canvas, and the
  renderer and input without a window.
- Scrolling to a page now uses the same rounded page heights as painting; it
  used unrounded ones and drifted by less than a pixel per page.
- `widget.cpp` is down to about 2,350 lines. Most of what remains is the
  tools: each tool's progress lives in members of `Widget`, and
  `handlePointer` picks the tool's code by the current tool and state. Moving
  the tools into classes of their own is the next step, and a larger change
  to the drawing path; it needs its own decision.
