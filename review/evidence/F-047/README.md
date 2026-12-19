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

## Added by the verifier: a tap as a tablet sends it, at the toolbar's pen widths

`tst_f047_tap.cpp` (`qink_add_test(tst_f047_tap QInkApp)`) taps with proximity, a press at pressure 0.15, three moves
within 0.3 px at 0.45, 0.6 and 0.3, and a release, then undoes the dot and counts the pixels of the page picture that
still differ from the blank page. The dot keeps the first, lightest pressure (factor 0.1875), so its box is 0.375 of
its drawn width. Observed (`observed-tap.log`, GCC Debug build, display scale 1): Medium pen (1.41): nothing left at
100 %, 8 of 12 pixels left (faint) at 200 %, 16 of 32 (dark) at 400 %; Thick (2.26): 8 faint pixels at 100 %, 20 of 24
(black) at 200 %; Very Thick (5.67): 16 of 32 at 100 %, 88 of 124 at 200 %, 352 of 452 at 400 %. Fine (0.85) only
shows it at 400 %. So the ghost is there with the pens and zooms of ordinary use, not only with the wide pen of
`tst_f047.cpp`.
