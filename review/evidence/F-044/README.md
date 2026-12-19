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
