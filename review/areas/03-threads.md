# Area 03: Threads

Status: VERIFIED
Reviewer: a03
Verifier: v03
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
- By the verifier, in parts only (the lines the findings, the triage and the spot-checks name):
  `stroke.cpp`, `element.h`, `page.h`, `page.cpp`, `pagelist.{h,cpp}`, `document.cpp`,
  `text.cpp`, `image.cpp`, `numbertext.h`, `commands.cpp`, `recoverywriter.cpp`, `recovery.cpp`,
  `autosave.cpp`, `mainwindow.cpp`, `main.cpp`, `tabletapplication.cpp`, `pagedrawqueue.cpp`,
  `pagerenderer.cpp`, `readthreads.cpp`, `erasertool.cpp`, `xopp.cpp`; outside the project:
  Qt 6.8.3 `qarraydatapointer.h`, `qarraydata.cpp`, `qobject.cpp`, `qobject_p_p.h`,
  `qapplication.cpp`, `qcoreapplication.cpp`, `qtenvironmentvariables.cpp`,
  `qfileinfogatherer.cpp`, `qfilesystemmodel.cpp`; glibc 2.39 `time/tzset.c`, `mktime.c`,
  `localtime.c`; libzip 1.11.4 `lib/zip_dirent.c`. ADRs were not re-read by the verifier beyond
  the passages the draft quotes.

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
  data pointer of another. What the user then sees depends on which way it tore (both seen in
  the evidence): (a) header of the undo command's buffer, data in the buffer the writer just
  made for the snapshot's stroke. The stroke looks right until the snapshot is freed after the
  write; from then on it points into freed memory, and painting it draws whatever the allocator
  put there. At the next recovery copy or save the writer detaches it again, and Qt works out
  the new buffer's size from the distance between the two unrelated blocks: the allocation
  fails or has a negative size, and QInk **crashes while writing** (a copy to a null pointer; in
  a build with assertions Qt's `this->isMutable() || b == e`, seen in the evidence). The file is
  not touched by that crash (the data is made before the file is replaced), so what is lost is
  the work since the last recovery copy. If the two blocks happen to lie close together, the
  allocation succeeds instead and the freed memory's content is copied into the stroke and
  **written into the recovery copy and the saved file** as its coordinates; the reader takes
  any numbers (`Stroke::fromXml` checks nothing, F-018), so the stroke the user drew is replaced
  by garbage for good. (b) header of the writer's new buffer, data in the undo command's
  buffer: nothing shows while the undo command lives (the undo stack has no limit and is
  cleared only with the document), but the stroke stays torn through every later page copy, and
  the first write that finds it shared crashes as in (a). The odds: the window for the tear is
  a few nanoseconds per stroke, and the pen must lift while the writer is on the page being
  written on. Measured with one write and one edit per round, the edit falling into the write
  of a page of 200 shared strokes: one round in about 1,400 to 6,000 is lost
  (`tst_one_write_one_edit`). In the application the pen lift must also fall into the
  milliseconds the writer spends on that page, so one write in something like a million; over
  months of daily use by many users it will happen to some of them, with nothing they can do to
  avoid it, and it cannot be reproduced afterwards. The reviewer's stress test, where both
  sides do nothing else, loses the race within 59 to 50,719 page copies (under 1 ms to 406 ms).
  (2) Two windows of one document (File > Clone Window,
  Ctrl+Shift+C): both documents hold the same pages, and each window has its own writer thread.
  When both write the same not-yet-detached strokes at once, two threads detach one list: the
  evidence program ends with a heap-use-after-free under ASan and with SIGABRT or SIGSEGV
  without a sanitizer, in its first round, every run. In the application the two writes must
  reach the same stroke at the same moment, which the windows' separate idle timers make rare.
  (3) Draw workers, the window's own painting and the PDF and Xournal++ exports read these
  strokes while the writer swaps their pointers (TSan reports `Stroke::paint` against
  `Stroke::toXml`); no pen lift is needed for this one, only a page being drawn while it is
  written. Where `paint` reads the pointer once per point (`points.at(i)`) it gets the old or
  the new buffer, both alive, and nothing shows. Where it takes begin and end separately
  (`stroke.cpp:42` `pressures.cbegin(), pressures.cend()`, and the range-for loops over `points`
  at `:104`, `:149`, `:284`: see-through, flat-ended and filled strokes) a build that loads the
  pointer twice can pair the begin of one buffer with the end of the other and run through
  foreign memory. By reading only; not seen in a run.
  (4) Without any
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
  `plain-run-two-writers.txt`. `tst_one_write_one_edit.cpp` with `one-write-one-edit-runs.txt`
  (added by the verifier): one write and one edit per round, as the application does them, then
  the next write; torn strokes in about one round of a few thousand, and the crash in the write
  that follows. Commands in the README.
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
  work on a deep copy; it costs the memory and time ADR 0040 was written to save. Checked by the
  verifier: `toXml` is called only from `Document::toQInkXml` (`document.cpp:773`, `:777`), and
  `Text::toXml` and `Image::toXml` compile as `const` unchanged (they call only `const`
  functions; `Image::fileData()` is `const` and locks its cache). No second detaching read was
  found: every other `[]`, `first()`, `last()` on a stroke's `points` and `pressures` in `src/`
  is in a `const` function (`stroke.cpp:27`, `:43`, `:118`), through a `const Stroke`
  (`erasertool.cpp:92`, `pagerenderer.cpp:717`, `xopp.cpp:572`) or on a tool's own or a local
  stroke, and the only non-const casts of a shared page's elements are `document.cpp:765` (an
  `Image`, read only) and `texttool.cpp:73` (a type test).
- **Test to add**: `writingADocumentLeavesItsStrokesAlone` from the evidence in `tst_model` (or
  `tst_fileformat`): after `toQInkXml()` on a copy of a document whose strokes share their lists,
  each stroke's `points.constData()` and `pressures.constData()` are what they were. It fails now
  and passes after the fix, with no thread and no sanitizer needed. The two TSan tests belong in
  `tst_recovery` for the sanitizer job.
- **Related**: ADR 0040 (its two guarantees: "nothing but the dirty rect is written through a
  shared page" and "the compiler makes every change go through `edit`"), ADR 0032 and 0033 (the
  snapshot is "the cost of a copy of the page list"), CLAUDE.md section 4 (value semantics for
  model objects). F-018 (the reader accepts any number, so a torn stroke's garbage is read back
  as it was written). No duplicate in the other area files.
- **Format impact**: no
- **Verification**: holds, severity kept (high: a data race and use-after-free in normal use,
  with small odds per write). Read `stroke.cpp`, `element.h`, `page.h`, `pagelist.cpp`,
  `document.cpp:763-778`, `recoverywriter.cpp`, `recovery.cpp:288-310`, `widget.cpp:238` and Qt's
  `QArrayDataPointer` (copy, `swap`, `allocateGrow`): the detach is on the `Stroke` the window's
  page holds, not on a private copy, because the snapshot shares the `Page` object. Rebuilt and
  re-ran all three evidence programs (no-thread test fails at line 84; torn copy after 59 page
  copies without a sanitizer and heap-use-after-free under ASan; two writers:
  heap-use-after-free freed in `Stroke::toXml`; 25 TSan reports with the instrumented Qt). The
  stress tests call only what the application calls but repeat it and, for the two writers,
  start both in the same instant; so I added `tst_one_write_one_edit` (one write, one edit per
  round), which also loses the race and showed the crash in the following write. Corrected:
  what a tear leads to (mostly a crash at the next write, a garbage stroke in the file only when
  the blocks lie close), the odds, and effect (3). Not shown in a run: garbage actually written
  to a file, and effect (3)'s torn begin/end.

### F-043 · low · Threads · A closed window is never deleted: its document, its page pictures and its PDF threads stay until QInk quits

- **Where**: `src/app/ui/mainwindow.cpp:1955-1984` (`closeEvent` accepts and deletes nothing),
  `:2124`, `:2133` (`new MainWindow()` in `newWindow` and `cloneWindow`), `:1348`-`:1357`
  (`openFromSystem`) and `:2277`-`:2289` (`offerRecovery`), both of which `release()` the window
  with the comment "closing it ends it", `src/main.cpp:25`; no `Qt::WA_DeleteOnClose` and no
  `deleteLater()` for a main window anywhere
- **Status**: proven (test)
- **What is wrong**: closing a main window only hides it. The `MainWindow`, its `Widget` with the
  document and the page buffers, both `PdfRenderQueue`s (canvas and Pages tab, one thread each,
  with their poppler documents and cached pictures) and the draw queues live on until the
  process ends. Nothing deletes them at quit either: Qt's `~QApplication` only frees the native
  windows (`w->destroy(true, true)`, `qapplication.cpp:679-688` in Qt 6.8.3), not the `QWidget`
  objects. Only the recovery writer's thread is stopped (`Autosave::stop()` in `closeEvent`).
- **How it fails**: File > New Window (or Clone Window), open a large PDF in it, close that
  window, go on working in the first: the memory of the closed document is not given back, and
  each further window opened and closed adds its own. Closed windows also still take part in
  everything that goes through all windows (`QApplication::topLevelWidgets()` at
  `mainwindow.cpp:630`, `:673`, `:693`, `:1650`; these only pass settings on, so nothing goes
  wrong there). Nothing is lost; a long session with several windows just grows until QInk is
  quit: about 14 MB and four threads for every closed window even if it was empty (measured,
  Debug build), plus its document. Who meets it: users of New Window and Clone Window, every
  window opened for a recovery copy at start, and on macOS every file opened from the Finder
  while QInk runs (`QEvent::FileOpen` always makes a new window), which is the usual way to
  open files there; thirty PDFs opened and closed that way in a day keep thirty documents.
  At quit: the destructors that stop and join the worker threads (`~PageDrawQueue`,
  `~PdfRenderQueue`) never run in the application, only in the tests, so a draw worker or a PDF
  thread that is still working when `main()` returns goes on while Qt and the libraries' global
  objects are taken down (and a draw worker starting its next page calls
  `QCoreApplication::instance()->thread()` on a null pointer, `pagedrawqueue.cpp:138`). I could
  not make a worker busy at that moment (12 runs of a program that opens a large document,
  zooms and quits as `main.cpp` does all ended cleanly), so a crash at quit is a hazard by
  reading, not a proven effect.
- **Evidence**: `review/evidence/F-043/` (`tst_closed_window_stays.cpp`, `run.txt`): five windows
  made, shown and closed: `threads: 2 before, 26 with 5 windows open, 21 after closing them`,
  and `Actual (alive): 5, Expected (0): 0`. `tst_closed_window_memory.cpp`, `run-memory.txt`
  (added by the verifier): ten empty windows opened and closed beside one that stays, 147 MB
  more resident memory (14.7 MB each). `quit_leaves_windows.cpp`, `run-quit.txt` (added by the
  verifier): after the application object is destroyed, as at the end of `main()`, `the window
  is still alive, 4 threads`.
- **Why it happens**: a `QWidget` without a parent is deleted on close only with
  `Qt::WA_DeleteOnClose`; `closeEvent` ends with `event->accept()` and, for the last window,
  `QGuiApplication::exit(0)`.
- **Suggested fix**: `setAttribute(Qt::WA_DeleteOnClose)` in the `MainWindow` constructor, which
  also makes the queues' destructors run before the application object goes (the
  destructors already stop and join everything: `~PageDrawQueue` stops and waits,
  `~PdfRenderQueue` joins, `~Writer` finishes). Check first that nothing uses a window after its
  `close()`: `TabletApplication::exit` closes `mainWindows.last()` in a loop, `openFromSystem`
  and `offerRecovery` keep raw pointers, and `m_closeWhenRead` closes from inside
  `readInBackground`. Tests that close a window and look at it afterwards need `QPointer`s.
- **Test to add**: the evidence test in `tst_commands`: a window made, shown and closed is gone
  after the deferred deletions ran (`QPointer` is null), and the process has the threads it had.
- **Related**: ADR 0042 and ADR 0034 (the queues' destructors, which today run only at quit),
  CLAUDE.md section 4 (ownership). No duplicate in the other area files.
- **Format impact**: no
- **Verification**: holds, severity kept (low; it would be medium only if memory ran out in
  practice, which needs dozens of large documents opened in windows of their own in one
  session). Read `closeEvent`, the five places that make a main window (`main.cpp:25`,
  `mainwindow.cpp:1348`, `:2124`, `:2133`, `:2277`), `TabletApplication::exit` and
  `Autosave::stop`: nothing deletes a closed window, and two of the places say in a comment
  that closing does. Rebuilt and re-ran the evidence (5 of 5 windows alive, threads 2, 26, 21)
  and measured what an empty closed window keeps. Corrected: the draft said `~QApplication`
  deletes the windows at quit; it does not (Qt source read, and shown by `quit_leaves_windows`). Not measured: a closed window that showed a
  large PDF (closing a window with a freshly opened PDF asks whether to save, which my test did
  not answer).

## Questions of the brief, answered

- **Data races**: one found, F-041. Everything else I read hands data over under a mutex or
  through Qt's event queue, and the suite's 22 TSan reports with an instrumented Qt are all
  outside QInk's code (below).
- **Is the copy-on-write of `PageList` free of races** (`use_count()`): yes, by reading. A
  reference to a page of the live list can only be added on the window's thread (`share()`, or
  copying the `Document`), so a count of 1 seen there cannot grow behind its back; another thread
  can only drop references, which at worst makes `edit()` copy once more than needed, and the
  `std::atomic_thread_fence(std::memory_order_acquire)` in the not-shared branch orders the last
  reader's writes (the dirty rect) before the edit. Workers hold `shared_ptr<const Page>` in
  `PageDrawQueue::Entry` (released on the window's thread in `finish()` or `request()`), the
  writer holds whole `Document` snapshots (sent back to the window's thread to be freed,
  `recoverywriter.cpp:113-118`). What does not hold is "a shared page is never changed": F-041.
  *Verifier's spot-check, by reading:* `Document` has a defaulted move constructor
  (`document.h:40`), so the writer thread moves its snapshot into the call that sends it back
  and changes no count; a snapshot that is replaced or cancelled is freed under the writer's
  mutex by a call from the window's thread (`Writer::write`, `newGeneration`); the dirty rect
  is read and cleared only in `PageRenderer::renderDirty` (`pagerenderer.cpp:699`, `:709`), on
  the window's thread, and at load before the document is shown; the workers' static
  `PageRenderer::draw` (`:628-671`) and the `Page` copy constructor do not touch it. No stress
  test of `edit()` against a reader other than F-041's.
- **Stale results**: by reading, none gets through. `PageRenderer::take` drops a result whose
  generation (raised by `clear()`, `insertPage`, `removePage`, `movePage`) or settings (zoom,
  pixel ratio) are not the current ones; `PageList::thumbnailDrawn` checks generation, page
  revision (a process-wide counter, so a page of another document never matches), the selection
  stamp and the pixel size; `PdfRenderQueue` keys pictures by entry name, page and size.
  Not tested by me beyond the suite's own tests.
- **Shutdown**: *corrected by the verifier; the draft's answer was wrong.* The draft said that
  at quit `~QApplication` deletes the windows, so that `~PageDrawQueue` (stops and waits),
  `~PdfRenderQueue` (joins) and `~Writer` all run. It does not: `~QApplication` only calls
  `destroy()` on the top-level widgets, which frees their native windows
  (`qtbase/src/widgets/kernel/qapplication.cpp:679-688`), and the `MainWindow` objects made with
  `new` (`main.cpp:25` and the four places in `mainwindow.cpp`) are deleted by nobody. Shown
  by `review/evidence/F-043/quit_leaves_windows.cpp`: after the application object is gone the
  window is alive and three more threads exist. What does happen at quit: every window that
  closes stops its recovery writer in `closeEvent` (`Autosave::stop()`: saves are finished,
  the writer thread is joined), so no save or recovery copy is cut off; the read pool is waited
  for by a post routine; the draw pools' and the PDF queues' threads are neither stopped nor
  joined and end with the process. The destructors themselves are sound as far as read
  (`~PageDrawQueue` clears the waiting jobs, sets `stop` and waits; queued calls to a destroyed
  queue or writer are removed by `~QObject`), and `tst_drawing` runs them, but only tests and a
  future `WA_DeleteOnClose` (F-043) reach them. A thread still working when `main()` returns is
  a hazard by reading (see F-043); not reproduced.
- **Deadlocks**: none found by reading. The writer thread never waits for the window (its
  signals are queued); the window waits for the writer only in `Writer::finish()` (ADR 0032
  accepts one write). Password and size questions come from the reading thread by
  `Qt::BlockingQueuedConnection` while the window runs a local event loop, and if that loop ends
  early `BackgroundOpen::run` cancels and keeps handling events until the thread is done.
  `ReadThreads::run` is never called from one of its own pool threads (`PdfExport::write` runs on
  the `BackgroundOpen` thread).
- **Exceptions on worker threads**: see Design notes.

## TSan triage

Two runs of the whole suite exist. The first (`build-tsan`, Qt not instrumented) gave about
20,000 reports. I grouped an early part of it by top frames (9,878 reports, 76 groups): the
largest groups have `operator new`/`delete`, `malloc`/`free` and `memcpy`/`memset` on top, on
queued calls, pool tasks and events that Qt hands between threads under its own locks, which
TSan cannot see in a Qt built without it. I did **not** read those groups one by one: that run
is superseded by the second and should be treated as noise. The second run
(`build-tsan-qt`, Qt 6.8.3 itself built with TSan, so its locks and queues are seen) gives 22
reports in 4 groups over the whole suite (17 in `tst_commands` and `tst_commands_scaled`, 5 in
`tst_input`). I read both stacks of each:

| Group | Count | The two stacks | Verdict | Why |
|---|---|---|---|---|
| 0 | 17 (12 + 5 in `tst_input`) | `free` in glibc `tzset_internal` (`time/tzset.c:401`) under libzip's `zip_dirent_get_last_mod_mtime` under `Document::loadQInk` (`document.cpp:234`), main thread; against `malloc` in `strdup` under `QDateTime::currentDateTime()` under `Recovery::Writer::begin` (`recoverywriter.cpp:58`), writer thread | false alarm (glibc) | The block is glibc's own `old_tz` string. With `TZ` not set, `tzset_internal(1)` frees it and duplicates it again on every `tzset()` and `mktime()` call (`time/tzset.c:389` returns early only when `TZ` is set and unchanged; `:401` `free (old_tz)`, `:402` `__strdup`). Its only two callers, `__tzset` (`:547-560`) and `__tz_convert` (`:567-592`), hold glibc's `tzset_lock`, a lock inside libc that TSan does not intercept. libzip's `_zip_d2u_time` calls `mktime` (`zip_dirent.c:1137`, which calls `__tzset`, `time/mktime.c:541`); Qt's `qLocalTime` calls `tzset()` and then `localtime_r` under its own `environmentMutex` (`qtenvironmentvariables.cpp:370-385`), the "M0" of the report. No QInk object is involved; both QInk frames only ask for the time. |
| 1 | 2 | atomic read in `doActivate` under `QThread::started` on a new thread; against `malloc` in `QObjectPrivate::addConnection` under `QFileSystemModelPrivate::init` under `QFileDialog::getOpenFileName` under `MainWindow::openFile` (`mainwindow.cpp:1069`) | false alarm for QInk (inside Qt) | The thread is Qt's `QFileInfoGatherer`, which starts itself in its constructor (`qfileinfogatherer.cpp:51-54`); `QFileSystemModelPrivate::init` then connects to it (`qfilesystemmodel.cpp:2141-2148`) while the new thread emits `started`. The block is the signal vector `resizeSignalVector` allocates and publishes with `signalVector.storeRelaxed` (`qobject_p_p.h:188-205`); `doActivate` reads it with `loadRelaxed` and no lock (`qobject.cpp:4038-4054`). By design in Qt; TSan takes a relaxed store as no hand-over. QInk only calls `getOpenFileName`, and only the non-native dialog (offscreen, or a desktop without a platform dialog) has this thread. |
| 3 | 1 | plain read in the same `doActivate`, same allocation | false alarm for QInk (inside Qt) | Same pair as group 1, the word before it in the same block: the vector's `allocated` count, a plain read in `signalVector->count()` (`qobject.cpp:4042`), written before the vector was published. |
| 2 | 2 | atomic read in `doActivate` under the signal `Writer::saveProgress` emitted at `recoverywriter.cpp:168` on the writer thread; against `memset` in `QObjectPrivate::connectImpl` under `connect(m_writer, &Writer::saveProgress, ...)` in `Autosave::finishSaves` (`autosave.cpp:231`), main thread | false alarm for QInk (Qt's lock-free connection list) | Connecting to an object on one thread while another thread emits its signal is supported by Qt (`QObject::connect` is thread-safe; the new signal vector is published with a relaxed atomic store, which TSan does not take as a hand-over). The emitting side reads either the old or the new list. What QInk does here is legal; the save's result does not depend on whether this first progress signal reaches the dialog. Checked by the verifier: the connection has the dialog as its context, so the lambda runs on the window's thread; and the dialog (a local of `finishSaves`) is destroyed only when no save is left (`saveDone` with nothing pending, or `Writer::finish()`), so no progress signal is being emitted towards it then. |

None of the four is a race in QInk. The race of F-041 does not show in the suite because no test
edits a page while a snapshot of it is written with strokes whose lists are shared.

**Checked by the verifier (v03)** against the sources, not from memory: glibc 2.39
`time/tzset.c`, `mktime.c`, `localtime.c` (from the glibc mirror, tag `glibc-2.39`; the machine
has 2.39-0ubuntu8.13 and the report's `tzset.c:401:3` is exactly `free (old_tz);`), libzip
1.11.4 `lib/zip_dirent.c`, Qt 6.8.3 `qtbase`. I read one full report of each group (group 0 in
`tsanqt-tst_input.log`, where both stacks are whole) and recounted: 17 in the suite's log (12
group 0, 5 in `doActivate`) and 5 in `tst_input`'s own log. All four verdicts hold; the table's
reasons are corrected above (the draft had group 0 freeing on every `mktime`/`localtime` call
and explained it from memory: it is `tzset()` and `mktime()`; `localtime_r` alone does not).
Three things the draft did not say:

- **Nothing here sets `TZ` or uses the non-reentrant time functions.** `src/` and `tests/`
  contain no `setenv`, `putenv`, `qputenv`, `localtime(`, `gmtime(`, `ctime(`, `asctime(`,
  `tzset(` or `mktime(`. By their imported symbols, libzip uses `localtime_r` and `mktime`,
  qpdf `localtime_r` and `tzset`, poppler `localtime_r` and `timegm`, Qt Core `localtime_r`,
  `gmtime_r`, `mktime`, `tzset` and (for `qputenv`, which QInk never calls) `setenv`; none
  imports `localtime`, `gmtime`, `ctime` or `asctime`, so no static `struct tm` is shared by
  two threads. Not looked at: the platform plugins and image format plugins Qt loads at run
  time.
- glibc's `mktime` keeps one static guess, `localtime_offset` (`time/mktime.c:544`), which it
  reads and writes without a lock. Two threads in `mktime` at once (the window loading a file
  while a writer starts) do race on it; it is one machine word that the source calls "a guess
  at the offset of the result" (`mktime.c:314-316`: a wrong guess costs more conversions, not
  a wrong result), and TSan cannot see it (libc is not instrumented). Harmless as far as I can
  read; noted for completeness.
- Groups 1 to 3 are, read strictly, real unsynchronised reads inside Qt (a pointer published
  with a relaxed store and followed on another thread); they are Qt's design for emitting
  while connecting, work on every platform QInk supports, and are not QInk's to fix.

In the suite run with the instrumented Qt, `tst_input` did not finish: ctest reports it as
`Subprocess killed` after 134 s, in the middle of its tests and without a failure message (its
own later run, which the 5 reports above come from, finished and peaked at 8.9 GB of memory, so
the likely cause is memory, not a crash in QInk; I did not confirm it). The four other failed
tests of that run failed on TSan reports (exit code 66) or on wall-clock limits
(`emptyOverlayIsQuickToMake`, three `tst_drawing` tests).

My own repeated runs with the instrumented Qt (`build-tsan-qt/bin`, `TSAN_OPTIONS=halt_on_error=0:history_size=2`):
`tst_drawing`, `tst_recovery`, `tst_pdf`, `tst_xopp` three times each and `tst_fileformat` once:
0 TSan reports in all 13 runs.

## Format freeze candidates

None seen in this area.

## Design notes

- **Let the compiler keep ADR 0040's promise.** The ADR says the compiler makes every change go
  through `edit()`. It does not: a `const Page` gives out elements that are not `const`, and
  two of `Element`'s virtual functions that only read (`toXml`, `containedInPolygon`) are not
  `const`. F-041 is what slipped through. With `const` elements from
  a `const` page, the next such slip is a compile error instead of a race.
- **Exceptions on worker threads.** Only the qpdf part of `PdfExport::write` catches
  (`pdfexport.cpp`, `catch (const std::exception &)`). A `std::bad_alloc` (or anything else)
  thrown in a read-pool task (`ReadThreads::run`: `readPiece`, `notesOf`), in the function
  `BackgroundOpen` runs, in `PdfRenderQueue::run` (a `std::thread`), in `PageDrawQueue::work` or
  in a writer job ends the whole application with `std::terminate`. On the window's thread that
  is no different, but opening, exporting and saving a very large document are exactly where a
  big allocation fails, and there the other windows and their unsaved work go down with it. A
  `try`/`catch` at the top of those jobs that fails the one operation ("not enough memory to open
  this file") would be cheap. Not proven by a test (I did not inject allocation failures).
- **The password prompt is asked while a lock is held.** `readPagePart` (`document.cpp`) holds
  `reading.pdfsLock` across `Pdf::open(..., reading.prompt)`, so while the user types a password
  every other pool thread that needs a PDF waits. No deadlock (the prompt runs on the window's
  thread, which holds no lock), only idle threads; taking the prompt out of the lock would need
  a second look-up after it.
- **`PdfRenderQueue::run` destroys poppler documents under `m_mutex`** (`std::erase_if(readers, ...)`):
  the window's thread can wait in `request()` for as long as closing a large PDF takes.
- **`unshared()` in `text.cpp`** (ADR 0041) makes a font of its own with
  `own.fromString(font.toString())`. If `fromString` fails (I did not find an input that makes
  it fail), `own` stays a default font that shares the application font's data; the ADR's
  reason for the copy would then not hold for that text. Unverified, noted only.

## Notes for other areas

- **Tests**: under TSan's slowdown three `tst_drawing` tests failed in each of my three runs:
  `closingWhileAPageIsDrawnIsQuick` (`timer.elapsed() < 200`: 233, 256, 279 ms),
  `penIsNotHeldByAThumbnail` and `erasingRightAfterAZoomTurnsThePageSharp`. They assert
  wall-clock times; they say nothing about threads, but they will also fail on a slow CI machine.
  (The main session saw the same, and `TestInput::emptyOverlayIsQuickToMake`.)
- **Tests / Format freeze**: `TestFileFormat::qinkWriteReportsProgress` failed once in my TSan
  run at `tests/tst_fileformat.cpp:806`, which compares two archives made one after the other
  byte for byte: they differed only in the ZIP entries' time stamp (`...\x9C\xB4\x92]...` against
  `...\x9D\xB4\x92]...`, the next 2-second step). So the test is flaky whenever the two writes
  fall on either side of a 2-second boundary, and a `.qink` file's bytes depend on the clock:
  saving the same document twice gives two different files.
- **Canvas**: `pagedrawqueue.cpp:138` calls `QCoreApplication::instance()->thread()` on a worker.
  That is null once the application object is gone. *Corrected by the verifier:* in the
  application the queues are **not** destroyed before that (the windows are never deleted,
  F-043), so a worker that takes its next page after `~QCoreApplication` has cleared the
  instance dereferences null. It needs pages still waiting to be drawn when `main()` returns;
  not reproduced in 12 tries.
- **Saving and loading**: when the autosave is stopped (the window is closing), `Autosave::save`
  (`autosave.cpp:113-126`) turns the document into a file on the window's thread, with no
  progress shown; and it detaches stroke lists like the writer does (F-041), there on the
  thread that owns them.
- **UI**: F-043's closed windows are still reached by the loops over
  `QApplication::topLevelWidgets()` (`mainwindow.cpp:630`, `:673`, `:693`, `:1650`).

## Not covered

- Read only in part: `src/app/canvas/widget.cpp` (lines 980-2585 not read: the zoom, settle and
  pixel-ratio paths that ask the queues for pages), `src/app/ui/mainwindow.cpp` outside the
  ranges listed, `src/core/formats/recovery.cpp` and `xopp.cpp` outside the ranges listed. Not
  read: `src/app/panels/savedlist.cpp`, `snippetstore.cpp`, `src/core/model/selection.cpp`,
  `strokeoutline.cpp`, `src/core/formats/gzip.cpp`.
- The first TSan run (Qt not instrumented, about 20,000 reports) was not triaged group by group;
  see "TSan triage".
- Stale results, shutdown and deadlocks were judged by reading and by the suite's own tests under
  TSan. I wrote no stress tests of my own for: destroying a `Widget`, `PageDrawQueue` or
  `PdfRenderQueue` with work queued; replacing the document with results in flight; a PDF export
  while the same pages are drawn; two documents sharing pictures, fonts and PDF sources painted
  on several threads. The usage budget ran out before these.
- `tst_commands`, `tst_commands_scaled`, `tst_input` and `tst_input_scaled` under TSan with the
  instrumented Qt were run once by the main session only (I triaged their reports); `tst_fileformat`
  once by me; no ASan runs of lifetime scenarios beyond the F-041 evidence.
- Linux only: nothing was run on macOS or Windows, where thread priorities, the native file
  dialog and the frame clock differ.

Added by the verifier (v03), so that the final report can say it plainly:

- **Nobody read the files listed above as not read or read in part**; the verifier read only
  what the two findings, the triage and the spot-checks needed (listed under "Files read").
- **Nobody triaged the first TSan run** (Qt not instrumented, about 20,000 reports, 76 groups in
  the part that was grouped). It is set aside as noise on the strength of the second run only.
- **Of the four "answered by reading" claims, two were re-checked**: shutdown (found wrong and
  corrected, see "Shutdown" and F-043) and the copy-on-write of `PageList::edit` (holds, by
  reading). "No stale result gets through" and "no deadlock" rest on the reviewer's reading
  alone, with no stress test by anyone.
- **What happens at quit in the application is tested by nothing**: the suite destroys its
  windows, the application never does. A crash at quit while pages are being drawn or a PDF
  page is being rendered is possible by reading and was not reproduced (12 runs of
  `/opt/qink-review/scratch/v03/src/quit_while_drawing.cpp`, a scratch program not kept as
  evidence: no worker was busy when `exec()` returned).
- **F-041**: not shown in a run: garbage actually written into a file (the crash in the next
  write was shown instead), effect (3) on a painting thread, and the two-window case with the
  windows' own timers (the evidence starts both writers in the same instant). The odds per
  write in the application are an estimate, not a measurement.
- **F-043**: the memory kept by a closed window that showed a large PDF was not measured.
- **TSan with the instrumented Qt**: in the suite run `tst_input` was killed after 134 s
  (probably memory) and finished only in its separate run; the verifier re-ran under it only
  the F-041 evidence. Qt's platform and image plugins were not checked for time or environment
  calls.
- Exceptions on worker threads (Design notes) were not tested by anyone.

## Dropped after verification

None. Both findings hold (F-041 high, F-043 low, severities unchanged). Corrected rather than
dropped: the draft's answer on shutdown, one reason in the TSan table, and what a torn stroke
leads to in F-041.
