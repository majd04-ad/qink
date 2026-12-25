# 41. Exports on a thread, faster

- Status: Accepted; how a file is written in place changed with
  [ADR 0049](0049-writing-in-place.md), and a `.xopp` is written as it is
  made since [ADR 0051](0051-files-written-as-they-are-made.md)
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

The speed work of ADRs 0038–0041 on the stress files (A: 5,421 PDF
pages, 1.17 million strokes; C: a 17,151-page PDF, no notes; E: A
without pictures, also as `.xopp`), this machine, offscreen. Before:
master 9b935d6 (2026-12-14); after: master 621d3ec (2026-12-16). Each
is the lower time of two runs, with the peak of that run. GB = GiB.

| Operation | File | Before | After | Change | Target | Met |
|---|---|---|---|---|---|---|
| Open `.qink` | A | 35.1 s / 5.32 GB | 6.2 s / 3.32 GB | −82 % / −38 % | ≤ 10 s, ≤ 3.6 GB | yes |
| Memory held after opening | A | 2.30 GB | 2.12 GB | −8 % | not higher | yes |
| Open `.qink` | C | 2.6 s / 853 MB | 2.6 s / 725 MB | −2 % / −15 % | not slower | yes |
| Open `.qink` | E | 25.9 s / 3.09 GB | 5.2 s / 1.68 GB | −80 % / −46 % | not slower | yes |
| Open `.xopp` | E | 26.8 s / 2.65 GB (held 974 MB) | 4.8 s / 1.68 GB (held 988 MB) | −82 % / −37 % | < Xournal++'s 12.8 s | yes |
| Draw densest page ×1 / ×2 / ×4 | A | 688 / 1596 / 2345 ms | 680 / 1007 / 1846 ms | −1 / −37 / −21 % | not slower | yes |
| Draw dense-zone page ×1 / ×2 / ×4 | A | 139 / 206 / 328 ms | 138 / 205 / 324 ms | −1 / 0 / −1 % | not slower | yes |
| Draw ordinary PDF page ×1 / ×2 / ×4 | A; C | 11 / 21 / 40; 0 / 0 / 1 ms | 11 / 23 / 44; 0 / 1 / 4 ms | +0–4 ms | not slower | within noise |
| Draw stroke / picture catalogue ×1 / ×2 / ×4 | A | 33 / 77 / 134; 88 / 316 / 605 ms | 35 / 82 / 133; 91 / 269 / 641 ms | −15 to +6 % | not slower | within noise |
| Draw PDF under pages ×1 / ×2 | A; C | densest 125 / 33, zone 125 / 29, ordinary 82 / 38; C 4 / 116 ms | 125 / 32, 119 / 27, 83 / 36; C 149 / 41 ms | — | not slower | yes (C: same sum) |
| Select all of densest page | A | 21 ms | 20 ms | −5 % | not slower | yes |
| Put them back | A | 187 ms | 4 ms | −98 % | ≤ 50 ms | yes |
| Snapshot (copy + free) | A | 188 ms | 0 ms | −100 % | ≤ 10 ms | yes |
| Save | A | 94.4 s / 4.11 GB / 525,826,945 B | 30.9 s / 4.16 GB / 530,353,471 B | −67 %, size +0.9 % | ≤ 35 s, size within 2 % | yes |
| Save | C | 0.28 s / 129,067,347 B | 0.29 s / 129,068,962 B | +3 % | not slower | within noise |
| Recovery copy | A | 91.3 s / 4.06 GB / 499,161,794 B | 32.2 s / 4.12 GB / 503,688,320 B | −65 % | ≤ 35 s | yes |
| Recovery copy | C | 89 ms | 74 ms | −17 % | — | yes |
| Export PDF | A | 302.3 s / 6.82 GB / 1,294,436,217 B | 35.7 s / 6.53 GB / 1,280,377,114 B | −88 % | ≤ 80 s, pages the same | yes |
| Export PDF | C | 14.4 s / 3.91 GB / 174,740,280 B | 13.1 s / 3.66 GB / 175,641,705 B | −9 % | — | yes |
| Export Xournal++ | E | 34.6 s / 1.78 GB / 220,746,625 B | 20.3 s / 1.71 GB / 220,746,625 B | −41 % | peak ≤ before | yes |
| Export Xournal++ (fails past 4 GB) | A | fails after 522 s, 8.83 GB | fails after 337 s, 9.75 GB (alone: 8.64 GB) | −35 % / +10 % (alone −2 %) | peak ≤ before | alone yes; after a PDF export no |
| Against Xournal++: open, draw pages 1015–1116, export PDF | E | QInk 26.3 / 34.8 / 195.9 s; Xournal++ 10.9 / 23.8 / 239.5 s | QInk 4.9 / 36.5 / 34.3 s; Xournal++ 12.8 / 30.3 / 232.7 s | QInk −81 / +5 / −82 % | — | faster but drawing |
| Whole-run peak memory | A; C | 8.83 GB; 3.91 GB | 9.75 GB; 3.67 GB | +10 %; −6 % | lower | **A no**, C yes |

A's Xournal++ export, and with it A's whole-run peak, rose by about
0.9 GB from this ADR on. In the benchmark it runs after the PDF export,
in the same process; run without the PDF export before it, its peak is
8.64 GB, under the 8.83 GB before. The memory the PDF export's threads
freed is still held by the process (the allocator keeps it, per
thread) and counts in the next step's peak. The
drawing rows that moved by a few milliseconds move as much between two
runs of one build. Drawing 102 pages against Xournal++ took 5 % longer
(36.5 s, both runs within 0.7 s), and stays slower than Xournal++: the
drawing redesign is its own plan.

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
