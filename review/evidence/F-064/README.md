# F-064: a zoom change during a shape drag moves the shape's start

`tst_f064.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f064.cpp` into `tests/` and add `qink_add_test(tst_f064 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f064`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f064` (as a normal user, not root)

## Expected wrong output (observed with the Clang ASan+UBSan build)

`zoomDuringShapeDrag` presses at canvas point (200, 200) at 100 % (page point (200, 200)), drags, calls
`Widget::zoomIn()` (what the Zoom In action and Ctrl + wheel end in: 100 % to 120 %), drags on and releases.
For the line, the rectangle and the ellipse alike the element's box is
`QRectF(166.667,166.667 83.3333x66.6667)`: the shape starts 47 points away from where the pen went down
on the paper, and the test fails with "the shape does not start where the pen went down".

The output observed is in `observed.log`. No sanitizer report belongs to this finding.
