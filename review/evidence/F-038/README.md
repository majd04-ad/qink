# F-038: a mirrored stroke gets a NaN pen width

`tst_f038_mirrored_stroke.cpp` is a `Qt6::Test` case (core only; it fits `tests/tst_model.cpp`). It
applies a mirroring transform (`QTransform::fromScale(-1, 1)`) to a stroke, alone and in a selection.

Wrong at 263abef: the pen width becomes NaN (`sqrt` of the negative determinant, `stroke.cpp:446`).

## Rerun from a clean checkout of 263abef

Copy `tst_f038_mirrored_stroke.cpp` into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f038_mirrored_stroke QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target tst_f038_mirrored_stroke
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f038_mirrored_stroke
```

Run it as an ordinary user, not as root.

## Output at 263abef

```
PASS   : TestF038::initTestCase()
QINFO  : TestF038::mirroredStrokeKeepsItsPenWidth() pen width after mirroring: nan
FAIL!  : TestF038::mirroredStrokeKeepsItsPenWidth() Compared doubles are not the same (fuzzy compare)
   Actual   (stroke->penWidth): nan
   Expected (2.0)             : 2
   Loc: [tests/tst_f038_mirrored_stroke.cpp(45)]
FAIL!  : TestF038::mirroredSelectionKeepsItsPenWidths() 'std::isfinite(stroke->penWidth)' returned FALSE. (the selection's stroke has no pen width any more)
   Loc: [tests/tst_f038_mirrored_stroke.cpp(54)]
PASS   : TestF038::cleanupTestCase()
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 2ms
```
