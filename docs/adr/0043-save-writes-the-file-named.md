# 43. Save writes the file that was named, and asks if it changed

- Status: Accepted
- Date: 2026-12-23

## Context

A document knew its file only as a folder and a name up to the last dot,
and Save always wrote `<folder>/<name>.qink`. Notes named "Math 1.1" and
"Math 1.2" were both "Math 1" and replaced each other. Saving `notes.moj`
replaced a `notes.qink` beside it, and so did saving the restored copy of
an imported `notes.xopp`. Nothing noticed either that a file had changed
since it was opened: with one file in two windows, or in a synced folder,
the later save threw the other's work away without a word.

## Decision

**A document keeps the whole name of its file** (`Document::fileName`),
and Save writes that file and no other. The title still shows the name
without the suffix.

**Only `.qink` files are written.** Save As completes any other name with
`.qink` ("Math 1.1" becomes `Math 1.1.qink`), and asks before the name so
completed replaces a file, as the dialog asked about another name or not
at all. A `.moj` file is only read: its first Save asks for a name, as
for an imported document. A restored copy is bound only to a `.qink` or
`.moj` original; the restored copy of an import is untitled, as the
import was.

**Save asks before it replaces a file that changed.** The size and time
of the file are noted before it is read and after each save. If they
differ when saving, QInk asks: overwrite, save as, or cancel. If only the
time differs, the SHA-256 the recovery writer took of the file (ADR 0032)
decides, so that a copy put back unchanged is not asked about. A file
that is gone is written again without a question.

**A file that is open is not opened twice.** Opening it again brings its
window to the front. This holds within one running QInk; a second QInk
process is covered by the question above.

Set aside:

- A lock beside the file: sync tools would carry it to other computers,
  and one left by a crash would have to be told from a live one.
- Watching the file while it is open: the question matters only when
  saving, and watching is unreliable on network folders.
- Comparing the hash at every save: large files would be read again each
  time. A change that keeps size and time to the millisecond is missed.

## Consequences

- Save As proposes the document's own name and folder if it has them.
- The check and the write are not one step: a change made by another
  program in the moment between them is still replaced.
- Tests: `tst_commands` (names with dots and other suffixes, `.moj`,
  files changed on disk and in another window, opening twice, a restored
  import), `tst_fileformat` (the name kept whole).
