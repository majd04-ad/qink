# F-015: after a failed save the waiting recovery copy is not written

`tst_f015_failed_save_copy.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

The writer is busy, a stroke is drawn and its copy waits; Save As to a path that cannot be written fails; 1.5 s later (copies are due after 50 ms, at most 500 ms). Fits `tst_commands`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f015_failed_save_copy QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f015_failed_save_copy
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f015_failed_save_copy
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: the document is modified, not protected, and the recovery folder is empty)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF015::failedSaveStillLeavesACopy() told: QList("Couldn't save /tmp/tst_f015_failed_save_copy-JSqNFj/file/lost.qink.")
QINFO  : TestF015::failedSaveStillLeavesACopy() 1.5 s after the failed save: modified: true protected: false copies: QList()
FAIL!  : TestF015::failedSaveStillLeavesACopy() 'isProtected && !copies.isEmpty()' returned FALSE. (unsaved work has no recovery copy after the failed save)
   Loc: [tst_f015_failed_save_copy.cpp(269)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 1748ms
```

Expected after a fix: the copy is written without another edit.

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f015_failed_save_copy PRIVATE cursors.qrc)` after the `qink_add_test` line.
