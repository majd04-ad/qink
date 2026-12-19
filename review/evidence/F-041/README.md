# F-041: writing a document on the writer thread changes strokes the window is using

Reviewed commit `263abef`. Four Qt Test programs, all linking `QInkCore` only.

## Files

- `tst_save_races_with_editing.cpp`: three test functions.
  - `writingADocumentLeavesItsStrokesAlone` (no threads, fails today in any build):
    `Document::toQInkXml()` on a `const` snapshot gives the strokes of its shared page other
    buffers (`Stroke::toXml` detaches their lists).
  - `editingWhileASnapshotIsWritten` and `editingWhileTheWriterWritesACopy` (the second through
    the real `Recovery::Writer`): pass, but ThreadSanitizer reports the data race.
- `tst_torn_stroke_copy.cpp`: a stress test of the same two calls (page copy against
  `toQInkXml()` of the snapshot). It stops at the first copied stroke whose list has the header
  of one buffer and the data pointer of another, frees the other holders and reads the copy.
- `tst_two_windows_write.cpp`: two snapshots of one document (two windows after File > Clone
  Window share their pages) written by two threads at once, as each window's writer does.
- `tst_one_write_one_edit.cpp` (added by the verifier): the race in the application's own order
  and count. Each round is one page of 200 strokes as drawing leaves them, one snapshot, ONE
  `qinkFileData()` on the writer thread and ONE `PageList::edit()` on the other thread while it
  runs; then the snapshot is freed and the writer thread writes the document again, as the next
  recovery copy does. `one-write-one-edit-runs.txt`: about 1 round in 2,000 to 6,000 leaves a
  torn stroke in the window's page (1 in 1,400 to 3,300 with the quicker variant), and in one run
  the following write stopped in `Stroke::toXml` (`stroke.cpp:329`) inside the detach: Qt's
  assertion `this->isMutable() || b == e` (SIGABRT); a Qt without assertions copies to a null
  pointer there.
- `asan-report-two-writers.txt`, `plain-run-two-writers.txt`: its AddressSanitizer report
  (heap-use-after-free; the buffer was freed by the other writing thread in
  `Stroke::toXml`, `stroke.cpp:347`) and four runs without a sanitizer (SIGABRT from the
  allocator twice, SIGSEGV twice).
- `tsan-report.txt`: the first reports of the TSan run (Qt 6.8.3 itself built with
  `-fsanitize=thread`, so Qt's own locks are seen), and the summary lines of all 25.
- `asan-report.txt`: the AddressSanitizer run of the stress test (heap-use-after-free).

## Rerun

Copy the three `.cpp` files into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_save_races_with_editing QInkCore)
qink_add_test(tst_torn_stroke_copy QInkCore)
qink_add_test(tst_two_windows_write QInkCore)
qink_add_test(tst_one_write_one_edit QInkCore)
```

1. Any build (`cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build`):

   ```
   QT_QPA_PLATFORM=offscreen build/bin/tst_save_races_with_editing writingADocumentLeavesItsStrokesAlone
   ```
   Expected wrong output: `FAIL! ... Compared pointers are not the same` (line 84).

   ```
   QT_QPA_PLATFORM=offscreen QINK_STRESS_SECONDS=60 build/bin/tst_torn_stroke_copy
   ```
   Expected wrong output, within a second on a machine with two or more cores (six runs here:
   147 to 9008 page copies, 1 to 96 ms):
   `QWARN ... a stroke's list has the header of one buffer and the data of another` and
   `FAIL! ... the copied page kept a pointer into the snapshot's freed stroke`.

   ```
   QT_QPA_PLATFORM=offscreen QINK_STRESS_SECONDS=120 build/bin/tst_one_write_one_edit
   ```
   Expected wrong output (not in every run: the race is lost in about one round of a few
   thousand): `QINFO ... round N lost: a stroke of the window's page has the header of ... and
   the data of another`, then either `FAIL! ... Actual (lost): 1` or, when the torn stroke has
   the header of its undo command's buffer, `QFATAL ... ASSERT: "this->isMutable() || b == e"`
   under `Stroke::toXml` in the following write.

2. ThreadSanitizer (`-DCMAKE_CXX_FLAGS="-fsanitize=thread -O1 -fno-omit-frame-pointer"
   -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=thread`, Clang):

   ```
   TSAN_OPTIONS=halt_on_error=0 QT_QPA_PLATFORM=offscreen build-tsan/bin/tst_save_races_with_editing
   ```
   Expected: `WARNING: ThreadSanitizer: data race`, one side
   `QInkDoc::Stroke::toXml ... stroke.cpp:347` (or `:329`) under `Document::toQInkXml`, the
   other `QInkDoc::Stroke::clone` under `Page::Page(const Page &)` under `PageList::edit`
   (`pagelist.cpp:36`), or `Stroke::paint`. Both stacks are in QInk's code and in Qt's inline
   templates, so a Qt without TSan shows it too.

3. AddressSanitizer (`-fsanitize=address,undefined`):

   ```
   QT_QPA_PLATFORM=offscreen build-asan/bin/tst_torn_stroke_copy
   ```
   Expected: `ERROR: AddressSanitizer: heap-use-after-free` reading the copied stroke's points;
   the block was `allocated by thread T2` (the writing thread, in the detach) and freed with
   another stroke.

   ```
   QT_QPA_PLATFORM=offscreen build-asan/bin/tst_two_windows_write
   ```
   Expected: `ERROR: AddressSanitizer: heap-use-after-free`, `freed by thread T..` in
   `QInkDoc::Stroke::toXml ... stroke.cpp:347` under `Document::toQInkXml`. Without a
   sanitizer the same program ends with SIGABRT or SIGSEGV in the first round.

After the fix all three test functions pass with no TSan report, and the three stress tests run
their time and find nothing.

Verified by v03 on the reviewed commit: all of the above rebuilt and rerun (the no-thread test
fails at line 84; the stress test tore a stroke after 59 page copies without a sanitizer and
gave the heap-use-after-free under ASan; the two-writers test gave the heap-use-after-free,
freed in `Stroke::toXml stroke.cpp:329`; TSan with the instrumented Qt gave 25 reports).
