# F-011: two windows on one file: the later Save silently replaces the earlier one

`tst_f011_two_windows.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

Two `MainWindow`s load `shared.qink` (1 stroke). A draws three strokes and saves (4 elements on disk); B draws one and saves. Fits `tst_commands`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f011_two_windows QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f011_two_windows
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f011_two_windows
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: the file ends with 2 elements, nothing was asked, and window A still shows "Saved")

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF011::secondWindowDoesNotSilentlyReplaceTheOthersSave() told when the second window opened the file: QList()
QINFO  : TestF011::secondWindowDoesNotSilentlyReplaceTheOthersSave() told: QList() elements in the file: 4 after A saved, 2 after B saved
QINFO  : TestF011::secondWindowDoesNotSilentlyReplaceTheOthersSave() window A has 4 elements, shows "Saved" and is modified: false
FAIL!  : TestF011::secondWindowDoesNotSilentlyReplaceTheOthersSave() 'inFile >= 4 || !told.isEmpty()' returned FALSE. (window B replaced what window A had saved, without a question)
   Loc: [tst_f011_two_windows.cpp(269)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 281ms
```

Expected after a fix: B is asked before it replaces a file that changed since it was opened (or the second window is refused).

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f011_two_windows PRIVATE cursors.qrc)` after the `qink_add_test` line.
