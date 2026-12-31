# 58. Copy, paste and drops out of the canvas

- Status: Accepted; zoom has left the canvas too, with ADR 0061
- Date: 2026-12-29

## Context

After ADR 0057 `widget.cpp` still had 2,005 lines, and copy, paste and drops
were the largest part of it that is about one subject. They need little of the
canvas: its document and state, where the view is, the grid, and that a gesture
under way, the text being written or the selection ends first.

## Decision

Two classes of their own:

- `CanvasClipboard` copies, cuts and pastes: elements, pictures, text and whole
  pages, through the clipboard all windows share and the system's. The prompt
  for the password of a pasted PDF page goes with it.
- `PictureDrops` takes the pictures dragged over the canvas: which are taken,
  how a dropped one is read and made smaller, and where it lands.

They are two because they share no code, only the canvas and the two signals
that tell of a picture. The canvas passes their signals on under the names it
had, still gets Qt's drag events, and keeps its public functions, such as
`copy()`, as short ones. Only `putOnSystemClipboard()` is gone from it: nothing
but copy and cut used it.

Dragging a selection out of the view, to the Saved list, stays in the canvas:
it is the select tool's, and uses no clipboard.

## Consequences

- Nothing the user sees changes. Tests hold the order in which the canvas, its
  undo stack and the clipboards tell of a copy, a cut, a paste and a drop.
- The tests' display never says that QInk owns the system clipboard, so no test
  reaches the paste of QInk's own copy while it does.
- Both classes hold references to the canvas and to `PenGestures`. They come
  after the gesture classes, so these are no longer the canvas's last members,
  as ADR 0057 says.
- `pagePosToGrid()` is public, as both classes need it.
- `widget.cpp` has about 1,750 lines. The largest parts left are zoom and view,
  and the page commands.
