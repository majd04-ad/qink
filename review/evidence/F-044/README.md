# F-044: Select All, Paste or Delete while a gesture is under way

`tst_f044.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f044.cpp` into `tests/` and add `qink_add_test(tst_f044 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f044`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f044` (as a normal user, not root)

The test functions can also be pasted into `tests/tst_commands.cpp` (its `Canvas` fixture has the
same members; `Canvas(QString())` gives the empty document).

## Expected wrong output (observed with the Clang ASan+UBSan build and the GCC Debug build)

`selectAllWhileDrawing` fails: after the stroke the canvas is IDLE while the editor still shows a selection holding
the two earlier strokes (page: 1 element, selection: 2); after a lasso on empty paper the selection holds 0, the page 1,
and what Save would write has 1 element instead of 3. `pasteWhileDrawing` fails: state IDLE with the pasted copy in a
selection that is not shown. `deleteWhileMovingSelection` fails: state SELECTED with no selection, and an extra undo step.

The full output observed is in `observed.log`. No sanitizer report belongs to this finding.

## Added by the verifier: the same through the real shortcuts of a real `MainWindow`

`tst_f044.cpp` calls `Widget::selectAll()`, `paste()` and `deleteSlot()` directly. `tst_f044_mainwindow.cpp` shows
what the application itself lets through: a `MainWindow`, a tablet pen held down (`QTabletEvent`s), and the
actions triggered by key events on the window (`QTest::keyClick(&window, Qt::Key_A, Qt::ControlModifier)`, which goes
through Qt's shortcut map to the `QAction`) or by a click on the toolbar's Paste button. Build it the same way
(`qink_add_test(tst_f044_mainwindow QInkApp)`); its fixture is the `Window` of `tests/tst_input.cpp`.
Observed with the GCC Debug build (`observed-mainwindow.log`), 10 of 15 fail:

- `ctrlAWhilePenDraws`: Select All is enabled and delivered while the pen draws. After pen-up the canvas is IDLE,
  the editor's selection holds the two earlier strokes, the page shows one. Save at this moment still writes 3
  (`Widget::snapshot()` goes by the editor).
- `whatFollows`: from there, a lasso, a tap or a rectangle with a select tool, or Ctrl+A again: Save writes 1 element of 3.
  Ctrl+Z twice brings the two strokes back (four times after the second Ctrl+A). A pen stroke or Ctrl+V with an empty
  clipboard leaves the ink unseen but still saved (these two rows pass).
- `ctrlAWhileLasso`: Ctrl+A while a lasso is drawn: the page is empty on the screen at pen-up, all its ink is in the
  unseen selection; a second lasso, and Save writes 0 elements of 2. One Ctrl+Z brings them back.
- `ctrlAWhileSelectionIsDragged`: Ctrl+A while a selection of one stroke is dragged and the page has another: the
  dragged stroke is gone at once; Save writes 1 of 2.
- `ctrlVWhilePenDraws`, `toolbarPasteWhilePenDraws`: the pasted copy ends in the unseen selection.
- `unseenSelectionAndItsPageRemoved`: with the unseen selection on page 2 of 2, removing that page makes
  `Widget::snapshot()` throw `std::out_of_range` (`PageList::edit` uses `at()`), from `MainWindow::saveAs` here and
  from the autosave timer in the application, where nothing catches it.
- `deleteWhileSelectionIsDragged` **passes**: `MainWindow::updateEditActions` disables Delete and Cut whenever the
  canvas is not SELECTED, so the third function of `tst_f044.cpp` (`deleteWhileMovingSelection`) shows a hole in
  `Widget` that the application does not reach today.
