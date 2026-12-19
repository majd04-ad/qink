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
