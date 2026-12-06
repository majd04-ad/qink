# 19. The highlighter, and one overlay for the tools' gestures

- Status: Accepted
- Date: 2026-12-06

## Context

QInk had no highlighter. Most of what one needs was there already:

- Strokes keep a see-through colour in `.qink` files.
- `Stroke::paint` draws a see-through stroke of one width as a single line, so
  it is even where it crosses itself.
- Xournal++ highlighter strokes are imported as see-through strokes, with
  Xournal++'s alpha `0x7f`, and exported back as highlighter strokes (ADR
  0009).

What was missing was drawing one. The pen paints each new segment straight
onto the page's buffer as it moves. A see-through stroke painted that way is
darker wherever segments overlap: at every join, and where it crosses itself.

The ruler, circle and rectangle already showed their gestures on an overlay
over the page, a transparent pixmap of the page buffer's size, made anew and
filled at every pen-down. At 400% zoom on a 200% display, filling one took up
to 23 ms: a pause before the gesture showed.

## Decision

The highlighter:

- is a tool of its own (`Tool::HIGHLIGHTER`, `HighlighterTool`), with its own
  button after the pen, an entry in the Tools menu and the quick menu, and the
  shortcut `8`. Its icon is Breeze's `draw-highlight`;
- draws in the pen's colour at alpha `0x7f`, Xournal++'s, 6 times as wide as
  the pen (Medium, 1.41, gives 8.46, about Xournal++'s default highlighter
  width), always as a solid line, without pressure, whatever the Pressure
  switch says (ADR 0018);
- stays on the page it starts on: positions off it move to its nearest edge.
  Put down off the pages, as between two, it draws nothing until it reaches
  one. A stroke too short to see is a dot, as the pen's is;
- is saved as an ordinary see-through stroke. The `.qink` format does not
  change, and Xournal++ export writes it as a highlighter stroke;
- is drawn on top of the ink beneath it, which shows through it, tinted.
  Drawing highlights under the ink would change how pages are painted.

While a highlight is drawn it shows on an overlay, not on the page's buffer.
Each move clears the overlay around the newest segment and strokes again, as
one path, the segments that reach into that region. So one stroke is even
everywhere, also while it is drawn, and a second stroke over it is darker, as
two strokes are. The region is grown to whole device pixels, so that at a
display scale such as 125% no pixel is cleared only in part and drawn over.
A move takes about 0.2 ms however long the stroke is. When the pen lifts, the
stroke goes into the document as one undo step, and the page is drawn again
from the document where it lies. A zoom while drawing puts the stroke so far
into the document, and the next move starts a new one.

The overlay (`ToolOverlay`) belongs to the canvas, one for every tool that
shows its gesture on one: the highlighter, ruler, circle and rectangle.

- It is made ready when such a tool is chosen and when a zoom settles, and let
  go when another tool is chosen. A tool lent for a gesture, such as the
  eraser at the pen's other end, leaves it as it is.
- It is made from memory the system gives zeroed, which is transparent,
  wrapped in the pixmap without a copy (`PageRenderer::emptyOverlay`), not
  filled. A pen-down now takes 0.1 to 0.3 ms.
- It notes the squares of 64 device pixels each gesture drew into, and when
  the gesture ends it clears only those.
- A shape being dragged covers its outline with thin rectangles, and each move
  clears and repaints only those of the outline it had and the one it has,
  not the box around them. A circle the size of the view at 400% on a 200%
  display takes about 3 ms a move, down from 11.

Set aside:

- Painting the highlight onto the page's buffer segment by segment, as the
  pen does: it darkens every overlap.
- Redrawing the whole stroke at every move: 11 ms a move after 1600 points.
- Colours and widths of the highlighter's own, separate from the pen's, as
  first proposed, and sharing a button with the pen: the user chose its own
  button and the pen's colour.

## Consequences

- The canvas still paints from page buffers, with the tools' gestures over
  them; the overlay is only kept and shared now, not made for each gesture.
- While the highlighter or a shape tool is chosen, the canvas holds an
  overlay as large as the page's buffer. With glibc a large block takes
  memory only where it is drawn on.
- On the macOS CI runner, making an overlay costs about as much as filling
  one, so `emptyOverlayIsQuickToMake` is skipped there.
- A white pen gives a white highlight, barely visible on a white page.
- One more toolbar button.
- `tst_input` checks the highlighter's colour, width and page, that it is
  even where it crosses itself while it is drawn and after, a zoom while
  drawing, the dot, the shortcut, the toolbar and quick menu buttons, that the
  overlay is ready while a tool that uses it is chosen and quick to make, that
  it clears only what was drawn on, and that a shape repaints only what
  changes and leaves nothing where it was.
