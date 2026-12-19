# Area 05: Canvas and drawing

Status: VERIFIED
Reviewer: a05
Verifier: v05
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

Nine findings: F-053 to F-060 and F-062 (3 medium, 6 low; none critical or high). Eight are proven
by a test in `review/evidence/`, F-062 is from reading. All tests ran on the offscreen platform,
Qt 6.8.3; times are from a GCC RelWithDebInfo build made for this review outside the repository.

After verification (v05): all nine kept, none dropped, none added. F-054 and F-057 went from
medium to low (they need documents of 2,000 pages and more). F-053 was rewritten: its figures
were measured against a reference that was itself displaced, its cause is wider than the pen's
paint branch (the shape tools show it more, through Qt's own two clip paths), and the first
proposed fix would not have been enough; the reviewer's unnumbered note about the shape tools
is now part of it. F-060 is test-only and belongs to the Tests area. F-062 is confirmed by
reading Qt's xcb plugin and stays unproven (it cannot be measured on the offscreen platform).

## Summary for the owner's questions

*"Is the right area repainted?"* The window was read back from the platform's backing store after
the small repaints each operation asks for, and compared with the window after a full repaint, at
display scales 1, 1.25, 1.5 and 2.5.

- **Right** (0 pixels differ at every scale tried): after pen-up, undo and redo of a stroke, the
  stroke eraser, Select All, a selection dragged, dropped, undone and let go, a zoom step once
  settled, a page added before and a page removed.
- **Wrong while the pen is down**: the pen's repaint rect is too small for a thick pen at a high
  zoom and for a stroke part that ended at the page edge (F-055, every scale), and at fractional
  scales the copies made under the pen, and under a line, rectangle or ellipse being drawn, land
  a device pixel off (F-053: about 1,500 to 2,100 pixels of existing writing after one pen
  stroke and 6,300 to 12,500 after one shape at 1.25 to 1.75, in the 800 x 600 device pixels
  looked at; none at 1 and 2). Both heal at pen-up. (Figures corrected by the verifier.)

*"Are pixmaps scaled by devicePixelRatioF()?"* The page pictures are (`Page::pixelWidth(zoom, dpr)`,
measured 2,975 x 4,210 for A4 at zoom 2, scale 2.5), and so is the tool overlay
(`tooloverlay.cpp:39`). The selection's picture is not: it is always 2 x zoom (F-058).
Thumbnails belong to area 08.

*"Zoom limits and very large pages."* `zoomTo` clamps 0, -1, 1e-9, 1e9 and infinity to 0.1 and 10
(tested). NaN passes `std::clamp` and leaves the canvas 0 x 0; the UI can only produce it from a
NaN page size out of a file, which is F-018's. A `.qink` without pages is refused by the reader
(tested), so the canvas never gets an empty document from a file. What has no limit: the canvas
height (F-057), the picture of a visible page (F-059) and the selection's picture (F-058).
(Verifier: 10 is the largest zoom Zoom In, Ctrl+wheel and pinch give; all go through
`Widget::setZoom`. Real-size zoom can lift the limit above 10 only on a screen reporting more
than 360 logical pixels an inch with the calibration at its limit of 2.)

*"The pen path must stay fast."* Traced and measured, see "The pen path" below. ADR 0042's figure
for one pen event holds for a short stroke in a short document, whatever the page holds. It does
not hold for a long stroke (F-056) or a very long document (F-054: the repaint that follows each
event is the real cost there, 2 ms at 1,000 pages, 20 ms at 3,000). One more piece of work per event is flagged from
reading (F-062).

*The UBSan reports at `widget.cpp:1495`, `1499`, `1552`*: only the tests' fixture reaches them; the
real window does not (verified by reading every way the application owns and closes a window).
Recorded as F-060 (low), with a test that shows both ways of owning the scroll area; it belongs
to the Tests area.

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
| 500 pages (verifier) | | | 0.009 ms | 0.55 ms |
| 1,000 pages (verifier) | | | 0.011 ms | 2.2 ms |
| 2,000 pages (verifier) | | | 0.019 ms | 8.6 ms |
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

### F-053 · medium · Canvas and drawing · On a display scaled 125 %, 150 %, 175 % or 250 %, writing that is already there jumps by a pixel in the areas repainted while one writes or draws a shape

- **Where**: `src/app/canvas/widget.cpp:870-889` (`Widget::paintEvent`, the `State::DRAWING` branch, used while the pen writes: a cut-out copy of the page's picture) and `:921-935` (the other branch, used while a line, rectangle, ellipse or highlighter stroke is drawn: the whole picture, copied to a position that is not a whole device pixel)
- **Status**: proven (test)
- **What is wrong**: the canvas copies each page's picture to the window at a position that is whole in logical pixels (scroll position, page position, repaint rect) and therefore falls between device pixels at a fractional display scale. Qt's raster engine must round every such copy, and it does not round all of them alike. (1) The pen's branch copies a cut-out (`drawPixmap(rectTarget, buffer, rectSource)` with `rectTarget = pageRect.intersected(event->rect())`): its fractional source and target edges round differently from the whole-page copy of the idle state. (2) The other branch copies the whole page and lets the paint event's clip cut it; Qt paints that through one code path when the event's region is one rect and through another when it is several rects, and the two round a fractional position differently. The shape tools ask for several rects a move (`ShapeTool::paintOverlay`, `shapetool.cpp:270-279`). Either way the writing already on the page lands one device pixel off, inside the repainted area only, compared with where the idle window showed it.
- **How it fails**: `QT_SCALE_FACTOR=1.25` (or a display at 125 %, 150 %, 175 %: the usual settings of Windows laptops and of Wayland fractional scaling), a page with writing on it. Write over or beside it, or drag out a line, rectangle or ellipse: inside the small areas repainted under the pen the old strokes sit one device pixel to the right or lower (or both) than in the rest of the page, so thin lines get a step at the edge of each repainted area; when the pen is lifted the whole view is repainted and they jump back. Nothing is wrong in the document, and nothing is wrong on the screen after the gesture. Measured (verifier; pixels **the new stroke or shape does not touch** that differ from the idle picture after 120 moves, in the top left 800 x 600 device pixels of the window; in brackets those differing by 96 or more in a colour channel):

  | scale | pen, zoom 1.7, scrolled to 114/87 | pen, zoom 1, not scrolled | line / rectangle / ellipse, zoom 1.7 | ellipse, zoom 1 |
  |---|---|---|---|---|
  | 1 | 114 (0) | 69 (0) | 0 / 0 / 0 | 0 |
  | 1.25 | 2,100 (658) | 1,454 (471) | 10,763 (2,178) / 11,070 (2,673) / 8,863 (1,883) | 0 |
  | 1.5 | 1,861 (829) | 121 (0) | 8,576 (4,786) / 8,576 (4,786) / 6,294 (3,514) | 0 |
  | 1.75 | 1,778 (749) | 73 (0) | 12,356 (2,422) / 12,461 (2,530) / 10,007 (1,996) | 0 |
  | 2 | 86 (0) | 58 (0) | not run | not run |

  The 58 to 142 faint pixels (all below 32) at every scale are the new stroke's own edge, which looks slightly different segment by segment than whole; they are not this defect. Of the pen's 1,861 pixels at 1.5, 911 equal the idle picture moved one pixel to the right, 387 one right and one down, 275 one down: it is the ink moving, not antialiasing noise. The highlighter, which asks for one rect a move, shows 1 to 64 pixels. Whether it shows depends on where the page lies: at 1.5 a page not scrolled and at zoom 1 is on whole device pixels and is right. One more effect of the pen's branch: anything that repaints the whole view while the pen is down (an expose, `update()`) shows the **whole view** one pixel off at 1.5 and 1.75 when the scroll position is odd (58,942 and 64,693 of 480,000 pixels differ from the idle picture). The reviewer's first test compared the small repaints with exactly such an `update()` while the pen was down, so its figures (61,378 at 1.5, 66,216 at 1.75, 74,773 at 2.5) mostly count that reference being off, not what a writer sees; the table above replaces them.
- **Evidence**: `review/evidence/F-053/tst_repaintvsidle.cpp` (verifier): `qink` rows fail at 1.25, 1.5 and 1.75 and pass at 1 and 2; `plainQt` rows are a control without QInk code. `V05_SX=114 QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1.5 build/bin/tst_repaintvsidle`. The README has the output. (`tst_canvasrepaint.cpp`, the reviewer's first test, is kept: it shows that the pen's branch disagrees with itself, see above.)
- **Why it happens**: Qt paints a widget into the window's raster backing store with the painter scaled by the device pixel ratio; `QRasterPaintEngine::drawImage` (Qt 6.8.3 `qpaintengine_raster.cpp:2292-2340`) rounds the target of a scaled copy to whole device pixels (`tr.setX(qRound(tr.x()))`) but not its source rect, and takes this fast path only when the clip is a single rect (`!clip || clip->hasRectClip`); with a region of several rects it falls through to the general span path, which places the picture by another rounding. The control shows it without any QInk code: a plain widget in a `QScrollArea` painting one picture whole, at scroll 114/87: one rect an event 0 (1.25), 744 (1.5), 0 (1.75) pixels differ from the picture painted at once; several rects an event 36,943, 25,820, 54,151; a cut-out copy as in QInk's pen branch 14,599, 49,989, 54,283; and **0 in all cases when the picture's top left is first put on a whole device pixel of the window**. So Qt is not exact for a picture at a fractional position, every Qt program copying a cached picture there has this, and the program is where it is avoided: QInk decides where its page pictures land. The same paint path (`QWidgetRepaintManager`, `QRasterPaintEngine` on the backing store's `QImage`) is used by the xcb, Wayland and Windows plugins as by offscreen; it was not looked at on a real screen. The canvas tests that run at 1.25 (`tst_commands_scaled`, `tst_input_scaled`) look at pictures from `grab()`, which repaints everything, so they cannot see this.
- **Suggested fix**: in `paintEvent`, both branches, put each page's picture on a whole device pixel of the window before copying it whole: with `origin = QPointF(mapTo(window(), QPoint(0, 0))) * dpr` and the page's wanted corner `p = origin + QPointF(pageLeft, pageTop) * dpr`, translate the painter by `(QPointF(qRound(p.x()), qRound(p.y())) - origin) / dpr` and draw the whole picture with target size `buffer.size() / dpr` (the control's third mode does exactly this and gives 0 differing pixels with one and with several rects an event at 1.25, 1.5, 1.75 and 2.5). The tool overlay and the selection must be painted with the same translation. Making the pen's branch paint as the idle branch does (the first proposal) is needed as well, to drop the cut-out, but is **not enough** alone: the shape tools already use the idle branch and show the larger numbers, and on a real tablet several pen moves fall into one paint event, whose region then has several rects. Pen positions are not affected by a shift of at most half a device pixel, but `PageLayout::toPage` could take the same rounding to stay exact.
- **Test to add**: the `qink` function of the evidence test, in a canvas test registered at `QT_SCALE_FACTOR=1.25` and `1.5` as `tst_commands_scaled` is: with the pen down (and with a rectangle being dragged), pixels of the screen read back with `QScreen::grabWindow` that the gesture does not touch equal the screen before the gesture. Scroll the view to an odd position first (at 1.5 an unscrolled page hides the defect).
- **Related**: CLAUDE.md section 5 ("strokes remain crisp at arbitrary fractional display scales", and section 2's run at `QT_SCALE_FACTOR=1.25`): this is a breach of that rule with a visible, passing effect; ADR 0042 (pen path); F-055 (the rect itself too small); F-054 (same branch; one paint routine for both branches settles both); area 06 (the shape tools' several rects a move).
- **Format impact**: no
- **Verification**: confirmed in substance, corrected in figures, cause and fix. Rebuilt and re-ran the reviewer's test (same counts), found its reference (`update()` with the pen down) is itself displaced, wrote `tst_repaintvsidle.cpp` comparing with the idle picture on pixels the gesture does not touch, and a plain-Qt control that separates QInk's cut-out copy from Qt's own two clip paths and shows that placing the picture on whole device pixels gives 0. The reviewer's note about the shape tools at 1.5 is this defect and is now part of it. Severity kept at medium as a broken CLAUDE.md rule with a visible effect; nothing is lost and the screen is right after each gesture, so it is at the low end of medium.

### F-058 · medium · Canvas and drawing · Select All at a high zoom takes hundreds of megabytes and stops the window for over a second; on a 250 % display the selected ink is blurred

- **Where**: `src/core/model/selection.cpp:177-189` (`Selection::updateBuffer`); callers in `src/app/canvas/widget.cpp` (`undo()`, `redo()`, the zoom) and the select tool
- **Status**: proven (test)
- **What is wrong**: the selection's picture is made `2 * zoom` pixels a point, whatever the display's device pixel ratio, for the selection's whole bounding box, with no upper bound, on the GUI thread. The image is filled and then given its own alpha channel (`m_buffer.setAlphaChannel(m_buffer)`), which converts a copy to 8-bit grey and writes every pixel again.
- **How it fails**: (1) Size and time: one A4 page with ten short strokes spread over it, zoom 10 (the largest zoom of Zoom In, Ctrl+wheel and pinch), Select All: a 10,696 x 15,015 picture, 642 MB, and 1.4 s of the GUI thread on an optimized build during which the pen and the window do nothing (102 MB and 218 ms at zoom 4, 160 MB and 338 ms at zoom 5; at fit-width in a 1,920 px window, zoom 3.1, about 60 MB and 130 ms: the cost goes with the selected area times zoom squared, not with what is selected). `Widget::undo()` and `redo()`, a change of colour, width, pattern or font of the selection, a turn of it and the end of a zoom all make the picture again while something is selected (`widget.cpp:505-544`, `:1946`, `:2420`, `:2433`, `:2484`). If the image cannot be allocated, `QImage` is null, painting on it only warns, and the selected elements are not drawn at all (they are taken out of the page's picture while selected). (2) Resolution: at display scale 1 the picture has four times the pixels the screen can show; at 2.5 it has 0.8 picture pixels per screen pixel (0.67 at 3), so what is selected turns soft the moment it is selected and sharp again when let go. CLAUDE.md asks for pixmaps scaled by `devicePixelRatioF()`.
- **Evidence**: `review/evidence/F-058/README.md`; the test is `review/evidence/F-057/tst_canvaslimits.cpp`, functions `selectionPictureIsBounded` and `selectionPictureFollowsTheDisplayScale` (the second with `QT_SCALE_FACTOR=1`, `2`, `2.5`).
- **Why it happens**: `qreal upscale = 2.0; m_buffer = QImage(static_cast<int>(upscale * zoom * width()), static_cast<int>(upscale * zoom * height()), QImage::Format_ARGB32_Premultiplied);`, then `fill`, `setAlphaChannel(m_buffer)`, and the elements painted at `upscale * zoom`. ADR 0042 ("What is left") accepts that this is drawn on the GUI thread and gives 55-190 ms at zoom 1.6; it does not mention that the cost grows with zoom squared and has no bound, nor the fixed factor 2.
- **Suggested fix**: make the picture `zoom * devicePixelRatio` pixels a point (pass the ratio in, as `Page::pixelWidth(zoom, dpr)` does) and set its `devicePixelRatio`; bound its pixel count (for instance to the pixels of the viewport times a small factor, or 64 million) and draw the selection at a lower resolution, stretched, beyond that; drop `setAlphaChannel` (a fill with `Qt::transparent` gives the same image); check for a null image and paint the elements directly then.
- **Test to add**: the two evidence functions, in `tst_commands` (and `tst_commands_scaled` for the scale): after Select All at zoom 10 the selection's picture is below a stated bound, and its pixels a point equal `zoom * devicePixelRatio`.
- **Related**: ADR 0042 ("What is left", first item); CLAUDE.md section 5 (pixmaps scaled by `devicePixelRatioF()`); F-059 (the same missing bound on the page's picture; one pixel limit can serve both); F-006 (a separate defect, the page size taken from a file unchecked: Select All on such a page is one more place where its size becomes pixels, and the bound proposed here stops that too, so this is where the selection's half of F-006's cure belongs; F-006's own bound on the page size does not help here, where the page is an ordinary A4); F-021 (not related beyond the theme: it counts the pixels of pictures stored in a file, decoded when the file is read); area 06 (select tool).
- **Format impact**: no
- **Verification**: read `Selection::updateBuffer` and `Selection::paint` (fixed factor 2, no bound, drawn stretched to the selection's rect) and all its callers; re-ran `selectionPictureIsBounded` on the optimized build at zoom 4 (102 MB, 217 ms) and zoom 5 (160 MB, 338 ms), which fit the reviewer's 642 MB and 1.4 s at zoom 10 (not run at 10, to spare the shared machine), and `selectionPictureFollowsTheDisplayScale` at scale 2.5 (4 picture pixels a point where the screen has 5: FAIL). Reached from the interface without any crafted file. The 13.9 "real-size" zoom of the draft was dropped from the text: it needs a screen of 360 logical pixels an inch and the calibration at its limit. Separate from F-006 and F-021, see Related. Severity medium kept: a wait of over a second and hundreds of MB from Select All at a high zoom, and a breach of CLAUDE.md's rule on `devicePixelRatioF()` that shows on displays scaled above 200 %.

### F-059 · medium · Canvas and drawing · At the largest zoom one visible A4 page takes 800 MB on a 200 % display and 1.25 GB at 250 %: visible pages have no memory limit

- **Where**: `src/app/canvas/pagerenderer.cpp:175-186` (`placeholder`), the buffer sizes from `src/core/model/page.cpp` (`Page::pixelWidth/pixelHeight`: `ceil(size * zoom * dpr)`), `src/app/canvas/pagerenderer.h:44` (`DefaultKeptBudget`), `src/app/canvas/tools/tooloverlay.cpp:21` (`renderer.emptyOverlay(pageNum)`)
- **Status**: proven (test)
- **What is wrong**: every visible page has a picture of the whole page at `zoom x devicePixelRatio`. ADR 0042's 256 MB budget counts only pages kept beyond the view; nothing bounds a visible page, the image a worker draws for it, the tool overlay of the same size, or the paper filled on the GUI thread in `placeholder()`.
- **How it fails**: an ordinary A4 page, zoom 10 (the limit of Zoom In, Ctrl+wheel and pinch: a pinch held to its end gets there): the page's picture is 5,950 x 8,420 = 200 MB at display scale 1, 11,900 x 16,840 = 801 MB at 2 and 14,875 x 21,050 = 1,252 MB at 2.5 (measured; the process held that much with a blank page and drawing on the GUI thread). Two pages are visible at a page boundary, a worker holds a second image of the size while it draws, the highlighter and shapes add an overlay of the size, and Select All adds F-058's picture: several GB on a laptop with a 200 % display, from zooming in on a normal page. When an allocation fails, from reading: `PageRenderer::draw` returns a null image which `take()` drops, so the page never turns sharp; `bufferZoom()` is 0 for a null picture, so `paintStroke` draws nothing and the pen writes without ink showing (the stroke is in the document). Not provoked here: it needs the machine out of memory.
- **Evidence**: `review/evidence/F-059/README.md`; the test is `review/evidence/F-057/tst_canvaslimits.cpp`, function `visiblePagePictureIsBounded` with `QT_SCALE_FACTOR=1`, `2` and `2.5` (200, 801, 1,252 MB).
- **Why it happens**: the double-buffered whole-page design (CLAUDE.md, ADR 0042) with sizes that are a pure product of page size, zoom and device pixel ratio. F-006 is the same missing bound seen from a hostile file (page size); here page size is normal and zoom and display scale do it.
- **Suggested fix**: one bound in one place, `PageRenderer`, where a page's picture size is decided (and the same number passed to `PageDrawQueue` and `ToolOverlay`): if `pixelWidth x pixelHeight` is above a limit (for instance 64 million pixels, 256 MB), make the picture at a lower zoom and let `paintEvent` stretch it, which both branches already do for a picture "of another size"; `bufferZoom()` already tells the pen tool the picture's real zoom. This also bounds what F-006's oversized page allocates on the canvas, whatever the page size. A sharper cure (tiles, or a picture of the visible part only) changes the canvas architecture and needs the owner's word (CLAUDE.md section 7). The thumbnails belong to area 08; they scale to a fixed width, so the same bound applied to their height would cover a very tall page.
- **Test to add**: the evidence function in `tst_commands` and `tst_commands_scaled`: at the largest zoom the sum of the visible pages' picture bytes stays below the stated bound, and a stroke drawn there still shows.
- **Related**: F-006 (a separate defect with the same end: there a page size from a file is not checked, here the page is ordinary and zoom times display scale make the pixels. F-006's proposed bound on the page size, 14,400 pt, does not bound the picture: 14,400 x 14,400 pt is 829 MB at zoom 1, and an A4 page is 800 MB at zoom 10 on a 200 % display. The pixel bound proposed here, in `PageRenderer`, is the place where the canvas half of F-006's cure belongs; F-006's text names this case in its Related line); F-021 (not the same: pixels of pictures stored in a file, counted when the file is read; nothing in its fix touches the canvas); F-018 (sizes from a file); F-058; ADR 0042 (256 MB budget, "up to 54 MB a page", which is an A4 page at zoom 2.6 on a 200 % display: the ADR did not look at the largest zoom); CLAUDE.md section 1 and 7 (double-buffered canvas).
- **Format impact**: no
- **Verification**: read `Page::pixelWidth/pixelHeight`, `PageRenderer::placeholder`, `emptyOverlay` and the kept-pages budget (it counts only pages beyond the view); re-ran the evidence function at scale 1, zoom 10 and at scale 2, zoom 5: both 5,950 x 8,420 = 200 MB (process peak 227 and 237 MB), so the size is the plain product and 801 MB at scale 2 and 1,252 MB at 2.5 follow; those two were not run, to spare the shared machine. Zoom 10 is reached through the interface. What happens when the picture cannot be made was checked by reading only: `placeholder()` stores the null pixmap, `bufferZoom()` gives 0 for it, `paintStroke` returns, both paint branches fill the page with its paper colour; no null picture is dereferenced, the stroke still goes into the document, the user writes without seeing ink. On Linux the more likely end is the system killing the process (memory is handed out before it is there). Separate from F-006 and F-021, see Related. Severity medium kept: gigabytes from zooming in on an ordinary page on any 200 % display (every Mac), without a crafted file.

### F-054 · low · Canvas and drawing · In a document of several thousand pages the ink lags behind the pen: every repaint while the pen is down costs 2 ms at 1,000 pages, 20 ms at 3,000 and 65 ms at 5,421

- **Where**: `src/app/canvas/widget.cpp:867-897` (`Widget::paintEvent`, the `State::DRAWING` branch), `src/core/view/pagelayout.cpp:26-41` (`pageLeft`, `widestPage`)
- **Status**: proven (test)
- **What is wrong**: while the pen is down, each paint event walks all pages and calls `layout.pageLeft(i)` for every one before it looks whether the page is in the repainted rect. `pageLeft` calls `widestPage()`, which walks all pages again. One repaint of 41 pixels therefore costs pages x pages steps.
- **How it fails**: open a long document (ADR 0039-0041 name a stress file of 5,421 pages) and write. Measured on an optimized build, blank A4 pages, zoom 1 (what is on the pages does not matter, the cost is the loop): the repaint after one pen move takes 0.008 ms with 1 page, 0.03 ms with 100, 0.19 ms with 300, 0.55 ms with 500, 2.2 ms with 1,000, 8.6 ms with 2,000, 19.6 ms with 3,000 and 63 to 66 ms with 5,421 (four times the cost for twice the pages). So a 1,000-page textbook is not affected (2.2 ms is an eighth of a 60 Hz frame); ADR 0042's own goal for work on the GUI thread (8 ms) is passed at about 1,900 pages; at 60 Hz a frame is 16.7 ms: from about 2,800 pages (2,000 on a 120 Hz screen, fewer on a slower machine than this one) the GUI thread cannot repaint once per frame while writing, and at 5,421 pages the ink appears at about 15 frames a second and pen events queue behind the paints. The idle branch (lines 907-919) culls pages first and does not have this cost.
- **Evidence**: `review/evidence/F-054/` (`tst_penpathcost.cpp`, function `repaintWhileDrawingDoesNotGrowWithThePageCount`, and the table of `bench` in `measured-optimized.txt`). `QT_QPA_PLATFORM=offscreen build-rel/bin/tst_penpathcost repaintWhileDrawingDoesNotGrowWithThePageCount`.
- **Why it happens**: `for (size_t i = 0; i < buffers.size(); ++i) { ... const QRectF pageRect(layout.pageLeft(i), pageTop, page.pixelWidth(m_zoom, dpr) / dpr, ...); const QRectF rectTarget = pageRect.intersected(event->rect());` and `PageLayout::pageLeft`: `return (widestPage() - m_document.pages[pageNum].pixelWidth(m_zoom)) / 2;` with `widestPage()` a loop over `m_document.pages`. The comment above the loop ("Every page is copied, not just the one being drawn on") explains why all pages are visited, not why each visit is O(pages).
- **Suggested fix**: test the page's vertical extent against `event->rect()` before anything else, as the idle branch does, and take `widestPage()` once before the loop (or give `PageLayout` cached page tops and the widest width, computed once per layout: see the design note on `PageLayout`). The same change removes the O(pages) part of the pen event itself (`layout.toPage` twice per move in `PenTool::move`, 0.006 ms -> 0.042 ms at 5,421 pages).
- **Test to add**: in `tst_drawing`: with 3,000 blank pages, count the calls or bound the time of a paint event in `State::DRAWING` relative to the same with one page (the evidence function does the latter); ADR 0042's table should gain a row "repaint under the pen, 5,421 pages".
- **Related**: ADR 0042 (its "one pen event" row measures the event without the repaint that follows; its sentence "a pen event costs 0.01-0.02 ms whatever the page holds" is true as written, it says nothing about the page count); ADRs 0039-0041 (the 5,421-page stress file); F-053 (same branch); F-056.
- **Format impact**: no
- **Verification**: read the loop and `PageLayout::pageLeft`/`widestPage` (as described: pages x pages steps a paint event in the pen's branch only), rebuilt the test against the optimized build and re-ran it with rows added for 100, 500, 1,000 and 2,000 pages (README); the reviewer's figures reproduce (19.6 against 19.5 ms, 65.6 against 62.7 ms). Severity lowered from medium to low: nothing is lost, and up to 1,000 pages, the long document one meets, the cost is 2.2 ms and cannot be seen; it is plain to see only in documents of 3,000 pages and more, which are rare, though the project's own stress file is one of them. If the owner counts that file as supported use, this is medium.

### F-057 · low · Canvas and drawing · In a document of thousands of pages the last pages cannot be reached once the zoomed canvas is taller than 16,777,215 pixels

- **Where**: `src/app/canvas/widget.cpp:130-152`, `:1856`, `:1921` (`resize(getWidgetGeometry().size())`), `src/core/view/pagelayout.cpp:69-79` (`PageLayout::canvasSize`)
- **Status**: proven (test)
- **What is wrong**: the canvas is one `QWidget` as tall as all pages together. Qt cuts a widget's size at `QWIDGETSIZE_MAX` (16,777,215) without a word, so everything below that height does not exist on the screen. Nothing in QInk checks or tells.
- **How it fails**: 6,000 blank A4 pages at zoom 3.4 need 17,237,990 px; the widget is 16,777,215 px high. Scrolling, Last Page, the Pages panel and `scrollDocumentToPageNum` all end at page 5,840; pages 5,841 to 6,000 cannot be seen or written on until the user zooms out. For A4 pages the limit is passed when `pages x (842 x zoom + 10) > 16,777,225`: from 19,692 pages at zoom 1; at the zoom a document opens with (fit to width: 2.25 in a view 1,340 px wide, 3.1 in one of 1,850 px, 4.2 in one of 2,500 px) from about 8,800, 6,400 and 4,700 pages; from 1,991 pages at zoom 10, the largest zoom the interface gives (`MAX_ZOOM`; Zoom In, Ctrl+wheel and pinch all go through `Widget::setZoom`, which clamps to it). Seen the other way: 3,000 pages above zoom 6.6, and 5,421 pages (the stress file of ADRs 0039-0041) from zoom 3.67, which is one Zoom In step from fit-width in a 1,920 px window and less than fit-width in a 2,560 px one. A document of 1,000 A4 pages is never affected. Taller pages count for more. The limit is in logical pixels, so the display scale does not matter. The user is told nothing; zooming out brings the pages back, and nothing in the document is harmed. The page layout itself (`pageTop`, `pageAt`) still counts the cut pages, so page numbers and positions past the end disagree with what is shown.
- **Evidence**: `review/evidence/F-057/` (`tst_canvaslimits.cpp`, function `lastPageCanBeReached`). `QT_QPA_PLATFORM=offscreen build/bin/tst_canvaslimits lastPageCanBeReached`.
- **Why it happens**: `resize(getWidgetGeometry().size())` with `getWidgetGeometry()` = `QRect(QPoint(0, 0), pageLayout().canvasSize())`; `QWidget::resize` bounds the size by the maximum size, `QWIDGETSIZE_MAX` by default. `canvasSize()` sums the heights in an `int`, which is the next limit (2^31).
- **Suggested fix**: for 1.0, bound the zoom by the document: in `Widget::setZoom` clamp to the largest zoom at which `canvasSize().height() <= QWIDGETSIZE_MAX`, and say so in the status bar when the bound is reached (also after pages are added). The real cure is a canvas that is not as tall as the document: a widget of the viewport's size (or a `QAbstractScrollArea` subclass) that maps a 64-bit scroll position to pages itself; with cached page tops this also answers F-054.
- **Test to add**: the evidence function in `tst_commands` (canvas on a real `Widget`): after `pageLast()` in a 6,000-page document at zoom 3.4, `currentPage()` is the last page (or, with the zoom bound, the zoom is below 3.4 and the last page is reached).
- **Related**: ADRs 0039-0041 (long documents are a stated goal); F-054; F-006 (page sizes from a file: one very tall page passes the same limit).
- **Format impact**: no
- **Verification**: read `resize(getWidgetGeometry().size())` at the three places and `PageLayout::canvasSize`; re-ran the evidence function (widget 16,777,215 px high where 17,237,990 are needed; the scroll bar ends at 16,776,631, and Last Page and `scrollDocumentToPageNum(last)` both end on page 5,840 of 6,000). Checked that the zoom is reached through the interface and what the largest zoom is (10; real-size zoom can exceed it only on a screen reporting over 360 logical pixels an inch with the calibration at its limit of 2). Page counts added for zoom 1, fit-width and 10. Severity lowered from medium to low: it takes 2,000 pages at the largest zoom, or 4,700 and more at the opening zoom on a large screen; zooming out is the way round, and nothing is lost. If the owner counts the 5,421-page stress file as supported use, this is medium: that file loses its last pages at an everyday zoom.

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
- **Verification**: read `PenTool::move` and `finishStrokePart` (as quoted; `QRect::normalized()` does give up a pixel on each side when it swaps, and the pressure factor goes up to `m_maxWidthMultiplier = 1.25`); rebuilt and re-ran both functions at scale 1, where the comparison with `update()` is sound: 2,874 and 2,249 pixels, as claimed. Case (a) needs a thick pen, a high zoom and full pressure together, case (c) is the difference between the look segment by segment and the final look, which every stroke goes through at pen-up anyway; both heal at pen-up. Low kept.

### F-056 · low · Canvas and drawing · A pen event costs more the longer the stroke already is: ten times ADR 0042's figure after 8,000 points

- **Where**: `src/core/model/stroke.cpp:123-140` (`Stroke::paint` with `last == true`), called from `src/app/canvas/pagerenderer.cpp:726` for every pen move
- **Status**: proven (test)
- **What is wrong**: to draw the newest segment, `Stroke::paint` loops over all segments of the stroke, and for each one sets the pen's width, sets the pen on the painter (the painter shares the `QPen`, so `setWidthF` detaches and allocates) and, even for a solid line, computes a `QLineF` length for the dash offset. Only the last iteration draws. The cost of a pen event is linear in the points the stroke has, a whole stroke quadratic.
- **How it fails**: measured on an optimized build: the first 800 moves of a stroke cost 0.012 ms each, moves 7,200 to 8,000 cost 0.108 ms each; in a 2,000-move stroke 0.006 ms at the start and 0.034 ms at the end. A long unbroken stroke (shading, a long underline with a 266 Hz pen: 8,000 points in 30 s) pays ten times ADR 0042's figure per event by its end. Still far below a frame, so nobody sees it today; it is the kind of per-event work the owner asked to have flagged, and it grows without bound with the stroke.
- **Evidence**: `review/evidence/F-056/README.md`; the test is `review/evidence/F-054/tst_penpathcost.cpp`, function `penEventCostDoesNotGrowWithTheStroke`.
- **Why it happens**: `for (int j = 1; j < points.length(); ++j) { ... pen.setWidthF(tmpPenWidth); painter.setPen(pen); if (last == false) { drawLine } else if (last == true && j == points.length() - 1) { drawLine } if (tmpPenWidth != 0) dashOffset += 1.0 / tmpPenWidth * QLineF(...).length(); }`.
- **Suggested fix**: for `last`, start the loop at the last segment when the pattern is solid; for a dashed pattern keep the running dash offset in the caller (the pen tool) or in the stroke being drawn, so that it is not summed again from the start at each event.
- **Test to add**: the evidence function in `tst_drawing` (cost of the last tenth of an 8,000-move stroke below three times the first tenth), or a count of `QPainter::setPen` calls through a recording paint device.
- **Related**: ADR 0042 (table row "One pen event 0.009-0.022 ms"; its sentence "a pen event costs 0.01-0.02 ms whatever the page holds" is about the page and stays true; the stroke's own length is what it does not mention); F-054.
- **Format impact**: no
- **Verification**: read `Stroke::paint` (the loop sets the pen and sums the dash offset for every segment and draws only the last when `last` is true) and its only per-move caller `PageRenderer::paintStroke`; re-ran the evidence function on the optimized build: 0.0135 ms a move for the first 800 moves, 0.109 ms for the last 800 of 8,000, FAIL as claimed. Title corrected (the ADR is not contradicted). No effect a user can see; kept as low because the owner asked for per-event work to be flagged.

### F-060 · low · Canvas and drawing · UBSan reports in three test programs: the canvas' event filter calls into its scroll area while the scroll area is being destroyed (the application itself does not reach it)

- **Where**: `src/app/canvas/widget.cpp:1495`, `:1499` (`Widget::eventFilter`), `:1552` (`Widget::viewEvent`); the fixture at `tests/tst_commands.cpp:143` (and the same in `tests/tst_drawing.cpp`)
- **Status**: proven (ASan)
- **What is wrong**: `Widget` filters the events of `m_scrollArea->viewport()` and, for every event, calls `m_scrollArea->viewport()` again to compare. When the scroll area is destroyed as a visible top-level window, `~QWidget` hides it, the hide sends events (`WindowDeactivate`, `Hide`) to the viewport, and the filter then makes a member call on an object whose `QAbstractScrollArea` part is already destroyed. That is undefined behaviour by the letter (in practice harmless: `viewport()` is not virtual and reads the d-pointer, which lives until `~QObject`).
- **How it fails**: only where the scroll area is a visible top-level window when it dies, which is what the tests' `Canvas` fixture does (`QScrollArea area;` by value, `area.show()`): the ASan+UBSan run prints the three reports in `tst_commands`, `tst_drawing` and `tst_commands_scaled`. Judged by reading and by test for the real window: `MainWindow` makes the scroll area its central widget (`mainwindow.cpp:150-151`), so it is never a top-level window; when the main window is hidden or closed the events reach the viewport while the scroll area is whole, and when the main window is destroyed its children are already hidden and get no such event. The evidence test shows no report for that ownership, closed first or destroyed while shown. Today the question does not even arise, as a closed `MainWindow` is never deleted (F-043). So: no user-visible effect; the cost is noise that hides real UBSan reports, and a trap for whoever embeds the canvas otherwise.
- **Evidence**: `review/evidence/F-060/` (`tst_canvasteardown.cpp`, README with the report and stack). `UBSAN_OPTIONS=print_stacktrace=1 build-asan/bin/tst_canvasteardown scrollAreaIsTheWindow` prints the reports; `... scrollAreaIsTheCentralWidget` prints none.
- **Why it happens**: `if (watched == m_scrollArea->viewport() && event->type() == QEvent::Paint)` (1495), `if (watched == m_scrollArea->viewport() && viewEvent(event))` (1499), `QWidget *viewport = m_scrollArea->viewport();` (1552). The canvas is a child of the viewport, so it is deleted only in `~QObject` of the viewport's parent chain, after `~QWidget` of the scroll area has hidden the window; `~Widget` does not take the filter off.
- **Suggested fix**: remember the viewport once (`QPointer<QWidget> m_viewport` set in the constructor) and compare `watched == m_viewport`; `viewEvent` can use `static_cast<QWidget *>(watched)`. Or make the tests' fixture own the scroll area as `MainWindow` does. Either removes the nine reports.
- **Test to add**: none new; the ASan+UBSan run of `tst_commands`, `tst_drawing` and `tst_commands_scaled` is the test (it should print no `runtime error`), best made a CI job with `-fno-sanitize-recover=undefined` once the reports are gone.
- **Related**: F-043 (area 03: closed windows are never deleted; if that is fixed with `WA_DeleteOnClose`, windows will be destroyed after `close()`, which the evidence test shows to be clean); area 12 (tests): **this finding belongs to the Tests area**, the application cannot reach it (see Verification); the main session may move it there.
- **Format impact**: no
- **Verification**: rebuilt the evidence with ASan+UBSan and re-ran it: `scrollAreaIsTheWindow` prints the three reports (`widget.cpp:1495:34`, `1499:34`, `1552:39`), `scrollAreaIsTheCentralWidget` (closed then deleted, and deleted while shown) prints none. Checked by reading that no ownership of the application reaches it: the scroll area is always `new QScrollArea(this)` of a `MainWindow` (`mainwindow.cpp:150`), also for New Window and Clone Window (`:2124`, `:2133`); a `MainWindow` is never deleted (F-043), a window closed during a gesture or a glide is only hidden, and at quit `~QApplication` destroys the windows' native parts without running any destructor, so the scroll area is whole whenever its viewport gets an event. In `~QWidget` (Qt 6.8.3 `qwidget.cpp:1505-1579`) the only events sent before the children are deleted go to a widget that is a visible window (`close()`), or come from `sendSyntheticEnterLeave` for a visible child; a `MainWindow` deleted while shown hides first, so its scroll area is no longer visible when its turn comes. One order would reach it and does not occur in the application: deleting the scroll area alone while its window stays shown with the pointer over the canvas. So it is test-only: low, and a matter for the tests' fixture (or the one-line change in `Widget`).

### F-062 · low · Canvas and drawing · Every pen, mouse and touch event asks the window system for the keyboard state

- **Where**: `src/app/canvas/widget.cpp:1099` (`Widget::handlePointer`)
- **Status**: unproven
- **What is wrong**: each pointer event, moves included, calls `qApp->queryKeyboardModifiers()`. Unlike `keyboardModifiers()`, which returns what Qt already knows, this asks the platform: on X11 (xcb) it is a request to the X server and a wait for its answer, per pen event, on the GUI thread, on the path ADR 0042 measures in hundredths of a millisecond.
- **How it fails**: nothing visible on a local, idle X server, and nothing at all on Windows and macOS. With a busy or remote X server (X over the network, a server busy drawing for another program) each pen event waits for a round trip, and a 266 Hz pen queues events behind it. The offscreen platform used for all measurements here answers at once, so ADR 0042's figures and mine do not contain this cost.
- **Evidence**: none. To prove it: on an X11 session, run the pen benchmark of `review/evidence/F-054/tst_penpathcost.cpp` with `QT_QPA_PLATFORM=xcb` (the review's rules allow offscreen only) and compare with the call replaced by `event.modifiers`; or count the X requests per pen move with `xtrace`/`strace -c`.
- **Why it happens**: `// Under Linux the keyboard modifiers are not reported to tablet events; this works everywhere.` followed by `const ToolEvent rawEvent{event.pos, pressure, qApp->queryKeyboardModifiers()};`. In Qt 6.8.3 `QGuiApplication::queryKeyboardModifiers()` goes to the platform's key mapper. On xcb that is `QXcbKeyboard::queryKeyboardModifiers()` (`qxcbkeyboard.cpp:387-393`), which calls `QXcbCursor::queryPointer`, whose first statement is `auto reply = Q_XCB_REPLY(xcb_query_pointer, c->xcb_connection(), root);` (`qxcbcursor.cpp:562`): one request to the X server and a wait for its reply, each call. On Windows it is four `GetKeyState` calls (`qwindowskeymapper.cpp:1323-1332`), which read the thread's own key state; on macOS `NSEvent.modifierFlags` (`qapplekeymapper.mm:358`). The comment is out of date: the xcb plugin fills a tablet event's modifiers from the XInput event itself (`keyboard()->translateModifiers(ev->mods.effective)`, `qxcbconnection_xi2.cpp:1597` and `:1676`). The Wayland plugin is in another Qt module whose sources are not on the review machine; from memory it answers from the state it already holds, which was not checked.
- **Suggested fix**: ask once at the press (and when a key event arrives while a gesture runs) and keep the answer for the moves, or use the event's own modifiers where the platform fills them and fall back to the query only at the press.
- **Test to add**: in `tst_input`, a pen stroke with Shift held in the synthetic events' modifiers behaves as today (whatever the tools do with Shift), so that the change is safe; the cost itself needs the benchmark on xcb.
- **Related**: ADR 0042 (pen path); area 07 (input); F-056.
- **Format impact**: no
- **Verification**: decided by reading Qt 6.8.3's platform plugins, lines above: a synchronous round trip to the X server for every pen, mouse and touch event on xcb, cheap on Windows and macOS, Wayland not checked (sources absent). Real on xcb, so kept; it stays `unproven` because the cost can only be measured on an X11 session, which the review's rules exclude. On a local X server a round trip is of the order of the pen event itself or a few times it, so low is right.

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
  and once for everything else. F-054 exists only because the drawing branch does it
  differently, and F-053 is worse for it. One function that paints a page with the event's clip,
  used by both, would remove F-054 (the raster engine clips per span, so the small repaint stays
  cheap); for F-053 that function must also put the page's picture on a whole device pixel
  (verifier: without that, Qt itself places a picture at a fractional position differently
  from one paint event to the next).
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

- **Area 06 (tools)**: F-055's rect is in `pentool.cpp`. The shape tools' several repaint rects
  a move (`shapetool.cpp:270-279`) are what brings out F-053 for them (verifier: the reviewer's
  note here, differences at scale 1.5 while a highlighter stroke, line, rectangle or ellipse is
  drawn, was followed up; it is existing writing landing a pixel off in the repainted rects, not
  the shape's own edge, and is now part of F-053). Both erasers and both selection tools: 0.
- **Area 02 (untrusted input)**: `Widget::setZoom` clamps with `std::clamp`, which lets NaN
  through: `zoomTo(NaN)` leaves `zoom()` NaN and the canvas 0 x 0 (tested). `fitWidthOf` divides
  the view's width by the page's width, so a page width of NaN from a file (F-018) gets there at
  `setDocument`. `PageLayout::canvasSize` sums heights in an `int` (overflow past 2^31, for
  F-006's sizes). A bound on a page picture's pixels in `PageRenderer` (F-059's fix) would also
  bound what F-006's page allocates on the canvas.
- **Area 03 (threads)**: F-043 (closed windows never deleted) seen from here too. If it is fixed
  with `WA_DeleteOnClose`, `Widget` will be destroyed after `close()`: F-060's test shows the
  event filter is clean for that order.
- **Area 12 (tests)**: (0) F-060 is yours: only the tests' `Canvas` fixture (a `QScrollArea` by
  value, shown as a window) reaches the UBSan reports; the application cannot (verified).
  (1) The three `tst_drawing` failures under ThreadSanitizer are limits of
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
  screen, and how strongly a 1-pixel step shows on a given panel was not judged by eye.
  F-062 could not be measured at all (it needs xcb); the verifier settled it by reading Qt's
  xcb, Windows and macOS plugins; the Wayland plugin's sources were not on the machine.
- **A change of display scale while running** (`QEvent::DevicePixelRatioChange`, a window moved
  between screens): read only. The handler asks for all pages again and returns early while the
  zoom settles; the offscreen platform has one screen of a fixed scale, so it was not exercised.
  (Verifier, by reading: `Widget::event`, `widget.cpp:1484`, calls `updateAllPageBuffers()`,
  whose `renderSettings()` carry the new ratio, so `PageRenderer::requestPages` drops the
  regions and draws every page in view again; until then both paint branches stretch the old
  picture; `ToolOverlay::fit` compares the ratio too. Nothing wrong seen. The selection's
  picture does not depend on the ratio at all, which is F-058.)
- **Out of memory** (null pixmaps and images, F-059's last part): from reading only, by the
  reviewer and again by the verifier (same conclusion: blank paper and no ink shown, no null
  picture dereferenced; see F-059's Verification).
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

## Dropped after verification

None. All nine findings were kept; see the note under the title for what changed.
