# F-047: a light dot's box is smaller than the dot

`tst_f047.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f047.cpp` into `tests/` and add `qink_add_test(tst_f047 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f047`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f047` (as a normal user, not root)

The test functions can also be pasted into `tests/tst_commands.cpp` (its `Canvas` fixture has the
same members; `Canvas(QString())` gives the empty document).

## Expected wrong output (observed with the Clang ASan+UBSan build and the GCC Debug build)

`undoneLightDotStaysOnThePicture` fails: the dot (pressure factor 0.125, pen width 8) is drawn with radius 4 but its
`boundingRect()` is 2 x 2; after Undo its centre is redrawn and a ring of it stays on the page picture.
`redrawBesideALightDotClipsIt` fails: after a stroke beside the dot is undone, the part of the dot in the redrawn
region is gone from the picture although the dot is still in the document.

The full output observed is in `observed.log`. No sanitizer report belongs to this finding.
