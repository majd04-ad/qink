# 48. Pictures on the screen are bounded

- Status: Accepted
- Date: 2026-12-23
- Amends: ADR 0042

## Context

ADR 0042 bounds what the pictures of pages *beyond* the view take. A page
in view, and a selection on it, had no bound: their pictures grew with
the zoom and the display scale squared.

| What | Pixels | Memory |
|---|---|---|
| An A4 page at zoom 10, 200 % display | 11,900 × 16,840 | 801 MB |
| The same on a 250 % display | 14,875 × 21,050 | 1,252 MB |
| Select All on it at zoom 10, any display | 10,696 × 15,015 | 642 MB, 1.4 s of the GUI thread |
| The thumbnail of a page of 20 × 14,400 points | 154 × 110,880 | 65 MB |
| A see-through filled shape of 8,000 points a side, for each small repaint | 8,000 × 8,000 | 256 MB |

The selection's picture was also made at twice the zoom whatever the
display: blurred on a display above 200 %, four times too large on one
of 100 %. Dragging a selection copied and moved every element in it at
every pen move, and a lasso tested every point of the page against each
of its own.

## Decision

**A page's picture has 64 million pixels at most (256 MB).** A page of
more is drawn at the zoom that gives as many (`PageRenderer::
pictureSettings`) and shown stretched, as pages are while a zoom goes on.
Everything that goes with the picture (its PDF page, the regions drawn
again, the overlay of the highlighter and shapes, what tools paint onto
it) uses that zoom. An A4 page is sharp up to zoom 10, the most, on a 100 % display,
zoom 5.8 on one of 200 %, 4.6 on one of 250 %; beyond, it is as sharp as
at that zoom. Sharper needs pictures of parts of a page (tiles), which
come with infinite pages.

**A selection's picture has the page's own pixels,** at the zoom times
the display scale, laid on the page's pixel grid: what is selected looks
as it did a moment before. It has 24 million pixels at most (96 MB; a
page as wide as a 4K screen has 22 million), as it is still drawn on the
GUI thread. Where it cannot be made, the elements are painted instead.
Undo steps and selections let go keep no picture.

**A selection's gesture is shown, then done.** While the pen moves or
stretches a selection, only its box and its picture change
(`Selection::transformShown`); the elements are transformed once, when
the pen is lifted, by one undo command.

**A lasso sorts its edges by height** (`QInk::Lasso`) and looks only at
those a point can meet. Its answers are Qt's (`tst_model`).

**A thumbnail is at most three times as high as the list is wide;** a
narrower page is centred in that place, which can be tapped and dragged
across its whole width.

**A see-through filled shape is layered only where it is drawn:** the
part on the picture painted, and at most 64 million pixels where that is
not known (a PDF).

## Measured

Optimized build, the review's programs, 40 points a stroke, a lasso of
800 points. Before from the review, on a slower machine sharing its
cores:

| What | Before | After |
|---|---|---|
| Lasso round 4,000 strokes: search | 391 ms | 5 ms |
| the same: pen up until shown | 941 ms | 102 ms |
| Dragging them: one pen move | 1.5 ms | 0.001 ms |
| Select All at zoom 10 | 1,400 ms, 642 MB | 70 ms, 100 MB |

## Consequences

- A picture given to other applications by Copy is drawn for it, at
  twice the canvas's zoom as before, no longer the one on the screen.
- At the highest zooms on dense displays ink is softer than the display
  could show.
- A few pages may be in view at once, each with its picture: the bound is
  for each, not for all together.
