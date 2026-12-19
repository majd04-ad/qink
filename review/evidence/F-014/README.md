# F-014: Discard does not keep what ADR 0032 and the manual say it keeps

`tst_f014_discard.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

`restoredThenDiscardedIsInDiscarded`: a leftover copy is restored while the writer thread is busy, the window is closed with Discard. `discardKeepsTheLatestWork`: a copy with one stroke exists, two more strokes are drawn while the writer is busy, the window is closed with Discard. Both fit `tst_commands` (whose `closeDoesNotWaitForACopy` asserts today's behaviour).

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f014_discard QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f014_discard
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f014_discard
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: the restored work is neither in `recovery/` nor in `recovery/discarded/`; the discarded copy holds 1 of 3 strokes)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF014::restoredThenDiscardedIsInDiscarded() the restored copy is still there: false copies: QList() in discarded/: QList()
FAIL!  : TestF014::restoredThenDiscardedIsInDiscarded() 'QFile::exists(left.copyPath) || !discarded.isEmpty()' returned FALSE. (the recovered work is nowhere: not in recovery/, not in recovery/discarded/)
   Loc: [tst_f014_discard.cpp(263)]
QINFO  : TestF014::discardKeepsTheLatestWork() strokes drawn: 3; in the discarded copy: 1
FAIL!  : TestF014::discardKeepsTheLatestWork() Compared values are not the same
   Actual   (kept)     : 1
   Expected (size_t(3)): 3
   Loc: [tst_f014_discard.cpp(294)]
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 1715ms
```

Expected after a fix: the work is in `discarded/`, up to date.

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f014_discard PRIVATE cursors.qrc)` after the `qink_add_test` line.
