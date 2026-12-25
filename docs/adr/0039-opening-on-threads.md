# 39. Opening on threads

- Status: Accepted; a `.xopp`'s pictures are read before its XML since
  [ADR 0052](0052-pictures-of-a-xopp-once.md)
- Date: 2026-12-16

## Context

Opening the stress file A (1.17 million strokes, 862 MB of XML) took
35 s and held 5.3 GB at its peak; opening the 5,421 pages of file E as a
`.qink` took 26 s, and importing them as a `.xopp` 27 s, where
Xournal++ opens the same `.xopp` in 13.6 s. All of it ran on one thread,
and the reader was handed the whole XML as one `QByteArray`, which
`QXmlStreamReader` first turns into UTF-16: 1.7 GB more for A.

What is read must not change: every file QInk opened before opens to the
same pages, and one it refused is refused.

## Decision

**The XML through a device.** `QXmlStreamReader` reads `.qink`, `.xoj`
and `.xopp` XML from a `QBuffer`, a little at a time, never as a whole
UTF-16 copy.

**The archive freed first.** `loadQInk` copies the entries it may need
(pictures, PDFs) out of the ZIP, reads `document.xml`, and frees the
archive's bytes before reading the pages.

**Pieces of pages** (`core/formats/xmlpieces`). The XML is cut before
its `<page` tags into pieces of at least 4 MB. A cut is made only where a
`<` is sure to start a tag, and only before a page that is a child of the
root. So a file holding a comment, CDATA, a DOCTYPE or a processing
instruction (after the XML declaration) is not cut, and neither is one
with a page tag nested in anything else. Each piece is read as a document
of its own: its pages wrapped in an element that declares the namespaces
the root declares.

**Read on a pool** (`core/formats/readthreads`): as many threads as the
machine runs at once, at low priority, so that the window stays
responsive. Each piece is read into its own pages, and the pieces are
joined in order once all are read. Nothing reaches the document before
that, so a failure or Cancel leaves the document as it was. Only the
calling thread reports progress and turns a Cancel into a stop, which
each piece heeds between pages. Pictures and PDFs used by several pages
are shared under locks. A PDF's password is asked once, and a PDF that
could not be opened is not tried again. The pool's threads are joined
when the application ends.

**Read on one thread, as before:**

- files with no piece to cut, or only one: small files, and the cases
  above;
- `.qink` XML that is not UTF-8, or whose head (before the first page)
  holds page content;
- XML after the last page other than the root's end tag;
- XML holding a PDF (`<pdf>`, as on the clipboard);
- a read given the PDFs a window has open already (pasting pages).

`.xopp` files are read the same way. Each piece keeps its own losses and
PDF pages, counted from its own first page, and they are joined in
order before the PDF is placed.

`ReadThreads::setEnabled` and `setPieceBytes` are for tests and the
benchmark.

## Measured

On an Intel i7-1360P (12 threads), before and after:

| | Before | One thread | After |
|---|---|---|---|
| A open | 35.1 s, peak 5.32 GB | 22.8 s, peak 2.84 GB | 7.8 s, peak 3.31 GB |
| E `.qink` open | 25.9 s | 18.0 s | 5.1 s |
| E `.xopp` open | 26.8 s, peak 2.65 GB | 16.3 s, peak 1.42 GB | 4.9 s, peak 1.73 GB |

Xournal++ opens E's `.xopp` in 13.6 s.

Set aside:

- `QtConcurrent`: a new dependency, for what a `QThreadPool` does.
- A SAX-style reader of QInk's own: faster on one thread, but a second
  XML parser to keep right.
- Reading pieces into the document as they finish: a failure or Cancel
  would leave it half read.

## Consequences

- Opening is several times faster on a machine with several cores, and
  as fast as before on one.
- The prompt for a PDF's password may name a later page than the first
  page showing that PDF: whichever piece reaches it first asks.
- `ReadThreads::run` does not handle events while it waits, so a read
  must not wait for the thread that started it. Documents are read off
  the GUI thread (ADR 0035), with the prompt sent to the GUI thread.
- Tests: `tst_fileformat` (`pieces*`, `threadedRead*`), `tst_xopp`
  (`threadedImport*`).
