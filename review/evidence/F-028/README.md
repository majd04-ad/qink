# F-028: a custom dash pattern imported from `.xopp` is saved as a solid line in `.qink`

`tst_f028_custom_dash_lost.cpp` is a `Qt6::Test` case (core only). It imports a `.xopp` with one
stroke of `style="cust: 2.82 2.115 0.3525 1.41"`, saves the document as `.qink`, opens that file
and compares the stroke's dash pattern.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f028_custom_dash_lost QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f028_custom_dash_lost
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f028_custom_dash_lost
```

## Output at 263abef (wrong)

```
QINFO  : TestCustomDash::aCustomDashPatternSurvivesSaving() pattern as imported: QList(2, 1.5, 0.25, 1)
QINFO  : TestCustomDash::aCustomDashPatternSurvivesSaving() pattern after save and open: QList(1, 0) (solid is QList(1, 0) )
FAIL!  : TestCustomDash::aCustomDashPatternSurvivesSaving() Compared lists have different sizes.
   Actual   (patternOf(reopened)) size: 2
   Expected (asImported) size: 4
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 5ms
```

Expected after a fix: the pattern read back equals the pattern imported.
