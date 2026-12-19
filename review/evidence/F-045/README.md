# F-045: a press on another page where the selection lies on its own page moves the selection there

`tst_f045.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f045.cpp` into `tests/` and add `qink_add_test(tst_f045 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f045`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f045` (as a normal user, not root)

The test functions can also be pasted into `tests/tst_commands.cpp` (its `Canvas` fixture has the
same members; `Canvas(QString())` gives the empty document).

## Expected wrong output (observed with the Clang ASan+UBSan build and the GCC Debug build)

`pressOnAnotherPageTakesTheSelectionThere` fails: after the pen stroke on page 1 the selection is still shown, now
on page 1, moved by (30, 30); page 0 and page 1 hold no element, and no stroke was drawn.

The full output observed is in `observed.log`. No sanitizer report belongs to this finding.

## Added by the verifier: with the pen only

`tst_f045_pen.cpp` (`qink_add_test(tst_f045_pen QInkApp)`) does the same with nothing but what a user does: a pen
stroke on page 1 (tablet events with proximity and pressure), a lasso round it with the Select tool, the Pen chosen
again (the selection stays shown), the scroll bar moved to page 2, and a pen stroke at the same place of page 2.
Observed (`observed-pen.log`, GCC Debug build): the selection is now on page 2, moved by (30, 30); page 1 holds no
element and no stroke was drawn. A stroke begun 200 px further down lets the selection go, on page 2, and draws.
