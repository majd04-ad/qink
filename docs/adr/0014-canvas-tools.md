# 14. Canvas tools as classes, and lent tools

- Status: Accepted; the shapes grew to eleven with ADR 0023, and its Ruler is
  the Line; the tools and cursors are in `CanvasTools`, and the gestures in
  `PenGestures`, with ADR 0057
- Date: 2026-12-05

## Context

After ADR 0013 most of the canvas `Widget` was its tools: the progress of each
tool's gesture lived in members of `Widget` (the stroke being drawn, the shape
overlay, the selection's grab zone and angle, the text editor, ...), and
`handlePointer` chose the code to run by a cascade of checks on the current
tool and state. Two parts of it went wrong together:

- A press with the eraser end or the pen's middle button switched tools
  through the main window (the canvas emitted `eraser()` or `hand()`, the
  main window chose that tool), and the release switched back the same way,
  through a signal per tool. There was no signal for text, so text never came
  back, and choosing the select tool again let go of the selection.
- Every release ran the generic "switch back" before the state's own release
  code, and a gesture could fall through from one state's code to another's.

## Decision

- Each tool is a class in `app/canvas/tools/` behind one interface,
  `CanvasTool`: `press`, `move` and `release` of one gesture, and
  `paintOverPage` for what it shows while it works. `PenTool`, `ShapeTool`
  (ruler, circle, rectangle), `EraserTool` (eraser, stroke eraser),
  `SelectTool` (lasso, rectangle), `SelectionTransformTool` (moving,
  rotating and resizing the selection shown), `TextTool` and `HandTool`. A
  tool keeps its own progress.
- Tools reach the canvas only through `ToolHost`, which `Widget` implements:
  the editor, page layout, zoom, renderer, pen style, grid, state, repaints,
  scrolling, status text and input. It lists what a tool may do, and nothing
  else of the widget.
- A gesture goes to one tool, the one that got its press, until the button
  that started it is released. On a press the canvas picks the tool: a shown
  selection takes presses on its parts with any tool but the hand, then the
  eraser end lends the eraser and the middle button the hand, else the chosen
  tool.
- A lent tool lives in the canvas, not the main window: `currentTool()`
  reports it while it is lent, the canvas sets its cursor and asks the main
  window to update, and the release gives back the chosen tool without
  choosing it again. The main window's eraser button shows the eraser in use,
  or else the one chosen last.
- The canvas keeps `State` (now `CanvasState`, shared with the tools), since
  painting, undo and the main window's menus read it. Only states whose edits
  dirty pages as the pen moves (text, moving, rotating and resizing the
  selection) run the timer that renders dirty regions; the others paint what
  they draw themselves.
- The painting pipeline is unchanged: the pen still draws onto the page
  buffers, shapes onto an overlay the canvas paints over their page.

## Consequences

- `widget.cpp` went from about 2,350 to 1,230 lines. A new tool is a class
  and a case in `Widget::canvasTool` and `toolCursor`.
- Lent tools give back any tool, text and select included, and keep the
  selection. Dragging the view with the hand tool no longer lets go of the
  selection either.
- A press during a gesture (a right click while drawing) changes nothing; the
  quick menu opens only between gestures.
- `ToolHost` is a second base class of `Widget`, privately: tools get a
  `ToolHost &`, the rest of the application sees the widget as before.
- The selection test on the canvas (`dragTheSelection`) and the lent-tool
  tests in `tst_input` pin the behaviour; the extraction commits were checked
  against the code before them.
