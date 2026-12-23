# 44. Closed windows are deleted by the application object

- Status: Accepted
- Date: 2026-12-23

## Context

No main window was ever deleted. A closed one kept its document, its page
pictures and four threads until QInk quit, about 14 MB even when empty.
At quit nothing ended the threads drawing pages: they went on while Qt's
own objects were destroyed, and a window closed within half a second of
opening a document, zooming or changing page ended in a segmentation
fault.

`Qt::WA_DeleteOnClose` would delete a window as soon as control is back in
any event loop, also one run by a dialog the window itself waits for. The
system can close all windows at any time, and some twenty functions of
`MainWindow` wait in a dialog: each would go on in a deleted window.

## Decision

**A closing window hands itself to `TabletApplication`**
(`windowClosed`), which owns the main windows (`addWindow`). It deletes
closed ones from a timer, and only when no event loop runs inside the main
one (`QThread::loopLevel`); otherwise it looks again a moment later. So a
function that waits in a dialog finds its window when it goes on.

**The rest are deleted before the application object goes**, in its
destructor. A window's draw queues stop and join their threads as they are
destroyed, so none runs when `main()` returns.

**`TabletApplication::run`** has what was in `main()`, so that a test can
run QInk from start to end.

## Consequences

- A window's memory and threads are given back when it closes.
- Code that keeps a pointer to another main window across event loops
  needs a `QPointer`.
- Quitting waits for the element or PDF page being drawn, some
  milliseconds.
- Windows made by tests on the stack are not the application's, and are
  left alone.
- Tests: `tst_quit`, a program whose exit status `ctest` checks: quitting
  while pages are drawn, a second window closed, and one closed under a
  dialog of its own.
