# Area 03: Threads

Status: DRAFT (unverified) - findings so far are complete as written; sections below still grow
Reviewer: a03
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

## Files read

Fully, unless a line range is given.

- ADRs 0032, 0033, 0034, 0035, 0039, 0040, 0041, 0042; `CLAUDE.md`
- `src/core/model/`: `pagelist.{h,cpp}`, `page.{h,cpp}`, `element.{h,cpp}`, `stroke.{h,cpp}`,
  `image.{h,cpp}`, `text.{h,cpp}`, `pdfsource.{h,cpp}`, `strokeoutline.h`, `document.{h,cpp}`,
  `pagebackground.cpp` (the painting part)
- `src/core/formats/`: `recoverywriter.{h,cpp}`, `readthreads.{h,cpp}`, `loadprogress.{h,cpp}`,
  `pdfexport.cpp`, `pdfreader.{h,cpp}`, `xmlpieces.cpp`, `recovery.cpp` (lines 288-310, `Copy::write`),
  `xopp.cpp` (lines 360-505, 568-760, 890-1057: the threaded import and the export)
- `src/core/editing/commands.cpp` (lines 40-80, `AddElementCommand`)
- `src/app/canvas/`: `pagedrawqueue.{h,cpp}`, `pagerenderer.{h,cpp}`, `pdfrenderqueue.{h,cpp}`,
  `frameclock.{h,cpp}`, `widget.h`, `widget.cpp` (lines 1-980 and `cloneFrom`, `snapshot`)
- `src/app/panels/pagelist.{h,cpp}` (the thumbnails)
- `src/app/ui/`: `backgroundopen.{h,cpp}`, `autosave.{h,cpp}`, `mainwindow.cpp` (lines 150-310,
  1030-1560, 1950-2030, 2118-2320), `src/main.cpp`

## Findings

### F-041 · high · Threads · Writing a save or a recovery copy changes the strokes the window is still using: a stroke can end up pointing into freed memory, and two windows of one document writing at once crash

- **Where**: `src/core/model/stroke.cpp:329`, `:347`, `:349` (`Stroke::toXml`), called at
  `src/core/model/document.cpp:777` (`Document::toQInkXml`), on the writer's thread from
  `src/core/formats/recovery.cpp:304` (`Copy::write`) and
  `src/core/formats/recoverywriter.cpp:170` (`Writer::save`); the gap that lets it through:
  `src/core/model/element.h:25` (`toXml` is not `const`) and `src/core/model/page.h:81`
  (`elements()` of a `const Page` hands out elements that are not `const`); the other side:
  `src/core/model/pagelist.cpp:36` (`PageList::edit` copies the page, `page.cpp:37`), `Stroke::paint`
  (`stroke.cpp:61`, `:80`) on the window's thread and on the draw workers; two windows sharing
  pages: `src/app/canvas/widget.cpp:238` (`Widget::cloneFrom`)
- **Status**: proven (ASan)
- **What is wrong**: `Stroke::toXml` reads its points and pressures with QList's non-const
  `operator[]`, which detaches the list (allocates a copy and swaps the stroke's pointers to it)
  whenever the list is shared. The writer thread calls it on the pages of a snapshot, and those are
  the very `Page` and `Stroke` objects the window's document, the draw workers and (after Clone
  Window) another window's writer thread are reading. ADR 0040's rule "a shared page is never
  changed" is broken by the code that the rule was made for.
- **How it fails**: (1) One window. The user writes; a recovery copy starts (3 s after the last
  change, or every 45 s while writing without a pause: `autosave.h:112`), or the user saves. While
  the writer thread turns the snapshot into XML, the next pen lift runs `pages.edit(n)`, which
  finds the page shared and copies it, stroke by stroke. Every stroke drawn since the last write
  shares its lists with the copy its undo command keeps (`commands.cpp:67` appends a clone), so the
  writer is detaching exactly those. If the copy of a stroke's list falls between the two pointer
  writes of the detach, the window's new page gets a stroke with the header of one buffer and the
  data pointer of another. When the buffer's real owner goes (the snapshot is freed after the
  write), that stroke points into freed memory: the next paint draws garbage or crashes, and the
  next save writes whatever is there into the file. Each single write has a small chance of this
  (the window is a few nanoseconds per stroke, and the pen must lift while the writer is on the
  page being written on); the stress test, where both sides do nothing else, loses the race
  within 147 to 9008 page copies (1 to 96 ms). It happens in the background of ordinary writing,
  with nothing the user can do to avoid it. (2) Two windows of one document (File > Clone Window,
  Ctrl+Shift+C): both documents hold the same pages, and each window has its own writer thread.
  When both write the same not-yet-detached strokes at once, two threads detach one list: the
  evidence program ends with a heap-use-after-free under ASan and with SIGABRT or SIGSEGV
  without a sanitizer, in its first round, every run. In the application the two writes must
  reach the same stroke at the same moment, which the windows' separate idle timers make rare.
  (3) Milder: draw workers and the PDF and Xournal++ exports paint these strokes while the writer
  swaps their pointers (TSan reports `Stroke::paint` against `Stroke::toXml`); they read the old
  or the new buffer, both alive, so this alone shows nothing on the screen. (4) Without any
  thread: every write gives each stroke drawn since the last one a second copy of its points
  (the sharing with the undo stack is lost), so memory for the session's ink doubles.
- **Evidence**: `review/evidence/F-041/`. `tst_save_races_with_editing.cpp`: a test without
  threads that fails today (`toQInkXml()` on a `const` snapshot changes the strokes' buffers), and
  two that TSan reports on, one through the real `Recovery::Writer` (`tsan-report.txt`: 25 TSan
  reports, Qt itself built with TSan; first pair: write in `Stroke::toXml stroke.cpp:347` under
  `Document::toQInkXml` on the writing thread, read in `Stroke::clone` under `Page::Page(const
  Page &)` under `PageList::edit pagelist.cpp:36` on the main thread).
  `tst_torn_stroke_copy.cpp`: the stress test; `asan-report.txt` is its heap-use-after-free.
  `tst_two_windows_write.cpp` with `asan-report-two-writers.txt` and
  `plain-run-two-writers.txt`. Commands in the README.
- **Why it happens**: `at = QInkDoc::NumberText::write(at, this->pressures[k], 6);` and
  `this->points[k].x()` in a member function that is not `const`: `QList::operator[](qsizetype)`
  calls `detach()`. `Document::toQInkXml() const` reaches it with
  `for (auto &element : pages[i].elements()) { ... element->toXml(writer); }`: the vector of
  `std::unique_ptr<Element>` is `const`, the elements it points to are not, so the compiler says
  nothing. `Text::toXml` and `Image::toXml` are also not `const` but only read.
- **Suggested fix**: make `Element::toXml` `const` (in `Stroke`, read with `at()` or
  `constData()`); this one change removes all four effects. To make the rule hold by itself, as
  ADR 0040 claims ("the compiler makes every change go through `edit`"), let a `const Page` give
  out only `const Element` (an accessor returning `const Element &` per index or a range of
  `const Element *`, with the non-const one kept for `Page`'s own editing functions), and make
  `Element::containedInPolygon` `const` too (it only reads). Other option, weaker: have the writer
  work on a deep copy; it costs the memory and time ADR 0040 was written to save.
- **Test to add**: `writingADocumentLeavesItsStrokesAlone` from the evidence in `tst_model` (or
  `tst_fileformat`): after `toQInkXml()` on a copy of a document whose strokes share their lists,
  each stroke's `points.constData()` and `pressures.constData()` are what they were. It fails now
  and passes after the fix, with no thread and no sanitizer needed. The two TSan tests belong in
  `tst_recovery` for the sanitizer job.
- **Related**: ADR 0040 (its two guarantees: "nothing but the dirty rect is written through a
  shared page" and "the compiler makes every change go through `edit`"), ADR 0032 and 0033 (the
  snapshot is "the cost of a copy of the page list"), CLAUDE.md section 4 (value semantics for
  model objects).
- **Format impact**: no

## TSan triage

Two runs of the whole suite exist. The first (`build-tsan`, Qt not instrumented) gave about
20,000 reports; I grouped an early part of it (9,878 reports, 76 groups by top frames) and found
that the large groups all have both stacks inside `libQt6Core` (allocation and freeing of queued
calls, pool tasks and events handed between threads under Qt's own locks, which TSan cannot see
there). I did not triage that run group by group: the second run replaces it. The second run
(`build-tsan-qt`, Qt 6.8.3 itself built with TSan, so its locks and queues are seen) gives 22
reports in 4 groups over the whole suite (17 in `tst_commands` and `tst_commands_scaled`, 5 in
`tst_input`). I read both stacks of each:

| Group | Count | The two stacks | Verdict | Why |
|---|---|---|---|---|
| 0 | 17 (12 + 5 in `tst_input`) | `free` in glibc `tzset_internal` (`time/tzset.c:401`) under libzip's `zip_dirent_get_last_mod_mtime` under `Document::loadQInk` (`document.cpp:234`), main thread; against `malloc` in `strdup` under `QDateTime::currentDateTime()` under `Recovery::Writer::begin` (`recoverywriter.cpp:58`), writer thread | false alarm (glibc) | The block is glibc's own `old_tz` string: `tzset_internal` frees it and duplicates it again on every `mktime`/`localtime` call when `TZ` is not set, always under glibc's internal `tzset_lock`. That lock is not a pthread mutex TSan intercepts. No QInk object is involved; both QInk frames only ask for the time. |
| 1 | 2 | atomic read in `doActivate` under `QThread::started` on a new thread; against `malloc` in `QObjectPrivate::addConnection` under `QFileSystemModelPrivate::init` under `QFileDialog::getOpenFileName` under `MainWindow::openFile` (`mainwindow.cpp:1069`) | false alarm for QInk (inside Qt) | The thread is Qt's `QFileInfoGatherer`, started by the non-native file dialog the offscreen platform uses; the main thread is still connecting to it while it emits `started`. Qt reads its connection lists without a lock by design (relaxed atomics). QInk only calls `getOpenFileName`. |
| 3 | 1 | plain read in the same `doActivate`, same allocation | false alarm for QInk (inside Qt) | Same pair as group 1, another word of the same connection list. |
| 2 | 2 | atomic read in `doActivate` under the signal `Writer::saveProgress` emitted at `recoverywriter.cpp:168` on the writer thread; against `memset` in `QObjectPrivate::connectImpl` under `connect(m_writer, &Writer::saveProgress, ...)` in `Autosave::finishSaves` (`autosave.cpp:231`), main thread | false alarm for QInk (Qt's lock-free connection list) | Connecting to an object on one thread while another thread emits its signal is supported by Qt (`QObject::connect` is thread-safe; the new signal vector is published with a relaxed atomic store, which TSan does not take as a hand-over). The emitting side reads either the old or the new list. What QInk does here is legal; the save's result does not depend on whether this first progress signal reaches the dialog. |

None of the four is a race in QInk. The race of F-041 does not show in the suite because no test
edits a page while a snapshot of it is written with strokes whose lists are shared.

My own repeated runs with the instrumented Qt (`build-tsan-qt/bin`, `TSAN_OPTIONS=halt_on_error=0:history_size=2`):
`tst_drawing`, `tst_recovery`, `tst_pdf`, `tst_xopp` three times each and `tst_fileformat` once:
0 TSan reports in all 13 runs.

## Format freeze candidates

None seen in this area.

## Design notes

(to come)

## Notes for other areas

(to come)

## Not covered

(to come)
