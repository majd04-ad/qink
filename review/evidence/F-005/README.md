# F-005: an imported `.xoj` can be saved as a `.qink` that QInk refuses to open

`tst_f005_xoj_unopenable.cpp` is a `Qt6::Test` case (core only, no window). It imports a small
`.xoj`, saves it with `Document::saveQInk` and opens the saved file again.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f005_xoj_unopenable QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f005_xoj_unopenable
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f005_xoj_unopenable
```

(The two test functions can also be pasted into `tests/tst_fileformat.cpp` as they are.)

## Output at 263abef (wrong: both rows fail)

```
QINFO  : TestF005::importedXojCanBeSavedAndOpenedAgain(one width too many) imported stroke: 2 points, 3 pressures
FAIL!  : TestF005::importedXojCanBeSavedAndOpenedAgain(one width too many) 'reopened.loadQInk(saved)' returned FALSE. (QInk refuses to open the .qink file it has just saved)
QINFO  : TestF005::importedXojCanBeSavedAndOpenedAgain(no points) imported stroke: 0 points, 1 pressures
QINFO  : TestF005::importedXojCanBeSavedAndOpenedAgain(no points) imported stroke: 2 points, 2 pressures
FAIL!  : TestF005::importedXojCanBeSavedAndOpenedAgain(no points) 'reopened.loadQInk(saved)' returned FALSE. (QInk refuses to open the .qink file it has just saved)
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 27ms
```

Expected after a fix: both rows pass (the import repairs or drops the stroke, and the reader
repairs rather than refuses).
