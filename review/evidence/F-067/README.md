# F-067: Snap to Grid snaps to 2.5 mm, not to the 5 mm the manual and ADR 0028 state

Found by the verifier of area 06 (Tools) while reading the Snap to Grid code, which the reviewer had not covered.

`tst_f067.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f067.cpp` into `tests/` and add `qink_add_test(tst_f067 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f067`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f067` (as a normal user, not root)

## Expected wrong output (observed with the GCC Debug build, `observed.log`)

With Snap to Grid on, at 100 %:

- `snapToGridStep`: a line drawn with the pen down 37 mm from the page's corner and up at 62 mm runs from 37.5 mm
  to 62.5 mm. On a 5 mm grid it would run from 35 (or 40) to 60 (or 65) mm.
- `snapToGridPolygon`: polygon corners tapped at (22, 22), (48, 23) and (47, 52) mm land at (22.5, 22.5),
  (47.5, 22.5) and (47.5, 52.5) mm.

Both functions check that the corners lie within 0.1 mm of a multiple of 5 mm, as `docs/QInkDoc.md` (the Paper
section) and ADR 0028 ("One grid") say, and fail. If the half step is what is wanted, the test's 5.0 becomes 2.5 and
the two documents change instead.
