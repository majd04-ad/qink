# 35. Opening files on a thread of their own

- Status: Accepted; Cancel is heeded within a page too since ADR 0047
- Date: 2026-12-11
- Amended by: ADR 0047 (Cancel is heeded within a page, and "Stopping…"
  shows if that takes long)

## Context

Opening a large file (a `.qink` of thousands of pages, a long PDF, a
Xournal++ document) read it on the main thread. The window was not
painted, did not answer, and the desktop could offer to end QInk. Saving
already ran on a thread (ADR 0033); opening did not.

## Decision

**Reading runs on a thread** (`BackgroundOpen`). File › Open, Import
Xournal++, Insert PDF… and restoring unsaved work read the file on a
`QThread` while a local event loop keeps the windows painted. What was
read is then shown on the main thread, as before.

**Progress, and Cancel.** The readers (`loadQInk`, `loadXOJ`,
`loadXopp`, `Pdf::open` and `inspect`) report through a
`LoadProgress`: a fraction of the whole, split into parts (reading the
file, unpacking, parsing), and a flag they check between pages. After
500 ms an "Opening <name>…" dialog shows how far it has come, with
Cancel. A file that opens sooner shows nothing. Once shown, the dialog
stays at least 300 ms, and never comes back after Cancel. A cancelled
read leaves the window as it was and says nothing, as a password not
given does.

**Passwords are asked on the main thread.** The reading thread waits
for the answer (`BlockingQueuedConnection`). The progress dialog shows
first, so the prompt opens above it.

**Every window waits.** While a file is read, QInk's windows take no
input: the dialog is application-modal and, until it shows, an
application event filter drops input to them. What was drawn meanwhile
would otherwise be lost to the file opened. A second read asked for
meanwhile is refused. A file the system asks QInk to open (macOS) waits
for the read under way.

**Closing and quitting.** Closing a window while it reads stops the
read, then closes the window. Quitting stops at that window, as Cancel
in the save question does. If the application quits anyway, the read is
cancelled. A password it asks meanwhile is answered with none, so the
thread is never left waiting for good.

**The document is moved, not copied.** `Page` and `Document` gained
moves, and the canvas and editor take the document by value. Showing
what was read no longer copies every page. Measured on a large
document: from over half a second to a few milliseconds. The readers'
list of pages no longer copies pages as it grows.

Set aside:

- `QtConcurrent`: one more Qt module for one thread and one future.
- Callbacks when reading ends, in place of a local event loop: every
  caller of `loadFile` (open, recovery, the system's requests, the
  tests) expects an answer, and would need rewriting.
- A progress bar in the window: the window must not take input
  meanwhile, which a modal dialog already says.

## Consequences

- A read of 500 to 800 ms ends up to 300 ms later, so its dialog is not
  a flash.
- Opening a PDF inside a `.qink` shows no progress of its own: its pages'
  sizes are read in one stretch, and it can only be cancelled after that.
- One file is read at a time, in all windows.
- Tests: `tst_fileformat`, `tst_pdf` and `tst_xopp` (progress and
  stopping in each reader), and `tst_commands` (the thread, the
  password on the main thread, Cancel, the dialog's timing, input while
  reading, closing and quitting while reading, recovery).
