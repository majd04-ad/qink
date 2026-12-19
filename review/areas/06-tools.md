# Area 06: Tools

Status: DRAFT (unverified) - review in progress, findings are added as they are proven
Reviewer: a06
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

## Files read
- `src/app/canvas/tools/canvastool.h` (186), `pentool.h` (56), `pentool.cpp` (244), `highlightertool.h` (66),
  `highlightertool.cpp` (238), `shapetool.h` (71), `shapetool.cpp` (377), `shapegeometry.h` (34),
  `shapegeometry.cpp` (146), `erasertool.h` (44), `erasertool.cpp` (204), `selecttool.h` (81),
  `selecttool.cpp` (378), `texttool.h` (61), `texttool.cpp` (211), `handtool.cpp` (32),
  `tooloverlay.h` (61), `tooloverlay.cpp` (110): fully
- `src/app/canvas/widget.h` (608), `widget.cpp` (2585): fully
- `src/core/editing/editor.h` (94), `editor.cpp` (189), `commands.h` (274), `commands.cpp` (543): fully
- `src/core/model/stroke.h` (57), `stroke.cpp` (495), `selection.h` (95), `selection.cpp` (329), `page.h` (143),
  `page.cpp` (432), `text.h` (41), `text.cpp` (160), `src/core/geometry.h` (40), `geometry.cpp` (176): fully
- `tests/tst_commands.cpp`, `tests/tst_input.cpp`: only the fixtures (how a `Widget` is set up and driven)
- see "Not covered" for what was not read

## Findings

### F-044 · high · Tools · Select All or Paste pressed while a stroke is being drawn makes the page's ink vanish, and the next lasso throws it away

- **Where**: `src/app/canvas/widget.cpp:2211` (`selectAll`), `:2276` (`pasteSelection`), `:2388` (`deleteSlot`), `:1796`
  (`letGoSelection`); `src/app/canvas/tools/pentool.cpp:175`; `src/app/canvas/tools/selecttool.cpp:33`
- **Status**: proven (test)
- **What is wrong**: The edit actions Select All, Paste, Paste Image/Text, Cut and Delete act at once whatever the
  canvas is doing. When one arrives while a gesture is under way (pen or mouse down), the gesture's end overwrites
  the canvas state, and the canvas and the editor disagree about whether a selection exists. Elements held by a
  selection the canvas no longer knows of are not painted, cannot be grabbed, and are destroyed by the next press
  of a select tool.
- **How it fails**: Two strokes on a page. Start a third stroke and press Ctrl+A before lifting the pen. At pen-up
  everything on the page but the new stroke disappears (state IDLE, the editor's selection holds the two strokes).
  Now choose Select and drag on empty paper: the two strokes are gone from the page and from the selection; Save
  writes one stroke instead of three. Only Undo, twice, brings them back, and nothing tells the user so. With
  Ctrl+V instead, the pasted copy ends up in the same unseen selection. With Delete during a drag of the selection
  the canvas stays SELECTED with nothing selected and gets an extra empty undo step.
- **Evidence**: `review/evidence/F-044/` (`tst_f044.cpp`, `observed.log`): `selectAllWhileDrawing` ends with 1 element
  on the page and in the snapshot instead of 3; `pasteWhileDrawing` and `deleteWhileMovingSelection` show the other two.
- **Why it happens**: `Widget::selectAll()` only refuses while TEXTING, `pasteSelection()` likewise, `deleteSlot()`
  and `cut()` check nothing; `MainWindow` connects the actions straight to them (`mainwindow.cpp:423`, `:435`, `:455`).
  The command lifts the elements and `selectionShown(true)` sets SELECTED, but the gesture is still the pen's, whose
  `release()` ends with `m_host.setCurrentState(CanvasState::IDLE)`. `letGoSelection()` and `paintEvent()` go by the
  canvas state, `snapshot()` by `m_editor.isSelectionShown()`. `SelectTool::press()` then does
  `m_host.editor().selection() = newSelection;` over the selection that still holds the elements.
  `Widget::undo()`/`redo()` already refuse outside IDLE and SELECTED; these actions have no such guard (and the
  erasers and the hand keep the state IDLE during their gestures, so a state check alone is not enough).
- **Suggested fix**: One guard for every edit action that makes, replaces or removes the selection: while
  `m_gestureTool` is set, either end the gesture first (`endGesture()`, as `setCurrentTool()` and `finishEditing()`
  do) or ignore the action. Independently, make `SelectTool::press()` let go of a shown selection
  (`editor.releaseSelection()`) instead of assigning over it, and let `letGoSelection()` go by
  `m_editor.isSelectionShown()`, so that the two can never disagree silently.
- **Test to add**: `tst_commands`: the three functions of `tst_f044.cpp` (Select All, Paste, Delete during a
  gesture): afterwards the page has every element, and `currentState() == SELECTED` exactly when
  `editor().isSelectionShown()`.
- **Related**: ADR 0011 (editing model), ADR 0014 (canvas tools); F-045.
- **Format impact**: no

### F-045 · medium · Tools · With something selected, writing at the same place of another page drags the selection onto that page

- **Where**: `src/app/canvas/tools/selecttool.cpp:110` (`grabZoneAt`), `:246` (`moveTo`); `src/app/canvas/widget.cpp:1213`
- **Status**: proven (test)
- **What is wrong**: Whether a press grabs the shown selection is decided from the pen's position on the page under
  the pen, compared with the selection's box on the selection's own page. A press on any other page at the same
  page position counts as a press on the selection.
- **How it fails**: Select a line near the top of page 1, scroll to page 2 and start writing near its top with the
  pen tool. Instead of letting go of the selection and drawing, the pen grabs the selection: it leaves page 1 and
  follows the pen on page 2, and no stroke is drawn. The user sees ink from the page before appear under the pen.
- **Evidence**: `review/evidence/F-045/` (`tst_f045.cpp`): after the stroke on page 1 the selection is still shown,
  on page 1, moved by (30, 30); page 0 holds no element.
- **Why it happens**: `grabZoneAt()`: `const QPointF pagePos = layout.toPage(mousePos, layout.pageAt(mousePos.y()));
  return m_host.editor().selection().grabZone(pagePos, m_host.zoom());` never compares `layout.pageAt(...)` with
  `selection().pageNum()`. `moveTo()` then pushes `TransformSelectionCommand(&editor, pageNum /* under the pen */, ...)`,
  which moves the selection to that page.
- **Suggested fix**: In `grabZoneAt()` map the pen position onto the selection's page
  (`layout.toPage(mousePos, selection.pageNum())`), as `press()` already does for rotate and resize; the move zone
  then lies where the selection is painted, on every page, and a press elsewhere lets the selection go.
- **Test to add**: `tst_commands` (or `tst_input`): the function in `tst_f045.cpp`: a press on page 1 at the page
  position of a selection on page 0 lets the selection go on page 0 and draws on page 1.
- **Related**: F-044; ADR 0014.
- **Format impact**: no

### F-046 · medium · Tools · A tap with a shape tool leaves an invisible or speck-sized element and an undo step

- **Where**: `src/app/canvas/tools/shapetool.cpp:335` (`release`), `:95` (`press`)
- **Status**: proven (test)
- **What is wrong**: Pen down and up in one place with any dragged shape (line, arrows, rectangle, square,
  ellipse, circle, triangles, axes) adds a stroke whose 2 to 101 points are all the same point. The pen and the
  highlighter turn such a stroke into a dot (`Stroke::finalize()`); the shape tool adds it as it is.
- **How it fails**: Choose Line and tap the page (a pen bouncing, a palm, a tap meant for a button): nothing is
  seen, but the page has a new element, the document is "changed", and the next Undo seems to do nothing. With the
  other shapes a speck of about 2 x 2 pixels appears. The elements are saved, exported and selected by Select All
  (whose box then reaches to them).
- **Evidence**: `review/evidence/F-046/` (`tst_f046.cpp`): all ten shapes: 1 element with extent 0 x 0, 1 undo step;
  the line paints 0 pixels.
- **Why it happens**: `ShapeTool::release()` always does `updateStroke(event.pos, ...)` and
  `undoStack().push(new AddElementCommand(..., m_stroke.clone()))`; there is no check that the shape has any size.
  A filled shape (`fill >= 0`) of no size is added the same way.
- **Suggested fix**: In `release()`, when the shape's points span less than a small distance (for example less
  than the pen's width, or the 1 point `Stroke::finalize()` uses), add nothing: clear the overlay and go back to
  IDLE. (Turning it into a dot, as the pen does, is the other option; a "line" that is a dot is rarely wanted.)
- **Test to add**: `tst_shapes` or `tst_commands`: `shapeTap` of `tst_f046.cpp`, for every shape: no element, no undo step.
- **Related**: ADR 0023 (shapes menu), ADR 0024 (fill and line ends).
- **Format impact**: no

### F-047 · medium · Tools · Dots from a light pen tap (i-dots, full stops) leave a ghost after undo and are cut by redraws next to them

- **Where**: `src/core/model/stroke.cpp:26` (dot painted), `:459` (`boundingRect`), `:483` (`finalize`);
  `src/core/model/page.cpp:140`
- **Status**: proven (test)
- **What is wrong**: A stroke too short to see becomes a one-point dot that is painted as wide as the pen
  (`penWidth / 2` radius, whatever its pressure), but its bounding box is padded by `pressure * penWidth`. With a
  pressure factor below 0.5 (raw tablet pressure below 0.4, which is what a quick tap starts with) the box is
  smaller than the dot. Everything that goes by the box (the dirty region of an edit, the elements drawn into a
  redrawn region) then misses part of the dot.
- **How it fails**: (1) Tap a dot lightly and undo it: its middle is wiped, a ring of it stays on the page until the
  page is drawn again whole. (2) With a light dot on the page, draw a stroke through its rim and undo that stroke
  (or erase or move anything beside the dot): the part of the dot inside the redrawn region disappears from the
  screen although the dot is still in the document. In both cases what the screen shows is not what is saved.
- **Evidence**: `review/evidence/F-047/` (`tst_f047.cpp`): pen width 8, pressure factor 0.125: drawn radius 4,
  `boundingRect()` 2 x 2; both symptoms fail their checks on the page picture.
- **Why it happens**: `Stroke::paint()`: `qreal pad = penWidth * zoom / 2; ... drawEllipse(pointRect.adjusted(-pad, ...))`;
  `Stroke::boundingRect()`: `qreal pad = maxPressure * penWidth;`; `finalize()` keeps `pressures.at(0)`, the first
  and lightest sample. `Page::paint()` draws only elements with `QInk::boxesMeet(m_bounds[i], region)`.
- **Suggested fix**: Make the two agree: for a one-point stroke pad the box by at least `penWidth / 2` (or draw the
  dot with `pressure * penWidth`, which changes how existing dots look, so the box is the safer side). Setting the
  dot's pressure to 1 in `finalize()` also does it for new dots, but files already hold light dots.
- **Test to add**: `tst_model`: for a one-point stroke of any pressure, `boundingRect()` contains the disc
  `paint()` draws; `tst_drawing` or `tst_commands`: the two functions of `tst_f047.cpp`.
- **Related**: ADR 0018 (pressure switch), ADR 0042 (drawing without waiting: regions drawn again on threads).
- **Format impact**: no

## Format freeze candidates
(to come)

## Design notes
(to come)

## Notes for other areas
(to come)

## Not covered
(to come)
