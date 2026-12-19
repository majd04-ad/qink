# Area 05: Canvas and drawing

Status: DRAFT (unverified)
Reviewer: a05
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

Nine findings: F-053 to F-060 and F-062 (5 medium, 4 low; none critical or high). Eight are proven
by a test in `review/evidence/`, F-062 is from reading. All tests ran on the offscreen platform,
Qt 6.8.3; times are from a GCC RelWithDebInfo build made for this review outside the repository.

## Summary for the owner's questions

*"Is the right area repainted?"* The window was read back from the platform's backing store after
the small repaints each operation asks for, and compared with the window after a full repaint, at
display scales 1, 1.25, 1.5 and 2.5.

- **Right** (0 pixels differ at every scale tried): after pen-up, undo and redo of a stroke, the
  stroke eraser, Select All, a selection dragged, dropped, undone and let go, a zoom step once
  settled, a page added before and a page removed.
- **Wrong while the pen is down**: the pen's repaint rect is too small for a thick pen at a high
  zoom and for a stroke part that ended at the page edge (F-055, every scale), and at fractional
  scales the small copies under the pen land a device pixel off (F-053: 5,439 to 74,773 pixels of
  an 800 x 600 window after one stroke at 1.25 to 2.5; none at 1 and 2). Both heal at pen-up.
  The same comparison for the highlighter, line, rectangle and ellipse shows edge pixels of the
  shape itself differing at 1.5 (44 to 1,834 pixels) and none at 1: see "Notes for other areas".

*"Are pixmaps scaled by devicePixelRatioF()?"* The page pictures are (`Page::pixelWidth(zoom, dpr)`,
measured 2,975 x 4,210 for A4 at zoom 2, scale 2.5), and so is the tool overlay
(`tooloverlay.cpp:39`). The selection's picture is not: it is always 2 x zoom (F-058).
Thumbnails belong to area 08.

*"Zoom limits and very large pages."* `zoomTo` clamps 0, -1, 1e-9, 1e9 and infinity to 0.1 and 10
(tested). NaN passes `std::clamp` and leaves the canvas 0 x 0; the UI can only produce it from a
NaN page size out of a file, which is F-018's. A `.qink` without pages is refused by the reader
(tested), so the canvas never gets an empty document from a file. What has no limit: the canvas
height (F-057), the picture of a visible page (F-059) and the selection's picture (F-058).

*"The pen path must stay fast."* Traced and measured, see "The pen path" below. ADR 0042's figure
for one pen event holds for a short stroke in a short document, whatever the page holds. It does
not hold for a long stroke (F-056) or a long document (F-054: the repaint that follows each event
is the real cost there, 20 ms at 3,000 pages). One more piece of work per event is flagged from
reading (F-062).

*The UBSan reports at `widget.cpp:1495`, `1499`, `1552`*: only the tests' fixture reaches them; the
real window does not. Recorded as F-060 (low), with a test that shows both ways of owning the
scroll area.

*The three `tst_drawing` tests that fail under ThreadSanitizer*: wall-clock limits of the tests,
not timing in the canvas code (see "Notes for other areas").

## The pen path

One `TabletMove` with the pen down, in order:

1. `Widget::handlePointer` (`widget.cpp:1071-1137`): pressure mapped to a width factor (1096);
   `qApp->queryKeyboardModifiers()` (1099, F-062); a distance test against the press-and-hold
   position that can only stop `m_holdTimer` (1124); the ruler's edge. No timer is started by a move.
2. `PenTool::move` (`pentool.cpp:99-159`): a `PageLayout` by value; `layout.toPage` twice, each
   `pageLeft` -> `widestPage()` (all pages) and `pageTop` (pages before this one); `clipLine`;
   one point and one pressure appended (amortised growth of two lists).
3. `PageRenderer::paintStroke` (`pagerenderer.cpp:717-733`): `QPainter::begin` on the page's
   pixmap (a deep copy the first time if the pixmap is shared, as after Clone Window);
   `Stroke::paint(painter, zoom, true)`, which walks every segment of the stroke to draw the last
   one (F-056); `noteDrawn` (a list bounded at 64).
4. `updateCanvas(rect)` -> `QWidget::update(QRect)`: one small rect (41 to 45 px on average in
   the benchmark, 88 at most; too small in the cases of F-055). No full repaint until pen-up
   (`PenTool::release` -> `updateCanvas()`).
5. The paint event, once per turn of the event loop: `Widget::paintEvent`, `State::DRAWING`
   branch: every page visited, `pageLeft(i)` for each (F-054), then a cut-out copy of the page's
   pixmap (F-053).

Measured (GUI thread CPU time, GCC RelWithDebInfo, blank A4 pages unless said, zoom 1, 800 x 600
window, strokes of 2,000 moves; `review/evidence/F-054/measured-optimized.txt`):

| document | pen event, first 200 moves | last 200 moves | mean | event + its repaint |
|---|---|---|---|---|
| 1 page | 0.006 ms | 0.030-0.035 ms | 0.018-0.022 ms | 0.026 ms |
| 1 page with 3,000 strokes | 0.006 ms | 0.030-0.034 ms | 0.018-0.021 ms | 0.027 ms |
| 300 pages | 0.008 ms | 0.036 ms | 0.023 ms | 0.19 ms |
| 3,000 pages | 0.027 ms | 0.046 ms | 0.035 ms | 19.5 ms |
| 5,421 pages | 0.042 ms | 0.048 ms | 0.044 ms | 62.7 ms |
| 1 page, one stroke of 8,000 moves | 0.012 ms | 0.112 ms | 0.062 ms | |

ADR 0042 says 0.009-0.022 ms for one pen event: reproduced for the first two rows (the mean of a
2,000-move stroke is its upper figure), and what is on the page indeed does not matter.

## Files read
- `src/app/canvas/widget.h` (608 lines), fully
- `src/app/canvas/widget.cpp` (2585 lines), fully
- `src/app/canvas/pagerenderer.h` (228), `pagerenderer.cpp` (787), fully
- `src/app/canvas/frameclock.h` (50), `frameclock.cpp` (95), fully
- `src/app/canvas/realsize.h` (40), `realsize.cpp` (83), fully
- `src/app/canvas/ruler.h` (60), `ruler.cpp` (147), fully
- `src/app/canvas/rulerlayer.h` (31), `rulerlayer.cpp` (38), fully
- `src/app/canvas/pagedrawqueue.h` (121), `pdfrenderqueue.h` (125), fully (interfaces)
- `src/app/canvas/tools/canvastool.h` (186), `tooloverlay.h` (61), `tooloverlay.cpp` (110), fully
- `src/app/canvas/tools/pentool.h` (56), `pentool.cpp` (244), fully (the pen path)
- `src/app/input/pointerinput.h` (94), `pointerinput.cpp` (140), `penproximity.h/.cpp`, fully (the pen path)
- `src/core/view/pagelayout.h` (53), `pagelayout.cpp` (81), fully
- `src/core/model/page.h` (143), `page.cpp` (432), `pagelist.h` (195), `pagelist.cpp` (112), fully
- `src/core/model/stroke.h` (57), `stroke.cpp` (495), `strokeoutline.h` (40), `strokeoutline.cpp` (334), fully
- `src/core/model/selection.h` (95), `selection.cpp` (329), fully
- `src/core/model/text.h` (41), `text.cpp` (160), `image.h` (71), `image.cpp` (197), `element.h`, fully
- `src/core/model/pagebackground.h` (96), `pagebackground.cpp` (565), fully
- `src/main.cpp`, `src/app/input/tabletapplication.h/.cpp`, fully; `src/app/ui/mainwindow.cpp` in parts (constructor 145-285, `closeEvent` 1955-1984, `newWindow`/`cloneWindow` 2122-2150): how the canvas is owned and closed
- `src/core/editing/commands.cpp` (`CreateSelectionCommand`), `src/app/penpresets.cpp` (pen widths): the parts the findings quote
- `tests/tst_commands.cpp` and `tests/tst_drawing.cpp`: the `Canvas` fixtures and the three tests named by the main session (826-846, 1380-1400, 1619-1634); `tests/tst_input.cpp`: the synthetic stylus; `tests/CMakeLists.txt`
- `CLAUDE.md`; ADRs 0006, 0013, 0014, 0019, 0020, 0026, 0027, 0028, 0036, 0037, 0040, 0042, fully
- `/opt/qink-review/scratch/ctest-asan.log` (the UBSan reports) and `ctest-tsan-qt.log` (the three failing tests)

## Findings

### F-053 · medium · Canvas and drawing · On a display scaled 125 %, 150 %, 175 % or 250 %, what is already written jumps by a pixel round the moving pen

- **Where**: `src/app/canvas/widget.cpp:870-889` (`Widget::paintEvent`, the `State::DRAWING` branch)
- **Status**: proven (test)
- **What is wrong**: while the pen is down, each small repaint copies a part of the page's picture with a source rect and a target rect of its own (`drawPixmap(rectTarget, buffer, rectSource)`). At a fractional device pixel ratio these rects fall between device pixels, and Qt's raster engine rounds each small copy for itself, so the copy does not land where the whole-page copy of the idle state (and of a full repaint) puts the same pixels.
- **How it fails**: `QT_SCALE_FACTOR=1.5` (or a Wayland output at 150 %), a page with writing on it, zoom such that the page is scrolled (here 1.7). Write a stroke over the existing writing. Inside each small rect repainted under the pen the existing strokes sit one device pixel off from the rest of the page: thin lines get steps and doubled or missing rows near the pen, and the new stroke is drawn on that shifted copy. At pen-up the whole view is repainted and everything jumps back. After a 120-move stroke 61,378 device pixels of an 800 x 600 window differ from a full repaint at 1.5 (5,439 at 1.25; 66,216 at 1.75; 74,773 at 2.5; 0 at 1 and 2), with whole-pixel differences (channel difference up to 255).
- **Evidence**: `review/evidence/F-053/` (`tst_canvasrepaint.cpp`, function `penRepaintsShowWhatAFullRepaintShows`; README with the table). Run once per scale: `QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1.5 build/bin/tst_canvasrepaint penRepaintsShowWhatAFullRepaintShows`.
- **Why it happens**: the idle branch paints every page with one call whose rects are the whole page (`painter.translate(layout.pageLeft(i), pageTop); painter.drawPixmap(rectTarget, buffer, rectSource)`, lines 922-935) and lets the paint event's clip cut it. The drawing branch instead computes `rectTarget = pageRect.intersected(event->rect())` and `rectSource((rectTarget.left() - pageRect.left()) * scaleX, ...)` (lines 871-880). With the canvas scrolled by a whole number of logical pixels, `scroll * dpr` and the rect's edges times `dpr` are not whole device pixels (87 x 1.5 = 130.5), so target and source edges are fractional and the nearest-pixel sampling of the scaled blit starts at another pixel than the whole-page blit does. At scale 1 and 2 everything is whole and the two agree. The canvas tests that run at 1.25 (`tst_commands_scaled`, `tst_input_scaled`) look at pictures from full repaints, so they cannot see this.
- **Suggested fix**: in the drawing branch paint a page exactly as the idle branch does (same translate, same whole-page target and source rects) and rely on the clip of the paint event, which the raster engine honours span by span, so the cost stays that of the small rect. If a cut-out source rect is kept, it must be whole buffer pixels and its target the matching whole device pixels (work in device pixels: `QRectF(event->rect()) * dpr`, aligned outwards, with the painter's scale taken off). Other option: keep the canvas on whole device pixels (round scroll positions to multiples of `1/dpr`), which is harder to guarantee.
- **Test to add**: the evidence test as it is, in `tst_drawing` (or a new `tst_canvasrepaint`), registered a second time with `QT_SCALE_FACTOR=1.25` and `1.5` as `tst_commands_scaled` is: screen read back with `QScreen::grabWindow` after small repaints equals the screen after `update()`.
- **Related**: CLAUDE.md section 5 (fractional HiDPI, crisp rendering); ADR 0042 (pen path); F-055 (the rect itself too small); F-054 (same branch). Seen with the same comparison and not analysed: at 1.5 the highlighter's and the shape tools' own overlay differs along the shape's edges while the pen is down (44 to 1,834 pixels; area 06, see "Notes for other areas").
- **Format impact**: no

### F-055 · low · Canvas and drawing · The edge of a thick stroke is cut off on the screen until the pen is lifted, and a stroke that left the page looks different until then

- **Where**: `src/app/canvas/tools/pentool.cpp:147-150` (the rect), `src/app/canvas/tools/pentool.cpp:91-97` and `:152-154` (part ended at the page edge)
- **Status**: proven (test)
- **What is wrong**: the rect repainted after a pen move is the box of the two pen positions grown by `int(penWidth * zoom / 2) + 2`. That leaves out (a) pressure: a segment is drawn up to 1.25 times the pen width (`m_maxWidthMultiplier`), so its half width is `0.625 * penWidth * zoom`; (b) one pixel on each side whenever the pen moves left or up, because `QRect(from, to).normalized()` swaps corners as `x1 = x2 + 1; x2 = x1 - 1`; (c) the whole stroke part that `finishStrokePart()` paints again (`paintStroke(m_pageNum, m_stroke, false)`) when the pen leaves the page with the tip still down: only the last segment's rect is repainted.
- **How it fails**: (a) Very Thick pen (5.67 pt) at zoom 10 with full pressure: the stroke is 71 px wide, the repainted rect reaches 30 px from the pen's path, the ink 35.4 px: on the outside of every curve the outer 5 px are missing on the screen (flat cuts) until pen-up. It starts where `0.125 * penWidth * zoom > 2`, that is Very Thick from zoom 2.8 and Thick (2.26 pt) from zoom 7. 2,874 screen pixels were stale after a 120-move stroke at scale 1. (c) At zoom 1, draw out over the right page edge and back without lifting: the part before the edge is repainted in the page's picture in its final look but the screen keeps the thinner segment-by-segment look, except in rects repainted later; 2,249 pixels differ. Everything is right after pen-up (`PenTool::release` repaints all).
- **Evidence**: `review/evidence/F-055/README.md`; the test is `review/evidence/F-053/tst_canvasrepaint.cpp`, functions `veryThickPenAtHighZoomIsRepaintedWhole` and `strokePartEndedAtThePageEdgeIsRepainted` (both fail at every scale).
- **Why it happens**: `QRect updateRect(drawnFrom.toPoint(), drawnTo.toPoint()); const int rad = static_cast<int>(m_stroke.penWidth * m_host.zoom() / 2.0) + 2; updateRect = updateRect.normalized().adjusted(-rad, -rad, +rad, +rad);`. `PageRenderer::paintStroke` already computes a better box for its own bookkeeping (`pad = stroke.penWidth * zoom + 2.0`, `pagerenderer.cpp:731`), the pen tool does not use it.
- **Suggested fix**: build the rect from `QRectF(drawnFrom, drawnTo).normalized()` grown by half the widest width of the segment (`penWidth * zoom * max(pressure) / 2`) plus 2 for antialiasing, then `toAlignedRect()`. After `finishStrokePart()` repaint the part's bounds (or do not paint the part a second time there: the document command draws it again at pen-up anyway). Better still, let `paintStroke` return the rect it touched and repaint exactly that.
- **Test to add**: the two evidence functions, in `tst_drawing`: after pen moves with the events processed, the screen read back equals the screen after a full `update()`.
- **Related**: F-053; ADR 0042.
- **Format impact**: no

### F-054 · medium · Canvas and drawing · In a document of a few thousand pages the ink lags behind the pen: every repaint while the pen is down costs 20 ms at 3,000 pages and 63 ms at 5,421

- **Where**: `src/app/canvas/widget.cpp:867-897` (`Widget::paintEvent`, the `State::DRAWING` branch), `src/core/view/pagelayout.cpp:26-41` (`pageLeft`, `widestPage`)
- **Status**: proven (test)
- **What is wrong**: while the pen is down, each paint event walks all pages and calls `layout.pageLeft(i)` for every one before it looks whether the page is in the repainted rect. `pageLeft` calls `widestPage()`, which walks all pages again. One repaint of 41 pixels therefore costs pages x pages steps.
- **How it fails**: open a long document (ADR 0039-0041 name a stress file of 5,421 pages) and write. Measured on an optimized build, blank A4 pages, zoom 1: the repaint after one pen move takes 0.008 ms with 1 page, 0.19 ms with 300, 19.5 ms with 3,000 and 62.7 ms with 5,421. At 60 Hz a frame is 16.7 ms: from about 2,800 pages the GUI thread cannot repaint once per frame while writing, and at 5,421 pages the ink appears at about 16 frames a second and pen events queue behind the paints. The idle branch (lines 907-919) culls pages first and does not have this cost.
- **Evidence**: `review/evidence/F-054/` (`tst_penpathcost.cpp`, function `repaintWhileDrawingDoesNotGrowWithThePageCount`, and the table of `bench` in `measured-optimized.txt`). `QT_QPA_PLATFORM=offscreen build-rel/bin/tst_penpathcost repaintWhileDrawingDoesNotGrowWithThePageCount`.
- **Why it happens**: `for (size_t i = 0; i < buffers.size(); ++i) { ... const QRectF pageRect(layout.pageLeft(i), pageTop, page.pixelWidth(m_zoom, dpr) / dpr, ...); const QRectF rectTarget = pageRect.intersected(event->rect());` and `PageLayout::pageLeft`: `return (widestPage() - m_document.pages[pageNum].pixelWidth(m_zoom)) / 2;` with `widestPage()` a loop over `m_document.pages`. The comment above the loop ("Every page is copied, not just the one being drawn on") explains why all pages are visited, not why each visit is O(pages).
- **Suggested fix**: test the page's vertical extent against `event->rect()` before anything else, as the idle branch does, and take `widestPage()` once before the loop (or give `PageLayout` cached page tops and the widest width, computed once per layout: see the design note on `PageLayout`). The same change removes the O(pages) part of the pen event itself (`layout.toPage` twice per move in `PenTool::move`, 0.006 ms -> 0.042 ms at 5,421 pages).
- **Test to add**: in `tst_drawing`: with 3,000 blank pages, count the calls or bound the time of a paint event in `State::DRAWING` relative to the same with one page (the evidence function does the latter); ADR 0042's table should gain a row "repaint under the pen, 5,421 pages".
- **Related**: ADR 0042 (its "one pen event" row measures the event without the repaint that follows); ADRs 0039-0041 (the 5,421-page stress file); F-053 (same branch); F-056.
- **Format impact**: no

### F-056 · low · Canvas and drawing · A pen event costs more the longer the stroke already is, where ADR 0042 says "0.01-0.02 ms whatever"

- **Where**: `src/core/model/stroke.cpp:123-140` (`Stroke::paint` with `last == true`), called from `src/app/canvas/pagerenderer.cpp:726` for every pen move
- **Status**: proven (test)
- **What is wrong**: to draw the newest segment, `Stroke::paint` loops over all segments of the stroke, and for each one sets the pen's width, sets the pen on the painter (the painter shares the `QPen`, so `setWidthF` detaches and allocates) and, even for a solid line, computes a `QLineF` length for the dash offset. Only the last iteration draws. The cost of a pen event is linear in the points the stroke has, a whole stroke quadratic.
- **How it fails**: measured on an optimized build: the first 800 moves of a stroke cost 0.012 ms each, moves 7,200 to 8,000 cost 0.108 ms each; in a 2,000-move stroke 0.006 ms at the start and 0.034 ms at the end. A long unbroken stroke (shading, a long underline with a 266 Hz pen: 8,000 points in 30 s) pays ten times ADR 0042's figure per event by its end. Still far below a frame, so nobody sees it today; it is the kind of per-event work the owner asked to have flagged, and it grows without bound with the stroke.
- **Evidence**: `review/evidence/F-056/README.md`; the test is `review/evidence/F-054/tst_penpathcost.cpp`, function `penEventCostDoesNotGrowWithTheStroke`.
- **Why it happens**: `for (int j = 1; j < points.length(); ++j) { ... pen.setWidthF(tmpPenWidth); painter.setPen(pen); if (last == false) { drawLine } else if (last == true && j == points.length() - 1) { drawLine } if (tmpPenWidth != 0) dashOffset += 1.0 / tmpPenWidth * QLineF(...).length(); }`.
- **Suggested fix**: for `last`, start the loop at the last segment when the pattern is solid; for a dashed pattern keep the running dash offset in the caller (the pen tool) or in the stroke being drawn, so that it is not summed again from the start at each event.
- **Test to add**: the evidence function in `tst_drawing` (cost of the last tenth of an 8,000-move stroke below three times the first tenth), or a count of `QPainter::setPen` calls through a recording paint device.
- **Related**: ADR 0042 ("a pen event costs 0.01-0.02 ms whatever ...", table row "One pen event 0.009-0.022 ms"); F-054.
- **Format impact**: no

### F-057 · medium · Canvas and drawing · In a long document the last pages cannot be reached once the zoomed canvas is taller than 16,777,215 pixels

- **Where**: `src/app/canvas/widget.cpp:130-152`, `:1856`, `:1921` (`resize(getWidgetGeometry().size())`), `src/core/view/pagelayout.cpp:69-79` (`PageLayout::canvasSize`)
- **Status**: proven (test)
- **What is wrong**: the canvas is one `QWidget` as tall as all pages together. Qt cuts a widget's size at `QWIDGETSIZE_MAX` (16,777,215) without a word, so everything below that height does not exist on the screen. Nothing in QInk checks or tells.
- **How it fails**: 6,000 blank A4 pages at zoom 3.4 need 17,237,990 px; the widget is 16,777,215 px high. Scrolling, Last Page, the Pages panel and `scrollDocumentToPageNum` all end at page 5,840; pages 5,841 to 6,000 cannot be seen or written on until the user zooms out. For A4 pages the limit is passed when `pages x (842 x zoom + 10) > 16,777,225`: 5,421 pages (the stress file of ADRs 0039-0041) from zoom 3.67, 3,000 pages above zoom 6.6, 1,991 pages at zoom 10; the limit is in logical pixels, so the display scale does not matter. The page layout itself (`pageTop`, `pageAt`) still counts the cut pages, so page numbers and positions past the end disagree with what is shown.
- **Evidence**: `review/evidence/F-057/` (`tst_canvaslimits.cpp`, function `lastPageCanBeReached`). `QT_QPA_PLATFORM=offscreen build/bin/tst_canvaslimits lastPageCanBeReached`.
- **Why it happens**: `resize(getWidgetGeometry().size())` with `getWidgetGeometry()` = `QRect(QPoint(0, 0), pageLayout().canvasSize())`; `QWidget::resize` bounds the size by the maximum size, `QWIDGETSIZE_MAX` by default. `canvasSize()` sums the heights in an `int`, which is the next limit (2^31).
- **Suggested fix**: for 1.0, bound the zoom by the document: in `Widget::setZoom` clamp to the largest zoom at which `canvasSize().height() <= QWIDGETSIZE_MAX`, and say so in the status bar when the bound is reached (also after pages are added). The real cure is a canvas that is not as tall as the document: a widget of the viewport's size (or a `QAbstractScrollArea` subclass) that maps a 64-bit scroll position to pages itself; with cached page tops this also answers F-054.
- **Test to add**: the evidence function in `tst_commands` (canvas on a real `Widget`): after `pageLast()` in a 6,000-page document at zoom 3.4, `currentPage()` is the last page (or, with the zoom bound, the zoom is below 3.4 and the last page is reached).
- **Related**: ADRs 0039-0041 (long documents are a stated goal); F-054; F-006 (page sizes from a file).
- **Format impact**: no

### F-058 · medium · Canvas and drawing · Select All at a high zoom takes hundreds of megabytes and stops the window for over a second; on a 250 % display the selected ink is blurred

- **Where**: `src/core/model/selection.cpp:177-189` (`Selection::updateBuffer`); callers in `src/app/canvas/widget.cpp` (`undo()`, `redo()`, the zoom) and the select tool
- **Status**: proven (test)
- **What is wrong**: the selection's picture is made `2 * zoom` pixels a point, whatever the display's device pixel ratio, for the selection's whole bounding box, with no upper bound, on the GUI thread. The image is filled and then given its own alpha channel (`m_buffer.setAlphaChannel(m_buffer)`), which converts a copy to 8-bit grey and writes every pixel again.
- **How it fails**: (1) Size and time: one A4 page with ten short strokes spread over it, zoom 10, Select All: a 10,696 x 15,015 picture, 642 MB, and 1.4 s of the GUI thread on an optimized build during which the pen and the window do nothing (102 MB and 218 ms at zoom 4). At the real-size zoom of a 500 ppi screen (13.9) it is 1.2 GB. `Widget::undo()` and `redo()` make the picture again each time while something is selected. If the image cannot be allocated, `QImage` is null, painting on it only warns, and the selected elements are not drawn at all (they are taken out of the page's picture while selected). (2) Resolution: at display scale 1 the picture has four times the pixels the screen can show; at 2.5 it has 0.8 picture pixels per screen pixel (0.67 at 3), so what is selected turns soft the moment it is selected and sharp again when let go. CLAUDE.md asks for pixmaps scaled by `devicePixelRatioF()`.
- **Evidence**: `review/evidence/F-058/README.md`; the test is `review/evidence/F-057/tst_canvaslimits.cpp`, functions `selectionPictureIsBounded` and `selectionPictureFollowsTheDisplayScale` (the second with `QT_SCALE_FACTOR=1`, `2`, `2.5`).
- **Why it happens**: `qreal upscale = 2.0; m_buffer = QImage(static_cast<int>(upscale * zoom * width()), static_cast<int>(upscale * zoom * height()), QImage::Format_ARGB32_Premultiplied);`, then `fill`, `setAlphaChannel(m_buffer)`, and the elements painted at `upscale * zoom`. ADR 0042 ("What is left") accepts that this is drawn on the GUI thread and gives 55-190 ms at zoom 1.6; it does not mention that the cost grows with zoom squared and has no bound, nor the fixed factor 2.
- **Suggested fix**: make the picture `zoom * devicePixelRatio` pixels a point (pass the ratio in, as `Page::pixelWidth(zoom, dpr)` does) and set its `devicePixelRatio`; bound its pixel count (for instance to the pixels of the viewport times a small factor, or 64 million) and draw the selection at a lower resolution, stretched, beyond that; drop `setAlphaChannel` (a fill with `Qt::transparent` gives the same image); check for a null image and paint the elements directly then.
- **Test to add**: the two evidence functions, in `tst_commands` (and `tst_commands_scaled` for the scale): after Select All at zoom 10 the selection's picture is below a stated bound, and its pixels a point equal `zoom * devicePixelRatio`.
- **Related**: ADR 0042 ("What is left", first item); CLAUDE.md section 5 (pixmaps scaled by `devicePixelRatioF()`); F-059; area 06 (select tool).
- **Format impact**: no

### F-059 · medium · Canvas and drawing · At the largest zoom one visible A4 page takes 800 MB on a 200 % display and 1.25 GB at 250 %: visible pages have no memory limit

- **Where**: `src/app/canvas/pagerenderer.cpp:175-186` (`placeholder`), the buffer sizes from `src/core/model/page.cpp` (`Page::pixelWidth/pixelHeight`: `ceil(size * zoom * dpr)`), `src/app/canvas/pagerenderer.h:44` (`DefaultKeptBudget`), `src/app/canvas/tools/tooloverlay.cpp:21` (`renderer.emptyOverlay(pageNum)`)
- **Status**: proven (test)
- **What is wrong**: every visible page has a picture of the whole page at `zoom x devicePixelRatio`. ADR 0042's 256 MB budget counts only pages kept beyond the view; nothing bounds a visible page, the image a worker draws for it, the tool overlay of the same size, or the paper filled on the GUI thread in `placeholder()`.
- **How it fails**: an ordinary A4 page, zoom 10 (the zoom actions' limit; real-size zoom can raise it to 13.9): the page's picture is 5,950 x 8,420 = 200 MB at display scale 1, 11,900 x 16,840 = 801 MB at 2 and 14,875 x 21,050 = 1,252 MB at 2.5 (measured; the process held that much with a blank page and drawing on the GUI thread). Two pages are visible at a page boundary, a worker holds a second image of the size while it draws, the highlighter and shapes add an overlay of the size, and Select All adds F-058's picture: several GB on a laptop with a 200 % display, from zooming in on a normal page. When an allocation fails, from reading: `PageRenderer::draw` returns a null image which `take()` drops, so the page never turns sharp; `bufferZoom()` is 0 for a null picture, so `paintStroke` draws nothing and the pen writes without ink showing (the stroke is in the document). Not provoked here: it needs the machine out of memory.
- **Evidence**: `review/evidence/F-059/README.md`; the test is `review/evidence/F-057/tst_canvaslimits.cpp`, function `visiblePagePictureIsBounded` with `QT_SCALE_FACTOR=1`, `2` and `2.5` (200, 801, 1,252 MB).
- **Why it happens**: the double-buffered whole-page design (CLAUDE.md, ADR 0042) with sizes that are a pure product of page size, zoom and device pixel ratio. F-006 is the same missing bound seen from a hostile file (page size); here page size is normal and zoom and display scale do it.
- **Suggested fix**: one bound in one place, `PageRenderer`, where a page's picture size is decided (and the same number passed to `PageDrawQueue` and `ToolOverlay`): if `pixelWidth x pixelHeight` is above a limit (for instance 64 million pixels, 256 MB), make the picture at a lower zoom and let `paintEvent` stretch it, which both branches already do for a picture "of another size"; `bufferZoom()` already tells the pen tool the picture's real zoom. This also bounds what F-006's oversized page allocates on the canvas, whatever the page size. A sharper cure (tiles, or a picture of the visible part only) changes the canvas architecture and needs the owner's word (CLAUDE.md section 7). The thumbnails belong to area 08; they scale to a fixed width, so the same bound applied to their height would cover a very tall page.
- **Test to add**: the evidence function in `tst_commands` and `tst_commands_scaled`: at the largest zoom the sum of the visible pages' picture bytes stays below the stated bound, and a stroke drawn there still shows.
- **Related**: F-006 and F-018 (area 02: sizes from a file); F-058; ADR 0042 (256 MB budget, "up to 54 MB a page"); CLAUDE.md section 1 and 7 (double-buffered canvas).
- **Format impact**: no

### F-060 · low · Canvas and drawing · UBSan reports in three test programs: the canvas' event filter calls into its scroll area while the scroll area is being destroyed (the application itself does not reach it)

- **Where**: `src/app/canvas/widget.cpp:1495`, `:1499` (`Widget::eventFilter`), `:1552` (`Widget::viewEvent`); the fixture at `tests/tst_commands.cpp:143` (and the same in `tests/tst_drawing.cpp`)
- **Status**: proven (ASan)
- **What is wrong**: `Widget` filters the events of `m_scrollArea->viewport()` and, for every event, calls `m_scrollArea->viewport()` again to compare. When the scroll area is destroyed as a visible top-level window, `~QWidget` hides it, the hide sends events (`WindowDeactivate`, `Hide`) to the viewport, and the filter then makes a member call on an object whose `QAbstractScrollArea` part is already destroyed. That is undefined behaviour by the letter (in practice harmless: `viewport()` is not virtual and reads the d-pointer, which lives until `~QObject`).
- **How it fails**: only where the scroll area is a visible top-level window when it dies, which is what the tests' `Canvas` fixture does (`QScrollArea area;` by value, `area.show()`): the ASan+UBSan run prints the three reports in `tst_commands`, `tst_drawing` and `tst_commands_scaled`. Judged by reading and by test for the real window: `MainWindow` makes the scroll area its central widget (`mainwindow.cpp:150-151`), so it is never a top-level window; when the main window is hidden or closed the events reach the viewport while the scroll area is whole, and when the main window is destroyed its children are already hidden and get no such event. The evidence test shows no report for that ownership, closed first or destroyed while shown. Today the question does not even arise, as a closed `MainWindow` is never deleted (F-043). So: no user-visible effect; the cost is noise that hides real UBSan reports, and a trap for whoever embeds the canvas otherwise.
- **Evidence**: `review/evidence/F-060/` (`tst_canvasteardown.cpp`, README with the report and stack). `UBSAN_OPTIONS=print_stacktrace=1 build-asan/bin/tst_canvasteardown scrollAreaIsTheWindow` prints the reports; `... scrollAreaIsTheCentralWidget` prints none.
- **Why it happens**: `if (watched == m_scrollArea->viewport() && event->type() == QEvent::Paint)` (1495), `if (watched == m_scrollArea->viewport() && viewEvent(event))` (1499), `QWidget *viewport = m_scrollArea->viewport();` (1552). The canvas is a child of the viewport, so it is deleted only in `~QObject` of the viewport's parent chain, after `~QWidget` of the scroll area has hidden the window; `~Widget` does not take the filter off.
- **Suggested fix**: remember the viewport once (`QPointer<QWidget> m_viewport` set in the constructor) and compare `watched == m_viewport`; `viewEvent` can use `static_cast<QWidget *>(watched)`. Or make the tests' fixture own the scroll area as `MainWindow` does. Either removes the nine reports.
- **Test to add**: none new; the ASan+UBSan run of `tst_commands`, `tst_drawing` and `tst_commands_scaled` is the test (it should print no `runtime error`), best made a CI job with `-fno-sanitize-recover=undefined` once the reports are gone.
- **Related**: F-043 (area 03: closed windows are never deleted; if that is fixed with `WA_DeleteOnClose`, windows will be destroyed after `close()`, which the evidence test shows to be clean); area 12 (tests).
- **Format impact**: no

### F-062 · low · Canvas and drawing · Every pen, mouse and touch event asks the window system for the keyboard state

- **Where**: `src/app/canvas/widget.cpp:1099` (`Widget::handlePointer`)
- **Status**: unproven
- **What is wrong**: each pointer event, moves included, calls `qApp->queryKeyboardModifiers()`. Unlike `keyboardModifiers()`, which returns what Qt already knows, this asks the platform: on X11 (xcb) it is a request to the X server and a wait for its answer, per pen event, on the GUI thread, on the path ADR 0042 measures in hundredths of a millisecond.
- **How it fails**: nothing visible on a local, idle X server or on Wayland (where Qt answers from its own state). With a busy or remote X server (Xwayland under load, X over the network) each pen event waits for a round trip, and a 266 Hz pen queues events behind it. The offscreen platform used for all measurements here answers at once, so ADR 0042's figures and mine do not contain this cost.
- **Evidence**: none. To prove it: on an X11 session, run the pen benchmark of `review/evidence/F-054/tst_penpathcost.cpp` with `QT_QPA_PLATFORM=xcb` (the review's rules allow offscreen only) and compare with the call replaced by `event.modifiers`; or count the X requests per pen move with `xtrace`/`strace -c`.
- **Why it happens**: `// Under Linux the keyboard modifiers are not reported to tablet events; this works everywhere.` followed by `const ToolEvent rawEvent{event.pos, pressure, qApp->queryKeyboardModifiers()};`. The comment dates from Qt 4/5; in Qt 6 `QTabletEvent::modifiers()` is filled on xcb and Wayland.
- **Suggested fix**: ask once at the press (and when a key event arrives while a gesture runs) and keep the answer for the moves, or use the event's own modifiers where the platform fills them and fall back to the query only at the press.
- **Test to add**: in `tst_input`, a pen stroke with Shift held in the synthetic events' modifiers behaves as today (whatever the tools do with Shift), so that the change is safe; the cost itself needs the benchmark on xcb.
- **Related**: ADR 0042 (pen path); area 07 (input); F-056.
- **Format impact**: no

## Format freeze candidates

None seen. Nothing in this area is written to `.qink` or `.xopp`; no finding here has a format
impact. (The 16,777,215 px canvas of F-057 and the picture sizes of F-059 are reasons to state
limits for page count and page size in the format's specification, which F-006 and F-027 already
ask for.)

## Design notes

Proposals, not bugs.

- **`PageLayout` computes everything from the pages each time.** `pageTop` walks the pages before,
  `pageLeft`, `widestPage`, `pageAt` and `canvasSize` walk all pages, and a `PageLayout` is made
  for nearly every question. That is fine for 50 pages and is the root of F-054 and of the
  O(pages) part of each pen event. A layout that keeps the page tops and the widest width,
  remade when the document's revision or the zoom changes, makes every question O(1) or
  O(log pages) and costs 8 bytes a page.
- **Two paint branches.** `paintEvent` places and copies pages twice, once for `State::DRAWING`
  and once for everything else. F-053 and F-054 both exist only because the drawing branch does
  it differently. One function that paints a page with the event's clip, used by both, would
  remove both (the raster engine clips per span, so the small repaint stays cheap).
- **One picture per whole page at zoom x display scale** (ADR 0042, CLAUDE.md). It makes the pen
  path simple, and it makes memory a product of page size, zoom and scale (F-059, F-006). A
  bound on the picture's pixels with stretching beyond it keeps the architecture; tiles or a
  picture of the visible part would be the real answer for zoom 10 on a 200 % display, and need
  the owner's decision.
- **The canvas as one widget as tall as the document** inside a `QScrollArea` (F-057) limits
  pages x zoom. Scrolling handled by the canvas itself would lift that and would also let the
  canvas sit on whole device pixels at fractional scales.
- **The selection's picture** (F-058) is a second, larger copy of the selected ink kept only so
  that dragging is cheap. Drawing the selected elements through a painter transform while they
  are few, and a bounded picture when they are many, would do without the 2 x factor.

## Notes for other areas

- **Area 06 (tools)**: F-055's rect is in `pentool.cpp`. With the same screen comparison at
  display scale 1.5 the highlighter, line, rectangle and ellipse show differences between small
  repaints and a full repaint while the pen is down: 44, 997, 588 and 1,834 pixels (channel
  difference up to 251), only along the edges of the shape being drawn; 0 at scale 1, and 0 for
  both erasers and both selection tools. Not analysed further (the overlay's copy at a
  fractional position is the likely cause, as in F-053); not given an ID.
- **Area 02 (untrusted input)**: `Widget::setZoom` clamps with `std::clamp`, which lets NaN
  through: `zoomTo(NaN)` leaves `zoom()` NaN and the canvas 0 x 0 (tested). `fitWidthOf` divides
  the view's width by the page's width, so a page width of NaN from a file (F-018) gets there at
  `setDocument`. `PageLayout::canvasSize` sums heights in an `int` (overflow past 2^31, for
  F-006's sizes). A bound on a page picture's pixels in `PageRenderer` (F-059's fix) would also
  bound what F-006's page allocates on the canvas.
- **Area 03 (threads)**: F-043 (closed windows never deleted) seen from here too. If it is fixed
  with `WA_DeleteOnClose`, `Widget` will be destroyed after `close()`: F-060's test shows the
  event filter is clean for that order.
- **Area 12 (tests)**: (1) The three `tst_drawing` failures under ThreadSanitizer are limits of
  the tests: `closingWhileAPageIsDrawnIsQuick` asserts `timer.elapsed() < 200` at
  `tst_drawing.cpp:844` (297 ms under the slowdown; the code stops a draw between elements, it
  has no time limit of its own), and `penIsNotHeldByAThumbnail` (`:1624`) and
  `erasingRightAfterAZoomTurnsThePageSharp` (`:1399`) time out in their first
  `QTRY_VERIFY(canvas.visibleSharp())`, the 5 s default being too short to draw a page of 40,000
  or 20,000 strokes under TSan (5,350 ms would have done). No timing assumption was found in the
  canvas code behind them. (2) No canvas test looks at what the window really shows after small
  repaints: all compare `grab()` pictures or page buffers, which is why F-053 and F-055 pass
  the suite. (3) `tst_commands_scaled` and `tst_input_scaled` run at 1.25 only; F-053 is ten
  times stronger at 1.5, 1.75 and 2.5. (4) Nothing tests a canvas near `QWIDGETSIZE_MAX`, the
  picture sizes at the largest zoom, or the cost of a paint with thousands of pages.
- **Area 11 (manual and ADRs)**: ADR 0042's "a pen event costs 0.01-0.02 ms whatever the page
  holds" is right about the page and silent about the stroke's length and the page count
  (F-056, F-054); its table has no row for the repaint that follows a pen event.

## Not covered

- **Other platforms**: every proof ran on the offscreen platform. F-053 depends on the raster
  paint engine, which xcb, Wayland and Windows windows use as well; it was not seen on a real
  screen. F-062 could not be measured at all (it needs xcb).
- **A change of display scale while running** (`QEvent::DevicePixelRatioChange`, a window moved
  between screens): read only. The handler asks for all pages again and returns early while the
  zoom settles; the offscreen platform has one screen of a fixed scale, so it was not exercised.
- **Out of memory** (null pixmaps and images, F-059's last part): from reading only.
- **`pagedrawqueue.cpp` and `pdfrenderqueue.cpp`**: their interfaces only (area 03 has them).
  PDF page backgrounds on the canvas, and `pdfPictureReady` arriving while a zoom settles, were
  not tested.
- **Ruler and real-size maths** (`ruler.cpp`, `rulerlayer.cpp`, `realsize.cpp`): read once, no
  defect noted, nothing run beyond the project's own `tst_ruler`.
- **Re-entrancy** (a dialog or the quick menu opened from a press, `setDocument` during a
  gesture, a glide or a text edit): read in the first pass without a defect noted; not exercised
  by tests of mine.
- **Kinetic scrolling, pinch zoom, the hand tool, the scroll position kept across a zoom**: read
  only.
- **`docs/QInkDoc.md`**: its statements about zoom and the canvas were not compared with the code.
- **The tools' own logic** (area 06), **input** (area 07), **thumbnails and panels** (area 08).
- **Debug-build timings**: not used; all times are from the optimized build in the review's
  scratch folder.
