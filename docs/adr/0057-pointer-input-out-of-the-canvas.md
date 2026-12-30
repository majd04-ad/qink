# 57. Pointer input out of the canvas

- Status: Accepted; copy, paste and drops have left the canvas too, with ADR 0058
- Date: 2026-12-28

## Context

ADR 0055 took scrolling and the ruler out of the canvas `Widget` and left the
pointer input for later: pen, mouse, press and hold, lent tools and touch act on
each other. Their state was some twenty members among the canvas's others, and
`widget.cpp` still had 2,492 lines.

## Decision

Three classes of their own:

- `CanvasTools` has one of each tool and the cursors, and tells which object and
  which cursor belong to a `Tool`.
- `PenGestures` takes the presses, moves and releases of the pen, its eraser end
  and the mouse: which tool a gesture goes to, press and hold, the tools the
  buttons lend, the pressure, and the tool chosen. These are one class because a
  hold ends one gesture and starts another with a lent tool: apart, they would
  only hand the same state to each other.
- `TouchGestures` takes the fingers: one scrolls, two pinch, a tap writes text,
  and none does anything while the pen is near.

The canvas still gets Qt's events and says whose each is: the pen's, the mouse's,
the fingers' or the text editor's. It keeps `PointerInput`, which both gesture
classes use, the zoom, its state and the painting. The gesture classes tell what
happened by signals, which the canvas passes on under the names it had.

The canvas keeps its public functions, such as `currentTool()`, as short ones, so
that the main window need not know of the three classes. What only the tests need
of it they reach through `TestAccess` (`tests/testaccess.h`), its friend.

## Consequences

- Nothing the user sees changes, nor how long a pen move, a pinch step or a
  finger's scroll takes (measured against the version before, in turn).
- A test holds the order in which the canvas tells of a gesture: the tool is let
  go of before its release runs, which can call back into the canvas.
- `widget.cpp` has about 2,000 lines. The largest parts left are copy, paste and
  drops, zoom and view, and the page commands.
- The gesture classes hold references to the canvas's other parts, and are its
  last members: made after them, and gone before them.
