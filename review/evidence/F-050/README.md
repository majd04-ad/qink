# F-050: the eraser's reach on the screen grows with the square of the zoom

`tst_f050.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse, key and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f050.cpp` into `tests/` and add `qink_add_test(tst_f050 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f050`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f050` (as a normal user, not root)

## Expected wrong output (observed with the Clang ASan+UBSan build)

`eraserReach` taps the stroke eraser d logical pixels below a horizontal line and reports the largest d that still
erases it: 0 px at 25%, 1 px at 50%, 4 px at 100%, 19 px at 200%, 79 px at 400%. Its check (2 to 16 px, the half of
the 32 px cursor) fails for every zoom but 100%. With `QT_SCALE_FACTOR=1.25` (`observed-scale-1.25.log`) the reach is
0, 1, 6, 24 and 99 logical pixels: a quarter more on the same screen position.

The output observed is in `observed.log`. No sanitizer report belongs to this finding.
