# 27. Ruler

- Status: Accepted
- Date: 2026-12-07

## Context

Drawing a straight line with the pen meant the Line shape, which draws a
line from where the pen goes down to where it lifts, with no pressure. The
user asked for a ruler like a real one, laid on the page: moved and turned
with the fingers, and drawn along with the pen.

## Decision

**View › Ruler** (Shift+R, the Breeze `tool-measure` icon, on the view
toolbar) shows the ruler level in the middle of the view; choosing it again
puts it away. Starting or opening a document puts it away. It is not part of
the document: not saved, printed or exported, and the file format is
unchanged.

**It lies on a page and measures it** (`Ruler`, in
`src/app/canvas/ruler.{h,cpp}`):

- Its place is a page, a point on it and an angle. It scrolls with the page,
  keeps its spot through a zoom, and stays on its page when pages are added
  or removed before it, or lies on the page that takes its own page's place.
- It zooms with the page: numbered 0 to 20 cm and 2.5 cm across in the
  page's centimetres, so a line from 0 to 1 is 1 cm on the page at any zoom,
  and a real centimetre at 100% (ADR 0026).
- Ticks every millimetre on both long edges, longer every 5 and every 10;
  its angle counterclockwise, 0° to under 180°, in the middle.
- Its body is the window colour, a little see-through; its ink the text
  colour, one pixel wide at any zoom.

**The pages lie on a desk and the ruler on both.** It is painted by its own
see-through widget (`RulerLayer`, in `src/app/canvas/rulerlayer.{h,cpp}`)
over the canvas in the scroll area's viewport, as large as the ruler's
bounding box, not by the canvas: it shows whole where it reaches past a
page's edge onto the grey around the pages. The pen, the mouse, fingers and
drops go through it (`Qt::WA_TransparentForMouseEvents`). It takes part only
in the repaints that meet it, and paints only the ticks and numbers there,
so drawing elsewhere costs nothing more. It is placed again when the ruler
moves or turns, the view scrolls or zooms (once per zoom step), pages change
size or are added or removed, or the colours change. The canvas deletes it.

**Fingers move and turn it.** A touch whose first finger lands on the ruler
is the ruler's: one finger moves it, two turn it about their middle and
move it, and it holds at every 15° within 2°. A third finger stops it. A
finger beside it scrolls and zooms as before. As ADR 0020 has it, fingers
do nothing while the pen is near, and putting the ruler away under a finger
leaves that touch ignored until it lifts.

**The pen and the highlighter draw along it.** A stroke started within 12
pixels of a long edge, on it or beside it, has each point put on the edge's
line, which goes on past the ruler's ends, with the pressure given, until the
pen lifts. The edge is kept in page units, so a zoom while drawing keeps to
it. A stroke started away from the edges is drawn as before. The other tools,
a tool a pen button lends by press and hold (which starts where the pen is,
not on the edge), and a press after a lost release ignore the ruler.

Set aside:

- Real centimetres at any zoom, as first planned: the user chose a ruler
  that measures the page, as one lying on paper does.
- Painting the ruler on the canvas: it was cut off at the pages' edge.
- A layer as large as the view: it would repaint with every stroke anywhere.
- Saving the ruler's place in the document, and a ruler for the mouse alone:
  not asked for.

## Consequences

- The ruler's body is the window colour, often the desk's own: over the
  desk only its outline, ticks and numbers show, as on a clear ruler. The
  user kept it so.
- Strokes along the ruler are ordinary strokes: Xournal++ and PDF export
  see nothing new.
- Tests: `tst_ruler` (outline, edges, projection, angle snap and display,
  ticks a centimetre apart, numbers 0 to 20, painting only the region asked);
  `tst_commands` (shown in the middle, measuring the page, kept through a
  zoom and page changes, painted over the page and over the desk, scrolling
  leaving nothing behind, placed where it lies after the view changes and
  once per zoom step, deleted with its canvas, put away by a new document);
  `tst_input` (fingers moving and turning it, over the desk too; the pen
  near; strokes along either edge at several zooms; the highlighter; other
  tools; press and hold; a lost release; the pen and the mouse through it to
  the page).
