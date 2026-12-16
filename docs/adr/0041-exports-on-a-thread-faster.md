# 41. Exports on a thread, faster

- Status: Accepted
- Date: 2026-12-16

## Context

Export PDF of the stress file A (5,421 PDF pages, 1.17 million strokes)
took 292 s, all of it on the GUI thread: the window did not repaint, and
could not be cancelled. A profile showed where the time went:

- Qt drawing the notes and compressing them: more than half;
- qpdf decoding the notes Qt had compressed and compressing them again,
  to make each page's notes a form XObject: a third;
- the whole export held in memory, then written.

Export Xournal++ was also written on the GUI thread. ADR 0033 says so
("Exports (PDF, Xournal++) are still written on the main thread"); that
line no longer holds.

## Decision

**The notes are laid over as Qt compressed them.** Each page's notes
become a form XObject whose stream is Qt's content stream, copied raw
with its filter, resources and transparency group. Nothing is decoded
or compressed twice.

**The notes are drawn on threads**, in pieces of 200 pages, each piece a
`QPdfWriter` of its own on the `ReadThreads` pool (ADR 0039). The pool
threads only draw. Every qpdf object is made and used on the exporting
thread.

**Pictures are stored once.** Each piece stores the pictures its pages
show. The same picture in several pieces is several copies of the same
bytes. When the pieces are joined, a picture whose bytes and dictionary
equal one already seen is replaced by it, so the export holds each
picture once, as one `QPdfWriter` stored it.

**Text draws with a font of its own.** Copies of a text share Qt's font
internals, which Qt changes unguarded as it draws. A page is now drawn
on several threads at once (an export's pieces, the window), so
`Text::paint` and `Text::textRect` use an unshared copy of the font.

**qpdf writes straight to the file**, through a pipeline into a
`QSaveFile` that takes the file's place once complete. Where no file can
be made beside it (a read-only folder, the file itself writable), the
file is written in place, and opened only when qpdf starts writing.

**Exports run on a thread** with the progress dialog of opening (ADR
0039, `BackgroundOpen`), saying "Exporting <name>…", from a snapshot of
the document (pages shared, ADR 0040). The windows wait, as they do
while a file opens. **Cancel** leaves no file, and a file of that name
as it was; a Cancel that comes after the last point an export can stop
at is no Cancel: the export is written and says so. Export Xournal++
asks whether to write a document too large to open again on the main
thread, between two runs. It compresses the `.xopp` before it touches a
file, stopping there on Cancel, so that only the writing of the two
files is past the last point it can stop at. Progress for PDF: drawing 0–60 %, laying over
60–70 %, qpdf writing 70–97 %, the file complete at 100 %.

## Measured

On the stress files, this machine:

| | Before | After |
|---|---|---|
| Export PDF of A | 292 s, peak 7.2 GB, 1.29 GB file | 44 s, peak 6.7 GB, 1.28 GB file |
| Export PDF of C (no notes) | 15.3 s, peak 4.1 GB | 16.7–17.4 s, peak 3.8 GB |

The export of C, a 175 MB PDF with no notes, is about 1.5 s slower. The
peak memory of A fell by 0.5 GB, not by the 2.5 GB the plan expected:
the pieces are all held until qpdf has joined them.

## Set aside

- qpdf on several threads: a `QPDF` is not thread-safe.
- Drawing the notes with something other than Qt: a second renderer
  whose output would have to match the canvas.
- Writing pieces to temporary files to lower the peak: more disk
  traffic, and the memory a document of this size needs anyway.

## Consequences

- An export no longer holds the window up, and can be cancelled.
- A page is drawn on several threads at once: anything `Element::paint`
  reaches must be safe for that. Painting is const (ADR 0040); text
  draws with its own font.
- An exported PDF embeds a font subset per piece: a little larger than
  one piece would make it.
- Tests: `tst_fileformat` (`exportedNotesAreCompressedOnce`,
  `exportedPdfPagesLookTheSame`, `pdfExportOnThreadsMatchesOneThread`,
  `pdfExportCancelsWithoutAFile`, `pdfExportReportsProgress`,
  `pdfExportFailureLeavesNoFile`, `exportedPicturesAreStoredOnce`,
  `pdfExportWithoutThreadsIsOnePiece`, `pdfExportIsCompleteAtItsEnd`,
  `cancelledExportLeavesTheFileAsItWas`,
  `textSharedByManyPagesExportsOnThreads`, `gzipCompressReportsAndStops`), `tst_xopp`
  (`exportCancelledAfterThePdfBesideLeavesNoFile`), `tst_commands`
  (`exportPdfShowsProgressAndCancels`, `exportWhileEditingIsRefused`,
  `exportXournalppShowsProgressAndCancels`,
  `backgroundExportFinishedCountsOverCancel`).
