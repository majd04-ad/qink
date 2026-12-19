# F-046: a tap with a shape tool adds a degenerate element

`tst_f046.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f046.cpp` into `tests/` and add `qink_add_test(tst_f046 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f046`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f046` (as a normal user, not root)

The test functions can also be pasted into `tests/tst_commands.cpp` (its `Canvas` fixture has the
same members; `Canvas(QString())` gives the empty document).

## Expected wrong output (observed with the Clang ASan+UBSan build and the GCC Debug build)

`shapeTap` fails for all ten shapes: one element with 2 to 101 identical points (extent 0 x 0), one undo step, the
document modified. For the line the page picture shows nothing at all (0 dark pixels); for the others a speck of 4 pixels.

The full output observed is in `observed.log`. No sanitizer report belongs to this finding.
