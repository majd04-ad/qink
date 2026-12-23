# 42. Drawing without waiting

- Status: Accepted; amended by ADR 0048
- Date: 2026-12-17
- Amended by: ADR 0048 (pictures of pages in view and of selections are
  bounded)

## Context

Writing in QInk was smooth: a pen event costs 0.01–0.02 ms whatever the
page holds. Everything else that drew ink drew it whole, on the GUI
thread, and nothing else happened meanwhile, the pen included. Measured
on an efficiency core of the development machine (about as fast as a
2018 mid-range laptop core), with pages of 700 strokes (a full page of
notes) and 3,000 (dense):

| What waited | 1080p | Mac @2 | Mac zoomed ×2 |
|---|---|---|---|
| A typical page coming into view | 108 ms | 199 ms | 256 ms |
| A dense page coming into view | 483 ms | 876 ms | 1,057 ms |
| Pen lift after a long stroke, typical page | 93 ms | 170 ms | 211 ms |
| Pen lift after a long stroke, dense page | 382 ms | 693 ms | 832 ms |

Also on the GUI thread, whole: every visible page when a zoom settled, a
page scrolled back to (pictures out of view were dropped), an erase, an
undo, and the side panel's thumbnail, redrawn 0.3 s after each pause in
writing, so that the next pen-down often waited for it.

Pages were slow to draw because a stroke was one `drawLine` per segment,
each a trip through Qt's software stroker: 195 µs for a 50-point stroke.

## Decision

Four parts, each on its own branch, reviewed and tested on Linux, macOS
and Windows.

**1. A stroke is one filled outline.** A solid round-ended stroke (pen
with or without pressure, highlighter, see-through, filled) is drawn as
the outline of its segments, joints and ends, filled once
(`strokeoutline`). Strokes look as before within a set tolerance
(averaged over any block of 2 points a side, a channel at most 12/255
apart; at one pixel a point, over 4 pixels, 19/255 for thin handwriting
and 8/255 for the rest), checked against pictures of the old drawing
(`tst_drawing`), which also checks that strokes drawn wrong fall
outside it. In a PDF, strokes keep their segments: as outlines,
Export PDF was 51 % slower and 58 % larger, and round ends flattened to
the PDF painter's tolerance looked faceted when zoomed in a viewer.

**2. Pages are drawn on worker threads.** `PageDrawQueue` draws pages
on a pool of its own, `max(1, ideal thread count − 1)` threads at low
priority, from copies of the pages that never change (ADR 0040). The
copies are made and let go on the GUI thread; a worker only reads one.
A page coming into view shows its paper and lines at once, then its
ink. A page that has a picture keeps it, stretched if of another zoom,
until the new one comes. Pictures are kept for one screen height above
and below the view, within 256 MB beyond the visible pages. Draws no
longer wanted are stopped between elements.

**3. Edits are drawn on worker threads.** Pen lift, erasing, undo and
redo ask for the changed region, and its result is laid in when it
comes. A page knows what was appended to it since a revision
(`Page::appendedSince`): strokes written while a region was drawn are
painted over its result. A result out of date in any other way is laid
in only if no newer one covers its area, and asked for again. Ink a tool
painted onto a page, and a selection let go, are painted there at once,
and count as newer than any result asked for before them.

**Writing right after a zoom never waits** (choice A of the design).
Tools paint on the page's picture as it is, stretched if of another
zoom, at that picture's zoom. Results for the pages a tool paints on
wait until the pen is up, as they would wipe what it painted; other
pages are laid in as they come. A whole page being drawn is let finish
while an eraser changes the page at every move, and caught up with when
it comes.

**4. Thumbnails are drawn on worker threads,** by a queue of the side
panel's own, all those in sight at once. A thumbnail is drawn at its own
size rather than scaled from the canvas's picture: both run off the GUI
thread, the canvas's picture exists only near its view, and it lacks
the selection shown.

PDF pages were already drawn on a thread of their own (ADR 0034); their
pictures now reach the page's workers, which draw them under the ink.

## Measured

Before: master before Part 1 (`PdfBench/results/drawing-2026-12-16-*`).
After: Part 4. One slow core: `taskset -c 12`; slow cores: `taskset -c
8-15` (8 efficiency cores). "GUI thread" is what the GUI thread spends;
"sharp" is when the page's own picture is shown.

Pages of the canvas, slow cores (one slow core in brackets). Pages of
800 strokes for coming into view and zooming, 3,000 and 20,000 for
edits:

| What | Before: GUI thread | After: GUI thread | After: sharp | Goal | Met |
|---|---|---|---|---|---|
| Page coming into view, 1080p | 108 ms | 0.6 ms (1.5) | 18 ms (36) | ≤ 8 ms; sharp ≤ 50 ms | yes |
| Page coming into view, 4K @1.5 | 195 ms | 2.7 ms (3.1) | 32 ms (60) | ≤ 8 ms | yes |
| Page coming into view, Mac @2 at 260 % | 256 ms | 8.9 ms (9.6) | 72 ms (144) | ≤ 8 ms | no, see below |
| Zoom settling, 3 pages in view, 1080p | each page whole | 0.02 ms (1.2) | 21 ms (114) | sharp ≤ 100 ms | yes |
| Pen lift, dense page | 382 ms | 1.2 ms (1.9) | — | ≤ 8 ms | yes |
| Pen lift, 20,000 strokes | — | 4.6 ms (5.7) | — | ≤ 8 ms | yes |
| Erase, dense page: shown after | region drawn here | 5.3 ms (14.6) | — | two frames (16.7 ms) | yes |
| Undo, dense page: shown after | region drawn here | 12.1 ms (19.2) | — | two frames | yes (on one slow core, dense: no) |
| Pages drawn on the GUI thread | all | 0 | — | 0 | yes |
| One pen event | 0.009–0.022 ms | 0.009–0.022 ms | — | unchanged | yes |

Added 2026-12-24, one slow core: a pen move with the repaint under it, in
a document of 5,421 pages, took 63 ms, as every page was looked at for
each repaint; it takes 0.8 ms, the pages out of view being passed over
first. The newest segment of a stroke costs the same however long the
stroke has become.

Strokes, one slow core (Part 1): a 50-point pressure stroke 195 → 43 µs
(4.5×); a highlighter stroke 4.9 → 1.1 ms; a typical page at 1080p fit
width 108 → 26.5 ms (4.1×), a dense one 483 → 110 ms. Goal: at least
4×. Met.

Thumbnails, one slow core, a page 200 px wide: 8.5 / 32 / 221 ms for
800 / 3,000 / 20,000 strokes, all on the side panel's worker threads;
the pen stops them and they start again once it is up.

The stress file A (5,421 PDF pages, 1.17 million strokes), the
benchmark of ADR 0041, the lower of two runs. Before: master 621d3ec
(ADR 0041), and master's run during Part 1 where it differs. The
machine ran about 15 % slower on the night of the after runs: Save and
Open, which this work does not touch, took 35.6 s and 7.4 s against
30.9 s and 6.2 s.

| Operation | Before | After | Goal | Met |
|---|---|---|---|---|
| Draw densest page ×1 / ×2 / ×4 | 680 / 1007–1127 / 1846–2342 ms | 647 / 1077 / 2095 ms | not slower | yes, within the runs of master |
| Draw dense-zone page ×1 / ×2 / ×4 | 138 / 205 / 324 ms | 85 / 150 / 302 ms | not slower | yes |
| Draw stroke catalogue ×1 / ×2 / ×4 | 35 / 82 / 133 ms | 28 / 50 / 101 ms | not slower | yes |
| Export PDF | 35.7–45.6 s / 1,280,377,114 B | 41.4 s / 1,280,364,771 B | within 10 % | yes, within the runs of master |

Look: strokes are drawn within the set tolerance of the old pictures
(`tst_drawing`), and pictures of today's and the new drawing at 400 %
were compared side by side before merging.

## What is left

- The selection's picture (`Selection::updateBuffer`) is still drawn on
  the GUI thread when a selection is made or the zoom changes, as the
  design chose (moving it would show a selection without its ink for a
  moment). Part 1 made it faster; a whole typical page selected costs
  55 ms at zoom 1.6 on a slow core, a dense one 190 ms.
- On a 200 % display at a high zoom a page coming into view still costs
  about 9–10 ms of the GUI thread on a slow core, nearly all of it
  filling the new page's paper (up to 54 MB a page; the paper alone, for
  a page never drawn before, 11–21 ms). Machines with such displays have
  faster cores than the one emulated.
- A single large picture, or a page background, cannot be stopped in
  the middle of its drawing: a draw no longer wanted finishes that
  element first.
- Each edit copies the page it changes while a copy is being drawn
  (ADR 0040): 0.07 / 0.39 / 4.3 ms for 800 / 3,000 / 20,000 strokes.
- Low priority for the workers changes nothing on Linux, where Qt does
  not lower a thread's priority without special rights.
- Tiles, rather than whole-page pictures, come with infinite pages.
