# F-010: a restored copy of an imported `.xopp` is saved over `<name>.qink` without a question

`tst_f010_restored_import.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

Opens `maths.xopp` with `MainWindow::loadFile` (untitled, as an import is), draws, waits for the recovery copy, keeps the copy as a crash would, restores it in a new window with `MainWindow::restore` and saves. `maths.qink`, another document of 9 strokes, lies beside the `.xopp`. Fits `tst_commands`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f010_restored_import QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f010_restored_import
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f010_restored_import
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: the description of the copy names the `.xopp` as `original`, the restored document is called "maths", and Save replaces `maths.qink`)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF010::restoredCopyOfAnImportDoesNotReplaceAQink() name of the document after opening the .xopp: ""
QINFO  : TestF010::restoredCopyOfAnImportDoesNotReplaceAQink() description of the copy: { "docName": "", "modified": "2026-12-18T22:01:37.404Z", "original": "/tmp/tst_f010_restored_import-iEWfrC/maths.xopp", "sha256": "29abf8cca8045a520f44c9475962946219f7f39b2b8a86904f6346959982ee78", "size": 308, "version": 1, "written": "2026-12-18T22:01:37.461Z" }
QINFO  : TestF010::restoredCopyOfAnImportDoesNotReplaceAQink() name of the restored document: "maths" title: "QInk - maths[*]" asked on Save: QList()
QINFO  : TestF010::restoredCopyOfAnImportDoesNotReplaceAQink() maths.qink had 9 elements and now has 2
FAIL!  : TestF010::restoredCopyOfAnImportDoesNotReplaceAQink() '!replaced || !told.isEmpty()' returned FALSE. (maths.qink was replaced without a question)
   Loc: [tst_f010_restored_import.cpp(290)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 260ms
```

Expected after a fix: the restored import is untitled and Save asks for a name (the test accepts any question).

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f010_restored_import PRIVATE cursors.qrc)` after the `qink_add_test` line.
