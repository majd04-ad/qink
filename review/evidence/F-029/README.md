DROPPED: the in-place write is a recorded decision (ADR 0031 "Saving", ADR 0041); the test is true and still reproduces, see "Design notes" in `review/areas/01-saving-loading.md`.

# F-029: where no temporary file can be made, a failed save destroys the document on disk

`tst_f029_in_place_write.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

Unix only; run as an ordinary user (it is skipped as root). `failedSaveKeepsTheOldFile` (passes): a save that fails part way (the process may not write files past 4096 bytes, `RLIMIT_FSIZE`, as a full disk would stop it) leaves the old file and no temporary file. `failedSaveKeepsTheOldFileWhereNoTempFileCanBeMade`: the same in a folder with mode 0555 holding a writable file. Both fit `tst_fileformat`, beside `failedSaveKeepsTheFile`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f029_in_place_write QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f029_in_place_write
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f029_in_place_write
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: in the second test the file is 4096 bytes of the new document and cannot be opened; the old one is gone)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF029::failedSaveKeepsTheOldFile() saved: false files in the folder: QList("notes.qink")
PASS   : TestF029::failedSaveKeepsTheOldFile()
QINFO  : TestF029::failedSaveKeepsTheOldFileWhereNoTempFileCanBeMade() a save in this folder works: true ; the failing save returned false ; the file had 547 bytes and now has 4096 ; it can be opened: false
FAIL!  : TestF029::failedSaveKeepsTheOldFileWhereNoTempFileCanBeMade() 'after == before' returned FALSE. (the save failed and the document that was on disk is gone)
   Loc: [tst_f029_in_place_write.cpp(156)]
Totals: 3 passed, 1 failed, 0 skipped, 0 blacklisted, 101ms
```

Expected after a fix: the old file is intact (or the save is refused before anything is written).
