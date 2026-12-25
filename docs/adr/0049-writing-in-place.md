# 49. Writing a file in place without losing it

- Status: Accepted; the new content of a save lies in a file of the recovery
  folder first since [ADR 0051](0051-files-written-as-they-are-made.md)
- Date: 2026-12-24

## Context

A file is written beside the old one and takes its place once complete
(`QSaveFile`, ADR 0031). That needs a file to be made in the folder. Where
none can be (a shared folder with rights per file, a server that refuses new
files, a single file handed into a sandbox), QInk wrote into the file itself,
with `QSaveFile::setDirectWriteFallback`: the file was emptied as it was
opened, and a write that stopped part way (a full disk, a share gone, a
crash) left the document neither old nor new. Export PDF did the same.

Refusing such a save would be safe too, but takes away saving where it
worked.

## Decision

`replaceInPlace` (`src/core/formats/safewrite`) writes over an existing file:

1. The old content is read into memory; if it cannot be, nothing is written.
2. What makes the file longer is written first. A disk too full for it shows
   here, and the file is cut back to what it was.
3. The rest is written over, the file cut to its new size, and all of it
   flushed to the disk (`fsync`), as a share may tell only then that it had no
   room.
4. If anything fails, the old content is written back.

**A crash meanwhile** is what this cannot undo. So a window's save writes a
recovery copy (ADR 0032) of the document first, and removes it once the file
is whole, or has its old content again and no copy was there before. The next
start offers it like any other copy.

**Export PDF** writes to a temporary file where it cannot write beside, then
goes the same way: a failure or a Cancel part way leaves the PDF that was
there.

`setDirectWriteFallback` is not used any more. In place is tried whenever no
file can be made beside an existing one, whatever the reason and the system.

## Consequences

- A save in place holds the old file in memory for its time, and writes the
  document twice. Only saves that must go this way pay it.
- An export in place is not kept in a recovery copy: a crash in its last
  moment leaves half a PDF, which can be exported again.
- A device or a pipe is not written to. It was, by accident.
