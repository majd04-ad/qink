# Area 06: Tools

Status: VERIFIED
Reviewer: a06
Verifier: v06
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
- see "Not covered" for what was not read, and for what the verifier read afterwards (the ruler, `handtool.h`,
  the Snap to Grid code)

## Findings

### F-044 · high · Tools · Select All or Paste pressed while the pen is down makes the page's ink vanish, and the next lasso (or Select All) throws it away

- **Where**: `src/app/canvas/widget.cpp:2211` (`selectAll`), `:2276` (`pasteSelection`), `:2330` (`pasteSelectionAt`),
  `:2525` (`dropEvent`), `:1796` (`letGoSelection`), `:814` (`snapshot`); `src/app/canvas/tools/pentool.cpp:175`;
  `src/app/canvas/tools/selecttool.cpp:33` and `:95`; `src/core/editing/commands.cpp:141`
- **Status**: proven (test)
- **What is wrong**: Select All, Paste, Paste Image and Paste Text act at once whatever the canvas is doing. When one
  arrives while a gesture is under way (pen or mouse button down), the gesture's end overwrites the canvas state, and
  the canvas and the editor disagree about whether a selection exists. Elements held by a selection the canvas does
  not know of are not painted, cannot be grabbed, and are dropped from the document by the next press of a select
  tool or the next Select All.
- **How it fails**: All through the real shortcuts on a real main window, pen held down:
  1. Two strokes on a page. Start a third and press Ctrl+A before lifting the pen. At pen-up the two earlier strokes
     disappear (canvas IDLE, the editor's selection holds them). Save at this moment still writes all three, so the
     ink is hidden, not yet lost. Now use Select (a lasso, a tap or a rectangle anywhere) or press Ctrl+A again: the
     two strokes leave the document, and Save writes 1 element instead of 3. Only Undo brings them back (twice; four
     times after the second Ctrl+A), and nothing tells the user so; once the file is saved and the window closed
     they are gone.
  2. With the Select tool, start a lasso and press Ctrl+A before lifting the pen (a natural change of mind): at pen-up
     the page is empty on the screen; lasso again where the ink was, and Save writes 0 elements. One Undo brings them back.
  3. Drag a selection and press Ctrl+A while dragging, with other ink on the page: the elements being dragged are
     dropped at once (the new selection is assigned over them); Save writes the page without them.
  4. Ctrl+V, or a tap on the toolbar's Paste button, while the pen draws: the pasted copy ends in the unseen selection.
  5. With the unseen selection on the last page, delete that page: the next Save or recovery copy throws
     `std::out_of_range` out of `Widget::snapshot()` (`PageList::edit` uses `at()`); nothing catches it, so the
     application ends, with the work since the last save or recovery copy.
  The shortcut reaches the action because Select All is always enabled and Paste is enabled whenever the clipboard
  has something; Qt delivers key shortcuts while a pointer button is held. Delete and Cut do **not** arrive this way:
  `MainWindow::updateEditActions` (`mainwindow.cpp:2100`) disables them whenever the canvas is not SELECTED, so
  `Widget::deleteSlot()` and `cut()`, which check nothing themselves, are only a latent hole.
- **Evidence**: `review/evidence/F-044/`. `tst_f044_mainwindow.cpp` (`observed-mainwindow.log`) drives a `MainWindow`
  with tablet events and key events and shows cases 1 to 5 (10 of its 15 functions fail; the Delete case passes).
  `tst_f044.cpp` (`observed.log`) is the reviewer's first proof, calling the `Widget` slots directly.
- **Why it happens**: `Widget::selectAll()` only refuses while TEXTING, `pasteSelection()` likewise; `MainWindow`
  connects the actions straight to them (`mainwindow.cpp:423`, `:435`). The command lifts the elements and
  `selectionShown(true)` sets SELECTED, but the gesture is still the pen's, whose `release()` ends with
  `m_host.setCurrentState(CanvasState::IDLE)` (the select tool's `release()` does the same when its lasso finds
  nothing, which is always the case once Select All has lifted everything). `letGoSelection()` and `paintEvent()` go
  by the canvas state, `snapshot()` by `m_editor.isSelectionShown()`. `SelectTool::press()` then does
  `m_host.editor().selection() = newSelection;`, and `CreateSelectionCommand::redo()` does
  `m_editor->selection() = m_selection;`, over the selection that still holds the elements.
  `Widget::undo()`/`redo()` already refuse outside IDLE and SELECTED; these actions have no such guard (and the
  erasers and the hand keep the state IDLE during their gestures, so a state check alone is not enough).
- **Suggested fix**: End the gesture before the action, as `setCurrentTool()` and `finishEditing()` already do
  (`endGesture()`; its comment: "a shortcut pressed while drawing, or a pen release the system never delivered"):
  in `selectAll()`, `pasteSelection()`, `pasteSelectionAt()`, `dropEvent()`, and for safety `cut()` and
  `deleteSlot()`. Ending is better than refusing: when a pen release was lost (the case the code already plans for
  on Wayland) a refused Ctrl+A would do nothing until the next press. For the erasers this also closes their undo
  macro before the selection command is pushed into it. Independently, close the hole from the other side: make
  `SelectTool::press()` and `CreateSelectionCommand::redo()` never assign over a shown selection (let it go first,
  `editor.releaseSelection()`), let `letGoSelection()` go by `m_editor.isSelectionShown()`, and let `snapshot()`
  check the selection's page number, so that the two states can never disagree silently or throw.
  Actions checked for the same hole and found closed: Undo and Redo (refused outside IDLE and SELECTED; during an
  eraser gesture `QUndoStack` refuses while the eraser's macro is open); adding, removing, moving and duplicating
  pages, page settings, opening a file and saving (`finishEditing()` first); choosing a tool (`endGesture()`); pen
  buttons (ignored during a gesture, `widget.cpp:1121`); Copy, To the Back, Rotate and the pen colour, width and font
  of a selection (need SELECTED). Zoom during a gesture is F-064.
- **Test to add**: `tst_input` (it has the `MainWindow` fixture): the functions of `tst_f044_mainwindow.cpp`: after
  each sequence Save writes every element drawn, and `currentState() == SELECTED` exactly when
  `editor().isSelectionShown()`.
- **Related**: ADR 0011 (editing model), ADR 0014 (canvas tools); F-045, F-064.
- **Format impact**: no
- **Verification**: Code read at every line named; reviewer's test rebuilt and re-run on the plain build (fails as
  described). Because it called `Widget` slots directly, the verifier wrote `tst_f044_mainwindow.cpp`: the real
  Ctrl+A / Ctrl+V key events and a toolbar click on a real `MainWindow` with the tablet pen down reproduce it, and
  showed three things the draft did not have (Ctrl+A during a lasso or a drag; the uncaught exception once the page
  is removed) and two it had wrong (Delete and Cut are disabled during a drag, so that part is unreachable; Save
  straight after pen-up still writes the ink, the loss comes with the next select press or Select All). Kept at
  high: silent loss that Save makes permanent, in a sequence that needs a shortcut pressed while a button is held,
  which is unusual but realistic (most of all the change of mind during a lasso); Undo restores it while the window is open.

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
  on page 1, moved by (30, 30); page 0 holds no element. `tst_f045_pen.cpp` (`observed-pen.log`): the same with
  pen strokes, a lasso and the scroll bar only.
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
- **Verification**: Code read: `grabZoneAt()` (`selecttool.cpp:110`) maps the pen onto the page under it and never compares that page with `selection().pageNum()`, and `handlePress` (`widget.cpp:1213`) trusts it; dragging a selection to another page is a feature, so `moveTo()` then moves it there. Reviewer's test re-run on the plain build (fails as described); it pushed commands directly and used the mouse, so the verifier added `tst_f045_pen.cpp`: pen strokes, a lasso, the scroll bar and a pen stroke on page 2 (tablet events with proximity and pressure) give the same result: the ink of page 1 is on page 2 and no stroke is drawn. Kept at medium: visible, one Undo puts it back.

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
  `boundingRect()` 2 x 2; both symptoms fail their checks on the page picture. `tst_f047_tap.cpp`
  (`observed-tap.log`): a tap as a tablet sends it, at the toolbar's pen widths and 100 to 400 %.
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
- **Verification**: Code read: `Stroke::paint` draws a one-point stroke with radius `penWidth / 2`, `boundingRect()` pads by `maxPressure * penWidth`, `finalize()` keeps the first pressure, `Page::paint` and the dirty regions go by the box. Test re-run on the plain build: both functions fail as described. Its tap was a press at 0.1 and a release with a pen of width 8; the verifier added `tst_f047_tap.cpp`, a tap as a tablet sends it (proximity, press at 0.15, moves up to 0.6, release) at the toolbar's widths: the ghost shows with the Medium pen from 200 % and with the Thick pen at 100 %. With pressure switched off (ADR 0018) the factor is 1 and nothing is wrong. Kept at medium: the screen shows ink that is not in the document (or hides ink that is) until the page is drawn again.

### F-050 · medium · Tools · The eraser erases far beyond its cursor when zoomed in, and next to nothing when zoomed out

- **Where**: `src/app/canvas/tools/erasertool.cpp:77`
- **Status**: proven (test)
- **What is wrong**: The eraser's square is sized in page units as `10 * zoom * devicePixelRatio`. The page is then
  shown scaled by the zoom again, so on the screen the eraser's reach goes with the square of the zoom, and with
  the display scale, while its cursor is a fixed 32 x 32 picture.
- **How it fails**: At 400% a tap of the eraser removes (or cuts) every stroke within 79 logical pixels of the pen,
  five times the cursor's half-width: ink the user never touched disappears around the pen. At 200% it is 19 px.
  At 50% it is 1 px and at 25% 0 px: the eraser only works where the pen's middle crosses a stroke's centre line.
  On a 125% display the same taps reach a quarter further (99 px at 400%). Both erasers and the pen's eraser end
  are affected.
- **Evidence**: `review/evidence/F-050/` (`tst_f050.cpp`, `observed.log`, `observed-scale-1.25.log`).
- **Why it happens**: `qreal eraserWidth = 10 * m_host.zoom() * m_host.renderSettings().devicePixelRatio;` and then
  `pagePos + QPointF(-eraserWidth, -eraserWidth) / 2.0` etc.: `pagePos` is in page units (canvas position divided
  by the zoom), so a size meant in screen pixels would have to be divided by the zoom, not multiplied; the display
  scale has no place in logical coordinates at all (CLAUDE.md section 5: geometry in logical coordinates).
- **Suggested fix**: Decide the size on the screen (for example the cursor's: about 10 to 16 logical pixels across)
  and use `size / m_host.zoom()` in page units, without the device pixel ratio. If a size on the page is wanted
  instead (as the comment's "10 points" suggests), use a constant in page units and draw the cursor to match.
- **Test to add**: `tst_commands` or `tst_input`: `eraserReach` of `tst_f050.cpp` at several zooms (and in the
  `_scaled` runs): the reach stays within the cursor.
- **Related**: CLAUDE.md section 5 (fractional HiDPI); ADR 0014.
- **Format impact**: no
- **Verification**: Code read: `pagePos` is in page units and the square is `10 * zoom * devicePixelRatio` page units, so the reach on the screen is `5 * zoom^2 * dpr` pixels; test re-run on the plain build as well as ASan: 0, 1, 4, 19 and 79 px at 25 to 400 %, as claimed (its presses are plain mouse clicks with the Stroke Eraser). Not a decision: no ADR speaks of the eraser's size, the manual says the eraser erases "the parts of strokes it touches", and the only statement is the code comment at `erasertool.cpp:76` ("10 points at zoom 1 and 100%, growing with the zoom and the display scale"), which describes the formula; the cursor is a fixed 32 px picture. Kept at medium (ink the pen never touched is erased when zoomed in; visible and undoable).

### F-051 · medium · Tools · The word an input method is still composing is lost when the pen ends the text

- **Where**: `src/app/canvas/tools/texttool.cpp:140` (`finish`)
- **Status**: proven (test)
- **What is wrong**: `TextTool::finish()` reads the editor's text and adds it to the page before the editor is
  hidden. Text an input method is still composing (the underlined word of an on-screen keyboard with suggestions,
  or of a Chinese, Japanese or Korean input method) is not part of `toPlainText()` until it is committed, and
  nothing commits it before the text is read.
- **How it fails**: With the Text tool, type with an on-screen keyboard that composes words (ADR 0022 is about
  just these keyboards) and, without pressing space, lift the pen elsewhere on the page to finish. The last word is
  missing from the text on the page. On most platforms Qt commits the composing text when the editor loses the
  focus; here that happens in `m_edit->hide()`, after the element was added, so the word lands in the hidden editor.
- **Evidence**: `review/evidence/F-051/` (`tst_f051.cpp`): "hello " typed, "world" composing (a `QInputMethodEvent`
  with a preedit string, standing in for an input method, which the offscreen platform lacks): the page gets
  "hello ". Not tried with a real input method: say so if one behaves differently.
- **Why it happens**: `m_text.m_text = m_edit->toPlainText(); if (m_text.m_text.size() != 0) { ... push(addElem) }`
  comes first, `m_edit->hide(); QGuiApplication::inputMethod()->hide();` after. The same holds for
  `openText()`, from which a recovery copy takes the text being written.
- **Suggested fix**: At the start of `finish()`, if the editor has the focus, call
  `QGuiApplication::inputMethod()->commit()` and then read the text. (For `openText()` the composing text can be
  left out: it is not typed yet.)
- **Test to add**: `tst_commands`: `composedTextAtFinish` of `tst_f051.cpp`, with a test input context if the
  preedit event alone cannot be committed.
- **Related**: ADR 0022 (on-screen keyboard and finger taps), ADR 0032 (the text being typed is in the recovery copy).
- **Format impact**: no
- **Verification**: Code read: `TextTool::finish()` (`texttool.cpp:136-156`) reads `m_edit->toPlainText()` and pushes the element before `m_edit->hide()`, and nothing in QInk calls `QInputMethod::commit()` (grep: only `show()` and `hide()`). The canvas has no focus policy and accepts tablet events, so the pen's press elsewhere does not take the focus from the editor first; the focus leaves it only in `hide()`, which is where Qt commits a composing text on real platforms (`QApplicationPrivate::setFocusWidget` calls `QInputMethod::commit()`), after the text was read; the next `startNew()` then empties the editor with `setPlainText("")`. So QInk's own path discards the word, on every way a text ends (pen or finger elsewhere, tool chosen, Save). Test re-run on the plain build as well as ASan (fails as described). The proof stands in for an input method with a `QInputMethodEvent`, as the offscreen platform has none: no real input method was run by reviewer or verifier, and which keyboards compose Latin words differs by platform (CJK input methods and macOS accent composing always do). Kept at medium with that reservation.

### F-046 · low · Tools · A tap with a shape tool leaves an invisible or speck-sized element and an undo step

- **Where**: `src/app/canvas/tools/shapetool.cpp:335` (`release`), `:95` (`press`)
- **Status**: proven (test)
- **What is wrong**: Pen down and up in one place with any dragged shape (line, arrows, rectangle, square,
  ellipse, circle, triangles, axes) adds a stroke whose 2 to 101 points are all the same point. The pen and the
  highlighter turn such a stroke into a dot (`Stroke::finalize()`); the shape tool adds it as it is.
- **How it fails**: Choose Line and tap the page (a pen bouncing, a palm, a tap meant for a button): nothing is
  seen, but the page has a new element, the document is "changed", and the next Undo seems to do nothing. With the
  other shapes a speck of about 2 x 2 pixels appears. The elements are saved, exported and selected by Select All
  (whose box then reaches to them). The saved files open again, in `.qink` and in `.xopp`: nothing is lost or
  made unreadable.
- **Evidence**: `review/evidence/F-046/` (`tst_f046.cpp`): all ten shapes: 1 element with extent 0 x 0, 1 undo step;
  the line paints 0 pixels. `tst_f046_files.cpp` (passes): what the tapped shapes become in a file.
- **Why it happens**: `ShapeTool::release()` always does `updateStroke(event.pos, ...)` and
  `undoStack().push(new AddElementCommand(..., m_stroke.clone()))`; there is no check that the shape has any size.
  A filled shape (`fill >= 0`) of no size is added the same way.
- **Suggested fix**: In `release()`, when the shape's points span less than a small distance (for example less
  than the pen's width, or the 1 point `Stroke::finalize()` uses), add nothing: clear the overlay and go back to
  IDLE. (Turning it into a dot, as the pen does, is the other option; a "line" that is a dot is rarely wanted.)
- **Test to add**: `tst_shapes` or `tst_commands`: `shapeTap` of `tst_f046.cpp`, for every shape: no element, no undo step.
- **Related**: ADR 0023 (shapes menu), ADR 0024 (fill and line ends).
- **Format impact**: no
- **Verification**: Code read (`ShapeTool::release` adds the stroke without any size check); reviewer's test re-run on the plain build: all ten shapes fail as described. Because of F-005 the verifier also saved the tapped shapes (`tst_f046_files.cpp`, added to the evidence): each is written to `.qink` and `.xopp` and read back whole, with and without fill, and the eraser neither crashes on nor splits such a stroke (read: `QLineF::intersects` gives no intersection for a segment of no length). Severity lowered from medium to low: nothing is lost or made unreadable, the mark is no larger than a pen dot, and Undo removes it.

### F-052 · low · Tools · A text of only spaces or line breaks is added as an element nobody can see

- **Where**: `src/app/canvas/tools/texttool.cpp:142`
- **Status**: proven (test)
- **What is wrong**: `finish()` adds the text unless it has no characters at all. A text of spaces, tabs or line
  breaks is added: it paints nothing, its box is 0 wide, and it is one undo step that marks the document changed.
- **How it fails**: Open the text editor, press Return or space by mistake, tap elsewhere. Nothing shows, but the
  page has a text element; Undo then seems to do nothing, and Select All's box reaches to the unseen text.
- **Evidence**: `review/evidence/F-052/` (`tst_f052.cpp`): element `"  \n"` with box `QRectF(200,195.5 0x21.48)`.
- **Why it happens**: `if (m_text.m_text.size() != 0) { auto addElem = new AddElementCommand(...); ... }`.
- **Suggested fix**: Add the text only when `!m_text.m_text.trimmed().isEmpty()`; when an existing text was edited
  down to white space, treat it as emptied (removed), as an empty one is today.
- **Test to add**: `tst_commands`: `whitespaceText` of `tst_f052.cpp`.
- **Related**: F-008 (what the editor lets into a text), F-035, F-046 (the same kind of unseen element).
- **Format impact**: no
- **Verification**: Code read (`texttool.cpp:142` tests `size() != 0` only); test re-run on the plain build as well as ASan: fails as described (element `"  \n"`, box 0 wide, one undo step). Saved and read back by the verifier in `.qink` and `.xopp` (`review/evidence/F-046/tst_f046_files.cpp`, `whitespaceTextFile`): both files open and give the text back, so it stays low.

### F-063 · low · Tools · A lasso round a full page stops the window when the pen is lifted, and dragging a large selection costs more the more ink it holds

- **Where**: `src/app/canvas/tools/selecttool.cpp:95-97` (release), `src/core/editing/commands.cpp:120` and `:195`,
  `src/core/model/page.cpp:313-331` (`getElements`), `src/core/model/stroke.cpp:417-440` (`containedInPolygon`)
- **Status**: proven (test)
- **What is wrong**: Lifting the pen after a lasso searches the page twice, and each search tests every point of
  every stroke against every point of the lasso. Each pen move of a drag then copies the whole selection and maps
  every point of it. Both grow with the ink selected, where a move handler should cost the same whatever is selected.
- **How it fails**: On a page of 2,000 strokes (a full page of handwriting), a lasso of 800 points round the page
  stops the window for 0.5 s when the pen is lifted, and for 0.9 s with 4,000 strokes (optimized build; 2.2 s and
  5.1 s in the Debug build). A pen move of the drag costs 0.14 ms with 500 strokes selected and 1.5 ms with 4,000;
  letting go takes 0.26 s. Nothing is lost: the window stands still, and the selection trails the pen.
- **Evidence**: `review/evidence/F-063/` (`tst_f063.cpp`, the table in `README.md`, `observed-optimized.log`,
  `observed.log`). The times are from a 4-core machine that other work was sharing.
- **Why it happens**: `SelectTool::release` asks `pages[m_pageNum].getElements(polygon).empty()` (which clones every
  element found, to throw the list away), then `CreateSelectionCommand` runs `getElements(m_selectionPolygon)` again
  and clones each element once more into the selection. `Stroke::containedInPolygon` calls
  `selectionPolygon.containsPoint(points.at(j), Qt::OddEvenFill)` for each point: 800 edges for each of 160,000
  points here, 391 ms for one search. For the drag, `TransformSelectionCommand`'s constructor has
  `selection = editor->selection();` (a copy of every element) for each pen move, and `redo()` maps every point.
- **Suggested fix**: Search once (give the command the elements found, or ask the page only whether any element is
  inside). In `containedInPolygon`, take a stroke whose box lies inside a box that the lasso contains without testing
  its points, and thin the lasso (it has a point every pixel or less) before the search. For the drag, move the
  picture while the pen is down and push one command at pen-up, which is also what F-034 needs.
- **Test to add**: `tst_commands`: count the calls instead of the time, so that the test is not flaky: one
  `getElements` for each lasso (a counter in a test page, or a test of `CreateSelectionCommand` taking the found
  elements), and one undo command, built once, for each drag.
- **Related**: F-034 (one command for each gesture), F-058 (the selection's picture), F-056 (the pen's own move
  cost), ADR 0042 (what a pen event may cost).
- **Format impact**: no
- **Verification**: Code read: `SelectTool::release` (`selecttool.cpp:95-97`) searches the page with `getElements(...).empty()` and `CreateSelectionCommand`'s constructor (`commands.cpp:120`) searches it again; `TransformSelectionCommand`'s constructor (`commands.cpp:195`) copies the selection for each pen move. Test rebuilt against an optimized build (GCC RelWithDebInfo) and re-run: pen-up 122, 494 and 938 ms for 500, 2,000 and 4,000 strokes, a pen move of the drag 0.14, 0.80 and 1.67 ms: the README's numbers within a few percent. The lasso of 800 points and 2,000 strokes of 40 points are what a pen at 133 to 200 Hz and a full page of handwriting give. Kept at low: the window stands still, nothing is lost. The test's limits are times, so as a regression test it needs the call counts the finding proposes.

### F-064 · low · Tools · A zoom change during a shape drag moves the shape's start to a place the pen never was

- **Where**: `src/app/canvas/tools/shapetool.cpp:103` and `:200` (also `selecttool.cpp:35` and `:48`)
- **Status**: proven (test)
- **What is wrong**: The shape tools keep where the pen went down in canvas pixels and turn it into a page point
  again at every move, with the zoom of that moment. When the zoom changes while the pen is down, the start of the
  shape lands on another place of the paper. The pen and the highlighter handle a zoom during a stroke
  (`aboutToZoom()`); the shape tools and the rectangle select do not.
- **How it fails**: Start a rectangle at page point (200, 200) at 100 %, keep the button or pen down, zoom in one
  step (Ctrl + wheel, or the Zoom In shortcut), go on and lift. The rectangle starts at (166.7, 166.7): 47 points
  from where it was begun, and the far corner is under the pen. The preview jumps in the same way, so the user can
  see it and undo, but the shape that is stored is not the one that was begun.
- **Evidence**: `review/evidence/F-064/` (`tst_f064.cpp`): line, rectangle and ellipse all get the box
  `QRectF(166.667,166.667 83.3333x66.6667)` for a pen that went down at (200, 200).
- **Why it happens**: `press` has `m_firstMousePos = event.pos;` and every move has
  `const QPointF start = limitToPage(snapped(layout.toPage(m_firstMousePos, m_pageNum)));` with the layout of the
  new zoom. `Widget::setZoom` calls `m_gestureTool->aboutToZoom()`, which `ShapeTool` and `SelectTool` do not
  override. The rectangle select has the same two lines (read, not tested: there the selected region moves, and
  nothing in the document changes).
- **Suggested fix**: Keep the start as a page point (taken once in `press`, after `snapped` and `limitToPage`), and
  turn it into canvas pixels only for drawing. The same for the rectangle select.
- **Test to add**: `tst_input` or `tst_commands`: `zoomDuringShapeDrag` of `tst_f064.cpp`, with a row for the
  rectangle select.
- **Related**: F-046 (the other way a shape tool stores a shape that was not drawn). No ADR found that speaks of a
  zoom during a gesture; the comment in `Widget::setZoom` ("A tool at work goes on on the pictures it has") shows
  the case is meant to work.
- **Format impact**: no
- **Verification**: Code read: `ShapeTool::press` keeps `m_firstMousePos` in canvas pixels (`shapetool.cpp:103`) and `updateStroke` maps it with the layout of the moment (`:200`); `Widget::setZoom` (`widget.cpp:1892`) calls `aboutToZoom()`, which only the pen and the highlighter override, so a zoom during a gesture is a case the code means to handle. Test re-run on the plain build as well as ASan: line, rectangle and ellipse all start at (166.7, 166.7) instead of (200, 200). The test calls `Widget::zoomIn()`, the slot of the always enabled Zoom In action (its shortcut, or Ctrl + wheel, with the button held). Kept at low: needs a zoom with the pen down, the preview shows the jump, Undo removes the shape.

### F-067 · low · Tools · Snap to Grid snaps to 2.5 mm, not to the 5 mm the manual and ADR 0028 state, and no test covers it

- **Where**: `src/app/canvas/widget.cpp:1825-1831` (`pagePosToGrid`), `src/app/canvas/widget.h:579`;
  `docs/QInkDoc.md:103`; `docs/adr/0028-page-backgrounds.md:58-61`
- **Status**: proven (test)
- **What is wrong**: With Snap to Grid on, positions are rounded to half the grid width, 7.09 points or 2.5 mm. The
  manual says "Snap to Grid snaps to 5 mm whatever the paper" and that snapped points stay on the lines and dots of
  Graph and Dotted paper "to within 0.1 mm"; ADR 0028 says "Snap to Grid stays 5 mm whatever the paper"; the member's
  own comment says "what snap to grid snaps to, 5 mm". Half of the places a point can snap to lie in the middle
  between two lines of the paper. Nothing in `tests/` switches Snap to Grid on, so neither step is checked.
- **How it fails**: Graph paper, Snap to Grid on, Line tool: put the pen down 37 mm from the page's corner and lift
  it at 62 mm. The line runs from 37.5 mm to 62.5 mm, between the paper's lines, where the manual promises 35 or 40
  and 60 or 65. The same step applies to every shape's corners, a polygon's corners, how far a selection moves and
  is resized, and where a paste or a dropped picture lands.
- **Evidence**: `review/evidence/F-067/` (`tst_f067.cpp`, `observed.log`): a line and a polygon drawn with the pen:
  corners at 37.5, 62.5, 22.5, 47.5 and 52.5 mm; both functions fail their check for multiples of 5 mm.
- **Why it happens**: `pagePosOnGrid.setX(round(pagePos.x() / (m_gridWidth / 2.0)) * (m_gridWidth / 2.0));` with
  `m_gridWidth = 14.1732` (5 mm in points, `widget.cpp:175`). The half step is older than the papers of ADR 0028; the
  ADR and the manual describe the grid width, not the step.
- **Suggested fix**: Decide which is meant. If 5 mm: round to `m_gridWidth` (then snapped corners do lie on the
  paper's lines, as the manual says). If the half step is wanted (corners on lines and in the middle of squares):
  correct the manual's sentence, ADR 0028 and the comment in `widget.h` to 2.5 mm. Either way add the test.
- **Test to add**: `tst_commands` or `tst_shapes`: the two functions of `tst_f067.cpp` (with 5.0 or 2.5 as decided),
  and one for a selection moved with Snap to Grid on.
- **Related**: ADR 0028 (page backgrounds, "One grid"); the manual's Paper section. (found by verifier)
- **Format impact**: no
- **Verification**: Found and proven by the verifier (v06) on the plain build; second check by the main session, by reading: `Widget::pagePosToGrid` (`widget.cpp:1825-1831`) rounds to `m_gridWidth / 2.0`, `m_gridWidth` is 14.1732 pt (`widget.cpp:175`, commented "what snap to grid snaps to, 5 mm" in `widget.h:579`), so the step is 2.5 mm; the manual's Paper section and ADR 0028 both say 5 mm. Holds; low, since either the code or the two documents can be the one to change.

## Format freeze candidates
None seen in this area. The tools write nothing to a file themselves. What they leave in the document that a file then
carries for good is in the findings: shapes of no size (F-046), texts of white space (F-052), and dots whose
pressure is far below 1 (F-047). None of these needs a format change; a 1.0 that stops making them spares later
versions from having to clean them up when reading.

## Design notes
These are proposals, not findings.

- **One place should decide what an edit action does during a gesture.** `undo()` and `redo()` look at the canvas
  state, `selectAll()` and `pasteSelection()` only refuse while a text is open, `cut()` and `deleteSlot()` check
  nothing (F-044). A single gate in `Widget` ("end the gesture first" or "not now") for every action that changes
  the document or the selection would close the whole class, and new actions would get it for free.
- **"Is a selection shown" is kept twice**: the canvas state `SELECTED` and `Editor::isSelectionShown()`.
  `letGoSelection()` and `paintEvent()` go by the first, `snapshot()` and the commands by the second, and F-044 is
  what happens when they disagree. One of the two should be derived from the other.
- **A selection belongs to a page, the grab test does not ask which** (F-045). The selection's page number should be
  part of every hit test, not only of the commands.
- **A stroke shorter than 1 page unit becomes a dot, whatever the zoom and the pen width** (`Stroke::finalize`).
  Measured: a stroke 7 pixels long drawn at 800 % is stored as one point. ADR 0019 says "a stroke too short to see
  is a dot"; at 800 % with a fine pen such a stroke can be seen, and people zoom in to draw exactly such details.
  A limit relative to the pen width, or in screen pixels at the time of drawing, would keep them.
- **Selecting and letting go are undo steps** that copy the whole selection and mark the document changed (as read,
  see also F-035 for texts). A selection that was only looked at could leave the undo stack and the "changed" mark
  alone.
- **The eraser's size is tied to the zoom twice** (F-050). Whatever the choice (a fixed size on the screen, or a
  fixed size on the paper), the cursor should be drawn from the same number as the hit test.
- **`cancel()` of a selection drag commits it** (as read: `SelectionTransformTool` has no way back to where the
  drag began). Nothing calls it today, because press-and-hold is only armed for the pen and the highlighter.

## Notes for other areas
- **Canvas and drawing (05)**: my Debug-build numbers agree with F-056 and F-058: a pen move costs 0.094 ms at the
  start of a stroke and 3.56 ms after 20,000 points; the highlighter 0.126 ms and 2.0 to 2.4 ms; Select All of a
  full A4 page at zoom 10 makes a picture of 11,756 x 16,696 pixels (748 MiB) and takes 2.4 s. The eraser over
  empty paper costs 0.35 ms a move with 4,000 strokes on the page (Debug): it grows with the page, but slowly.
  The UBSan reports at `widget.cpp:1495/1499/1552` showed in my runs too; they are F-060.
- **Document model and undo (04)**: each `TransformSelectionCommand`, `CreateSelectionCommand` and
  `ReleaseSelectionCommand` keeps a full copy of the selection, so the undo stack grows by the selected ink for each
  step (see F-063 for the time; the memory was not measured).
- **Tests (the area that reviews them)**: nothing in `tests/` covers an edit action during a gesture (F-044), a
  press on another page while something is selected (F-045), a tap with a shape tool (F-046), a light dot and its
  redraw (F-047), the eraser's reach against the zoom (F-050) or text still being composed (F-051). What held in my
  runs and could be kept as a property test in `tst_input`: 300 random tablet gestures for each of pen (100 %,
  73 %) and highlighter (100 %, 173 %), across page edges and gaps, left no element with unequal points and
  pressures, none with a value that is not finite, at most one undo step for a gesture, and no tap lost; six eraser
  sweeps in cut mode left 355 pieces, none degenerate, six undo steps, and six undos gave the stroke back.
- **Document model and undo (04), from the verifier**: a selection can be dragged partly off its page: in a random
  run a stroke ended at x = 596.4 on a page 595 wide after drags of the selection (the pen and the shape tools keep
  to the page, `SelectionTransformTool::moveTo` does not). Seen, not followed up: whether ink off the page can be
  seen, selected and brought back was not checked.
- **Tests, from the verifier**: nothing in `tests/` switches Snap to Grid on (F-067). `review/evidence/F-044/`
  has a `MainWindow` test of edit shortcuts during a gesture that fits `tst_input`.
- **Main session, from the verifier**: `Widget::snapshot()` (`widget.cpp:814`) throws `std::out_of_range` when the
  editor's selection is on a page that no longer exists; today only F-044 leads there, but Save and every recovery
  copy go through it and nothing catches the exception.
- **Main session**: `next-id.sh` issued F-063 with the title "--help" and F-064 with an empty title, both by my
  mistake (I called it to see its usage). Both IDs are used for the findings above; only the titles in `id.log`
  are wrong.

## Not covered
- **ADRs**: 0011, 0014, 0018, 0019, 0021, 0022, 0023, 0024, 0027, 0040 and 0042 were searched for the statements my
  findings touch (eraser, dot, polygon, selection, press-and-hold), not read in full. A tool that contradicts an ADR
  in a way no test showed may have been missed. (Verifier: the same holds for me. I searched all ADRs and the
  manual for the eraser's size and for Snap to Grid and read ADR 0028's "One grid" paragraph; I did not read the
  tools' ADRs in full either.)
- **Not read by the reviewer**: `handtool.h`, `src/app/canvas/ruler.h`/`.cpp`, `tests/tst_shapes.cpp`,
  `tests/tst_ruler.cpp`, `src/app/input/pointerinput.*`, `src/core/view/pagelayout.*`; `docs/QInkDoc.md` was only
  searched. Read in part: `pagerenderer.cpp` 706-750, `mainwindow.cpp` (the edit actions), `penbuttons.cpp` (which
  tools can be lent).
- **Read by the verifier afterwards**: `handtool.h` (24), `ruler.h` (60), `ruler.cpp` (147), `rulerlayer.h` (31),
  `rulerlayer.cpp` (38): fully; in `widget.cpp` the ruler's code (955-1070, 1226-1250, 1739-1786) and every use of
  Snap to Grid (1825-1831, 1989-1998, 2285, 2354, 2560, with `shapetool.cpp` 82-84, 151, 200 and `selecttool.cpp`
  117-133, 232-378). **Ruler: read, nothing found** (geometry, edge snapping, page insert/remove/move bookkeeping,
  the clipped repaint); it was not driven with touch events by me, `tests/tst_ruler.cpp` was not read.
  **Snap to Grid: read and driven once; one finding, F-067.** Still not read by anyone in this area:
  `tests/tst_shapes.cpp`, `tests/tst_ruler.cpp`, `src/app/input/pointerinput.*`, `src/core/view/pagelayout.*`.
- **Shapes**: only taps were driven (F-046). The points of each shape were not compared with `tst_shapes`, and the
  shape drag was not timed.
- **Polygon tool**: read by the reviewer, driven by the verifier: 16 runs of 400 random actions each on two pages
  (pen taps and drags anywhere on the canvas, taps on an earlier corner, zoom steps, Undo and Redo, Snap to Grid,
  another tool and back, the fill, scrolling, pages added before and removed), under ASan and UBSan, checking after
  every action that each stroke has as many pressures as points, at least two points, only finite values, every
  corner on its page, and at most one undo step for a tap; at the end the document is saved and read back with
  every element. **Nothing found** (the only sanitizer reports are F-060's). The polygon cannot be lent to a pen
  button (`penbuttons.cpp`), so `leave()` on the chosen tool reaches every polygon under way. Read, not tested:
  two corners 12 px or more apart that Snap to Grid puts on the same point at a zoom above 340 % (a stroke of no
  length, the F-046 kind); the corners of a polygon under way are not in a recovery copy (`Widget::snapshot`).
- **Resizing a selection through nothing** (verifier): read and tried once because a text of white space has a box
  0 wide: the selection's box is padded by 10 on each side and `resizeTo` leaves a scale of 0.01 or less alone
  (`selecttool.cpp:357-367`), so no division by zero and no value that is not finite; the resized text was saved and
  read back in both formats. Nothing found.
- **Read, not tested** (each could be a small finding or nothing): a pen tap that jitters by a few points is a
  lasso, not a tap-select; the hand tool after a drag past the end of the scroll range; a zoom during a
  rectangle-select drag (the same code as F-064); a tap on a turn or resize handle pushing
  an undo step that changes nothing; `TextTool::release` opening the lowest of several overlapping texts; a text
  begun in the gap between pages; a selection's width change on highlighter strokes.
- **Performance**: timed on the Debug build and, for F-063, on an optimized build; the eraser over ink, the shape
  drag and the rectangle select were not timed. All times are from a shared machine.
- **Input**: synthetic `QTabletEvent`, `QMouseEvent` and `QInputMethodEvent` only: no real tablet, no real input
  method (F-051 shows the code path, not a given input method's behaviour). `QT_SCALE_FACTOR=1.25` only for F-050.
- **Sanitizers**: ASan and UBSan for everything driven; no TSan run (the tools run on the GUI thread only).

## Dropped after verification
None. All nine findings of the draft hold. Corrected: F-044 (the Delete and Cut part is not reachable in the
application; Save straight after pen-up still writes the ink; three worse ways added), F-046 (medium to low).
Added by the verifier: F-067.
