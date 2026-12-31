# 61. Zoom out of the canvas

- Status: Accepted
- Date: 2026-12-31

## Context

After ADR 0058 zoom was the largest part left in `widget.cpp` that is about one
subject: the zoom and its limits, the steps shown from stretched pages, the
timer that ends them, and fitting a page to the view.

## Decision

`ViewZoom` has all of these. It asks the canvas where the pages lie, has it laid
out and scrolled, and tells it by signals when the zoom changed and when the
pages are to be drawn sharp.

Drawing, laying out the canvas, its scroll bars and scrolling stay in the
canvas. Everything on the canvas needs them, not only zoom, and a class that had
them too would need most of the canvas.

The canvas keeps its public functions, such as `zoomIn()` and `zoomAround()`, as
short ones, and its signals.

## Consequences

- Nothing the user sees changes. Tests hold what a zoom step does, in which
  order it is told, when the pages are drawn sharp, and how a page is fitted.
- A zoom step, a pinch step, a pen move and scrolling take as long as before
  (measured against the version before, in turn).
- `ViewZoom` is declared before the gesture classes it asks, as they read the
  zoom. It only keeps references to them when it is made.
- `middleOfView()` is public, and `hasClockForTests()` is new, as `ViewZoom`
  needs both.
- `widget.cpp` has about 1,650 lines. What is left is mostly the canvas itself:
  painting, layout, events, and passing calls on to its parts.
