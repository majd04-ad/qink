# F-043: a closed main window is never deleted

Reviewed commit `263abef`. One Qt Test program linking `QInkApp`.

- `tst_closed_window_stays.cpp`: makes five main windows as `MainWindow::newWindow()` does
  (`new MainWindow()`, `show()`), closes them, lets deferred deletions run, then counts the
  windows still alive and the threads of the process (Linux: `/proc/self/task`).
- `run.txt`: its output in a plain Debug build.

## Rerun

Copy the file into `tests/`, add `qink_add_test(tst_closed_window_stays QInkApp)` to
`tests/CMakeLists.txt`, build, and run:

```
QT_QPA_PLATFORM=offscreen build/bin/tst_closed_window_stays
```

Expected wrong output:

```
QINFO  : ... threads: 2 before, 26 with 5 windows open, 21 after closing them
FAIL!  : TestClosedWindowStays::closedWindowIsDeleted() Compared values are not the same
   Actual   (alive): 5
   Expected (0)    : 0
```

Only the five writer threads end (`Autosave::stop()` in `closeEvent`). After the fix no window
is alive and the thread count is back where it was (the draw pools' idle threads may take
their 30 s to go: wait for them or compare without them).

## How much stays (added by the verifier)

`tst_closed_window_memory.cpp` (`qink_add_test(tst_closed_window_memory QInkApp)`, Linux only):
one window stays open, ten empty ones are opened and closed, and the resident memory is read
after each. `run-memory.txt`: about 14 MB more for every closed empty window (Debug build,
offscreen). A window that showed a document keeps that document too (its PDFs' bytes, the
pictures of its pages, two PDF threads).

Verified by v03: `tst_closed_window_stays` rebuilt and rerun on the reviewed commit, same output
as `run.txt` (5 alive; threads 2, 26, 21).

## At quit as well (added by the verifier)

`quit_leaves_windows.cpp` is a program with its own `main()` that does what `src/main.cpp` does
(`TabletApplication`, `new MainWindow()`, `exec()`), closes the last window and lets the
application object be destroyed. Build it as an executable linked with `QInkApp` (for example
`add_executable(quit_leaves_windows quit_leaves_windows.cpp)` and
`target_link_libraries(quit_leaves_windows PRIVATE QInkApp)` in `tests/CMakeLists.txt`) and run
it with `QT_QPA_PLATFORM=offscreen`. `run-quit.txt`: after `~QApplication` the window is still
alive and three threads besides the main one are still there. Qt's `~QApplication`
(`qtbase/src/widgets/kernel/qapplication.cpp:679-688` in 6.8.3) only calls `destroy()` on the
windows, which frees the native window; it does not delete the `QWidget`. So `~PageDrawQueue`
(stop and wait), `~PdfRenderQueue` (join) never run in the application, only in the tests.
