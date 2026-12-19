# F-012: a file from a newer QInk is replaced on Save with no question; what 1.0 does not know is removed

`tst_f012_newer_version.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

A gzipped `docversion="8"` document with an `<audio>` element, a second layer and a `tool="marker"` stroke is opened (one message), a stroke is drawn, Save. Fits `tst_commands`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f012_newer_version QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f012_newer_version
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f012_newer_version
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: nothing is asked at Save; the file is rewritten with 2 elements and is no longer marked as newer)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF012::newerFileIsNotReplacedWithoutAQuestionOnSave() told at open: QList("This file was saved by a newer version of QInk. Parts of it may not be shown, and saving it with this version may remove them.") elements shown: 1 (the file holds 2 strokes and an audio element)
QINFO  : TestF012::newerFileIsNotReplacedWithoutAQuestionOnSave() asked at Save: QList() file replaced: true elements in it now: 2 still marked as from a newer version: false
FAIL!  : TestF012::newerFileIsNotReplacedWithoutAQuestionOnSave() '!replaced || !atSave.isEmpty()' returned FALSE. (the newer file was replaced, and what 1.0 does not know removed, without a question at Save)
   Loc: [tst_f012_newer_version.cpp(273)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 208ms
```

Expected after a fix: Save asks (or becomes Save As) for a document from a newer version.

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f012_newer_version PRIVATE cursors.qrc)` after the `qink_add_test` line.
