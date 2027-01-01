# 33. Save writes the file in the background

- Status: Accepted; exports are written on a thread too since ADR 0041;
  New, Open and import no longer wait for a save, as they open a tab (ADR 0063)
- Date: 2026-12-08

## Context

Save turned the document into a `.qink` file on the main thread: XML,
deflate and the write, about a second for 30 dense pages. The window
stood still meanwhile, and the pen with it. A failed Ctrl+S said
nothing. ADR 0032 gave each window a thread that writes recovery copies
from a snapshot of the canvas; a save needs the same.

## Decision

**Saves go to the recovery writer's thread.** Ctrl+S, Save As and the
toolbar's Save finish the text being typed and the selection, take a
snapshot (`Widget::snapshot`, about a millisecond), and hand it to the
window's `Recovery::Writer` (`save`), which writes it as Save always did
(`Document::qinkFileData`, `writeFileSafely`). The same thread, not a
second one: its jobs run in the order asked, so the recovery copy that a
successful save removes goes only after the file is written, and the
copy's description names the new file only after it exists.

**Saved only once written.** The document is named after the new file at
once, the status bar says **Saving…**, and the modified mark and
**Saved** change only when the writer reports the file written. Every
save asked for is written, in order. Each carries an id to its result,
and results are taken one at a time, so nothing set off by one result
can pair another with the wrong save.

**Changes made during the write** are not in the file: the document
stays unsaved, and the undo history keeps no clean point
(`QUndoStack::resetClean`), since the point the file holds cannot be
named to the undo stack. Undone back to the old file meanwhile, the
canvas, which is then in no file, gets a copy again at once.

**A failed save** is told, naming the file, in a box that opens without
blocking and waits until the pen is up. The document keeps its changes
and its copy. If no later save is under way, it gets back the file it
was last opened from or saved as; a later save that works keeps its own
name.

**Waiting.** Close, New, Open and import first wait for saves under way,
so a Ctrl+S just before them is not asked about again. Save in their
question waits for the file (`SaveWait::Yes`): if it fails, the window
stays. A result arriving after another document took the canvas only
tells how it went.

Set aside:

- A second thread for saves: the order between the save and the copy's
  removal would need locks across threads.
- Writing only the newest of several saves: a Save As to another file
  would be lost, and repeated saves are rare.
- Marking the document saved when asked and undoing that on failure:
  the window would say Saved for a file not yet on disk.
- Showing the failure in the status bar only: a lost save must not pass
  unseen.

## Consequences

- Saving never holds up the pen; Close, New and Open still wait for a
  save under way, as long as the write takes.
- The status bar has a third state, Saving…, for about a second on large
  documents.
- Exports (PDF, Xournal++) are still written on the main thread.
- Tests: `tst_recovery` (saves on the thread, in order with copy jobs,
  kept through remove and begin, failures, results in order, the
  snapshot freed on the main thread), `tst_commands` (Saving…, changes
  during a save, undo during a save, failures and names given back with
  one save or several, a document gone, the warning after the stroke,
  close and its question waiting, a save after copies stopped).
