# 23. The Shapes menu

- Status: Accepted
- Date: 2026-12-07

## Context

QInk drew three shapes: a straight line (the Ruler), a circle and a
rectangle. Each was a tool with its own toolbar button, drawn by one
`ShapeTool`. The user wanted many more shapes without a longer toolbar,
which QInk keeps short (one of the reasons it replaces Xournal++).

## Decision

**Eleven shapes, one button.** In this order: Line, Arrow, Double Arrow,
Rectangle, Square, Ellipse, Circle, Triangle, Right Triangle, Polygon, Axes.
The Ruler is called the Line now.

- One drop-down Shapes button replaces the three buttons. It shows the shape
  chosen last; its icon chooses that shape, and its arrow opens the list. It
  works as the Eraser and Select buttons do.
- Tools › Shapes lists the eleven. Each pen button's list (ADR 0021) has them
  in a Shapes submenu too, but for the Polygon, built by the same code.
- Keys: <kbd>2</kbd> chooses the shape chosen last (Last Shape; the Line at
  start), <kbd>3</kbd> the Circle and <kbd>4</kbd> the Rectangle, as before.
- The quick menu keeps its Line, Circle and Rectangle buttons.

**Every shape is one ordinary stroke.** It has the pen's colour, width and line
pattern, and pressure 1 at every point. There is no format change, and export
to Xournal++ is unchanged. The points come from one pure function,
`shapePoints` (`shapegeometry`), which is tested on its own:

- Arrowheads are 4 pen widths and 6 points long, at most half the shaft.
  Their sides go out at 150° to either side of the shaft.
- The Ellipse fills the box of the drag. The Circle is drawn around where the
  drag starts, as before.
- The Triangle's apex is in the middle of the side where the drag starts. The
  Right Triangle's right angle is straight above or below where the drag
  starts.
- The Axes are two axes, each with an arrowhead, from where the drag starts.

**Shift keeps proportions.** Lines and arrows turn in 15° steps, the Rectangle
becomes a square, and the Ellipse becomes a circle. The other shapes ignore
it.

**A shape stays whole on its page.**

- Lines and arrows are cut where they meet the page edge, as the Ruler was.
- The Circle's radius stops where it touches the edge, as before.
- The Square, and the Rectangle and Ellipse with Shift, take the room the page
  has as their side, so they stay square and round at its edge.
- Every other shape's end stops at the edge.
- Then every point is moved onto the page.

**The Polygon is tapped corner by corner.**

- A tap adds a corner where the pen goes down.
- A tap within 12 pixels of the first corner closes the polygon, once it has
  three corners.
- A tap on another page ends the polygon open and starts a new one there.
- The corners are kept between gestures. So the canvas tells the chosen tool
  when it stops being chosen (`CanvasTool::leave()`), when editing finishes
  (saving, a new document, closing the window), and before undo and redo. A
  polygon of two corners or more is kept then as an open line, and undo then
  removes it whole.
- The canvas paints what the chosen tool keeps between gestures over its page
  (`paintOverPage`), also while a pen lent by a button draws.
- No pen button lends the Polygon: its corners belong to the chosen tool
  alone.

**Icons.**

- From Breeze: `draw-arrow`, `draw-ellipse`, `draw-triangle3` (the Triangle),
  `draw-triangle` (the Right Triangle), `draw-polygon` and
  `labplot-xy-plot-two-axes`.
- Drawn from Breeze parts: the Double Arrow, and the Square. Breeze's
  rectangle icon is a square already, so the Square's has a tick across each
  side.
- A theme's icon is used only under its own name. Where a theme lacks a name,
  Qt took the name without its last part, which showed `draw-arrow` for the
  double arrow and `go-down` for `go-down-add-page`. QInk's own icon shows
  instead.

Set aside:

- Showing the polygon on the tools' shared overlay, as planned. The overlay is
  fitted to the page in the middle of the view and redrawn at each zoom, so
  the corners kept between taps would vanish.
- Letting pen buttons lend the Polygon. Its corners would have no owner when
  the button is let go, and could be carried into another document.
- Keeping the shape chosen last across restarts.

## Consequences

- No change to the `.qink` format. A pen button set to the Ruler keeps
  working: its settings name stays `ruler`.
- The toolbar is two buttons shorter.
- A polygon's corner does not follow the pen while it is down.
- `tst_shapes` checks every shape's points, Shift, short arrows and drags that
  do not move. `tst_commands` and `tst_input` check:
  - every shape as one stroke of the pen;
  - shapes staying on their page and staying square at its edge;
  - Shift;
  - the polygon: closing, kept open, one corner, undo with corners waiting,
    another page, showing between taps and under a lent pen;
  - the Shapes button, Last Shape, the Tools and pen-button submenus;
  - icons by their own name.
