# 53. The canvas is as large as the view

- Status: Accepted
- Date: 2026-12-25

## Context

The canvas was one widget as large as the whole document, which a
`QScrollArea` moved behind the window. Qt allows a widget 16,777,215 pixels:
a document of 5,421 pages stopped zooming in at about 360 %, one of 17,151
pages at 116 %. A canvas without an end, which the user wants later, cannot be
built that way at all.

## Decision

**The canvas (`Widget`) fills the view and never moves.** It is a child of the
viewport of a `QAbstractScrollArea`. The scroll bars are the one record of
which part of the document shows; the canvas sets their ranges.

**There are two kinds of position, and names for going between them.** *Canvas*
positions count from the document's top left: the tools, `PageLayout` and the
ruler use them, as before. *View* positions are the widget's own. `toView`,
`fromView`, `toGlobal` and `fromGlobal` are the only way from one to the other.
They are used where input comes in, where painting starts and where a repaint
is asked for. The arithmetic is in `CanvasPlace` (`src/core/view/canvasplace`),
which needs no widget.

**The document may be 2^30 pixels high**, 64 times what it could be. Scroll bars
and Qt's rectangles hold twice that; the half left over keeps sums of positions
from overflowing. Zoom still stops there, and says so.

**Only what changed is painted.** The canvas now paints the desk around the
pages too. As the view scrolls or zooms, it asks for the pages with their
shadows, where they were and where they are, and not for the plain desk, which
looks the same: beside narrow pages that is most of the view.

A press beside the pages does nothing and the pointer there is the arrow, as
when no widget was there. The canvas decides that now: a gesture belongs where
it began, until the pen lifts.

Set aside: a `QScrollArea` with a smaller widget that jumps along with the view.
It is less code, but keeps two positions in step, and a jump can fall inside a
stroke.

## Consequences

- Pages are still drawn into one picture each, and the pen's path is the same.
  Drawing them in tiles is a decision of its own.
- The text editor is a real widget. The text tool keeps its place on the canvas,
  and the canvas moves it as the view scrolls.
- 95 pictures of the view (scrolled, zoomed, at the edges, with the ruler, a
  selection and text) at the scales 1, 1.25, 1.5, 1.75 and 2 are the same, pixel
  for pixel, as the canvas before this one gave.
- A test that takes a picture of the canvas gets what is in view, no more
  (`tests/canvasview.h`).

## Measured

The canvas before and this one, in turn on the same fast cores, 5 rounds each,
at scale 1; medians, in microseconds until painted:

| | 2 pages | 5,421 pages | 17,151 pages |
|---|---|---|---|
| Pen move | 5.9 → 5.3 | 138 → 136 | 545 → 534 |
| Highlighter move | 14.8 → 13.9 | 193 → 192 | 767 → 768 |
| Scroll step | 683 → 671 | 841 → 847 | 1,237 → 1,211 |
| Zoom step | 1,007 → 1,016 | 1,352 → 1,291 | 2,192 → 2,044 |
| Pinch move | 1,004 → 995 | 1,762 → 1,513 | 2,525 → 2,452 |
| Most memory, MB | 115 → 114 | 1,363 → 1,362 | 1,127 → 1,130 |

The scales 1.25 and 2 show no slowdown either: every median within 4 % of the
canvas before or faster, which is the noise of these runs.

A very long document opens fitted to the window's width now, where the old limit
kept it smaller. The pictures of its pages are larger for it: 17,151 pages in
a wide window at scale 2 open at 322 %, not 122 %, and take 50 MB more of 900
while they open.
