# 32. Unsaved work is kept in recovery copies

- Status: Accepted; each document open in a tab has a copy and a writer thread of its
  own since ADR 0063
- Date: 2026-12-08

## Context

Until now a crash, a kill or a power cut lost everything since the last
Save. Note-taking apps answer this in two ways: OneNote, GoodNotes and
Apple Notes have no Save at all and keep the document itself always
current; Word, LibreOffice, Krita and Xournal++ keep Save and write a
recovery copy beside it. A document that saves itself changes the user's
file without being asked: a scribble on an old lecture lands in the file,
a sync tool uploads every pause, and Save as a moment of decision is gone.
Xournal++'s own autosave shows the other risks: copies deleted on
Discard or when the file is opened again, and never offered after a kill.

## Decision

**Save stays; a copy is kept behind it.** Ctrl+S, Save As, the modified
mark (Saved, Unsaved, New) and the Save / Discard / Cancel question on
close behave as before. While a document has unsaved changes, new
documents included, QInk keeps a full `.qink` copy of it, written as Save
writes (`Document::qinkFileData`, `writeFileSafely`), in the data
folder's `recovery/` (`~/.local/share/QInk/recovery` on Linux).

**Names, descriptions, locks** (`core/formats/recovery`). A copy is named
`<session start> <document name or Untitled> <8 random hex>.qink`: a
random part, not a process ID, which Flatpak sets to 2 for every
process. Of a long document name only the first 150 bytes are used, as
file systems take 255 bytes a name. Beside it a `.json` description (version 1) names the file the
document was opened from or saved as, that file's size, modification time
and SHA-256 at the time, and when the copy was written; a description
from a newer QInk is not read. A `QLockFile` (`.lock`, never stale by
age) is held while a window keeps the copy: a copy whose lock is free is
a leftover. A QInk that offers a leftover, or shows one it restored, holds
its lock too, so that a second QInk started after a crash does not offer
the same work.

**When.** 3 seconds after the last change (a stroke, an edit, every key
typed into a text), and when changes have gone on for 45 seconds without
a pause, at the next change; also when the window loses focus. Never
while the pen is down: a stroke, shape, lasso, drag or erasing; a copy
due then is written when it ends. But a window that is left or hidden
writes at once whatever is under way, as the end of a stroke may be lost
with it; hidden, it also ends the stroke. Nothing new runs in the pen path.

**How** (`core/formats/recoverywriter`, `app/ui/autosave`). The main
thread only takes a snapshot: a copy of the document (0.5 to 1.6 ms for
30 dense pages, as strokes share their points until changed), with the
selection's elements on their page and the text being typed, the canvas
left as it is. A `QThread` per window turns it into XML, deflates it and
writes it (about 1 s for those 30 pages); snapshots wait in one slot, a
newer one replacing the one waiting, so only the newest is written and
at most two are held; the one written is freed back on the main thread.
Removing, discarding and starting a new document begin a new generation:
what was asked before is never written after them. Each write carries
the number of changes it holds, so a late write never counts newer work
as kept.

**Its life.** Save removes the copy, as does undoing back to what was
saved; a save that fails asks for the copy again. Discard moves it, as it
is, to `recovery/discarded/`, once the document goes (not if opening
another file is then cancelled). It is not brought up to date, and a copy
being written is stopped, so that the window closes at once: the
discarded copy may lack the last strokes, or not exist if none was
written yet. A restored leftover no copy of the window's own has replaced
is moved there instead. A copy opened from `recovery/` or below opens
untitled and unsaved, as QInk empties that folder: Save asks where.
Discarded copies are deleted a week later, with what a crash left half
written. Files of other kinds beside the copies stay: a later QInk may
keep them there. A closing window waits for its writes, then its thread ends.

**Offering it.** At start, the leftovers are listed (name, file or "never
saved", when written): Restore opens each in a window (the first in the
empty first window), Discard moves them to `discarded/`, Later keeps them.
Opening a file with a leftover asks first: Yes, Discard Them, or Keep for
Later (also Esc). A restored document is unsaved; it keeps its file only
if that file's size, time and SHA-256 are as described, so that Save never
overwrites a newer file; otherwise Save asks where. The leftover is
removed once the window's own copy holds it, or it is saved or discarded,
and is not offered again meanwhile. A copy that cannot be read is said so
and kept.

**When copies fail** (a full disk, a folder that cannot be written), a
message box says so the first time in a window, never while the pen is
down, and **No recovery copy** stands in the status bar for as long as
copies fail and work is unsaved.

Set aside:

- Saving the user's file continuously, as OneNote does: QInk is
  file-based, its files sit in folders that sync tools watch, and a
  change kept without Save could not be undone across sessions.
- Copies beside the document: a read-only or synced folder would get
  them, and the user would see them.
- The cache folder: systems empty it.
- Writing on the main thread: 300 to 600 ms of XML and as much of deflate
  for a large document would stop the pen.
- Qt Concurrent: a new dependency for one thread.
- Writing only what changed, or pictures once per hash: full copies are
  simple and fast enough now; PDFs (roadmap 14) may need it.
- A copy kept after Save (versions): Save is the decision.

## Consequences

- At most the last few seconds of work are lost to a crash; at worst the
  last 45 seconds of continuous writing.
- QInk writes its data folder every few seconds while you work: a full
  copy each time, about 2 MB for a large document.
- Known limit: `QLockFile` judges a dead owner by process ID and host. A
  Flatpak QInk, where every process ID is 2, would see a crashed run's
  lock as its own process's and not offer the copy until it is restarted
  under another ID. QInk ships no Flatpak today.
- Tests: `tst_recovery` (copies, descriptions, locks, leftovers, pruning,
  the writer's order, slot and generations, freeing on the main thread),
  `tst_fileformat` (a document's bytes without saving it), `tst_commands`
  (the snapshot; when copies are written; Save, Save As, undo, Discard,
  New, Open cancelled, Clone, close; restoring, offers on open and at
  start, unreadable copies). Each test process keeps its copies in a
  folder of its own (`Recovery::setDefaultFolder`).
