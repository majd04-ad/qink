# F-013: a custom dash pattern is written as `solid`

`tst_f013_custom_dash.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

`customPatternSurvivesQink`: a stroke with the pattern `{3, 1.5}` is saved and read. `xournalppCustomDashSurvivesQink`: a `.xopp` stroke with `style="cust: 6 3"` is imported, saved as `.qink` and read. Both fit `tst_fileformat`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f013_custom_dash QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f013_custom_dash
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f013_custom_dash
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: both fail: the pattern comes back as `{1, 0}` (solid))

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF013::customPatternSurvivesQink() pattern saved: QList(3, 1.5) read back: QList(1, 0)
FAIL!  : TestF013::customPatternSurvivesQink() Compared lists differ at index 0.
   Actual   (strokeOf(read, 0)->pattern): 1
   Expected (stroke.pattern): 3
   Loc: [tst_f013_custom_dash.cpp(74)]
QINFO  : TestF013::xournalppCustomDashSurvivesQink() pattern after the import: QList(3, 1.5) after saving as .qink and opening: QList(1, 0) losses told: 0
FAIL!  : TestF013::xournalppCustomDashSurvivesQink() Compared lists differ at index 0.
   Actual   (strokeOf(read, 0)->pattern): 1
   Expected (shown): 3
   Loc: [tst_f013_custom_dash.cpp(90)]
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 7ms
```

Expected after a fix: the pattern read is the pattern saved.
