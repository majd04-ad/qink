# 34. Writing on PDFs: poppler to read, qpdf to export

- Status: Accepted; an unreadable picture is kept since ADR 0046
- Date: 2026-12-11

## Context

A student is handed PDFs: worksheets, slides, a book. QInk could only
write on paper. Roadmap item 14 asked to open a PDF, write on its pages,
keep the document as a `.qink` file, and export a PDF with the notes on
it. The PDF is never edited, as a picture's pixels never are. Writing
and scrolling must never wait for a PDF page to be drawn.

## Decision

**Reading: poppler-qt6.** It reads page sizes and draws pages, with the
PDF's own annotations shown. GPL-2.0-or-later, which QInk's
GPL-3.0-or-later can take. Arch has it as a small package (about 8 MB
with poppler). Qt PDF, the other candidate, comes on Arch only inside
`qt6-webengine` (95 MB to download).

**Exporting: qpdf** (Apache-2.0). QInk draws the notes of each page into
a PDF of its own with `QPdfWriter`, and qpdf lays each notes page over
the original page as a form XObject (`placeFormXObject`, in the crop
box clipped to the media box). The original's text, links and
annotations stay as they were, and the file stays small. A page of
paper is exported as before. A document whose first PDF has a password
is exported with that PDF's protection.

**The PDF lives inside the document.** A `PdfSource` holds the PDF's
bytes as they came, shared by every page drawn on it and by their
copies. In a `.qink` container it is one entry, `pdfs/<SHA-256>.pdf`,
however many pages show it; a page names it and its page in
`<background pdf="…" pdfpage="…">`. `DOC_VERSION` 7; older builds
ignore both attributes and show the paper. Recovery copies keep their
PDFs beside them in `<name>.pdfs/` instead, written once (ADR 0032), and
a `.qink` missing a PDF takes one from there only if its SHA-256 matches.
Set aside: a path to the PDF beside the document, which breaks when
files are moved.

**Opening and inserting.** File › Open takes a PDF as a new, unsaved
document: one page per PDF page, at its displayed size (crop box,
turned by `/Rotate`). Insert PDF… puts a PDF's pages after the current
page. A page added between PDF pages takes the size of the PDF page
before it. Page Settings on a PDF page only show its settings: applied
to all, its size would spread to paper pages. Copy Page and Paste Page
carry the PDF with the page; a PDF the pasting document already has is
used again, neither decoded nor read.

**Drawing off the main thread.** Each canvas, and the Pages tab, has a
`PdfRenderQueue`: a thread with a poppler reader per PDF, drawing the
pages asked for at the size they are shown, and keeping the pictures
within a budget (256 MB). While a gesture is under way, finished
pictures wait, so a page never changes under the pen. A page that cannot
be drawn shows its paper and is not asked for again. A picture of an
old size never replaces a newer one. Pictures, readers and requests of
PDFs no longer shown are dropped (`keepOnly`). Closing aborts the
drawing under way. Opening reads page sizes only: a document on a
17,150-page PDF opens in about 3 seconds.

**Passwords** are asked every time a PDF, or a document holding one,
opens, and kept in memory for that document only: never in a file, the
settings, a recovery copy's description, a log or the clipboard. An
older PDF (encryption R4 or below) takes Latin-1 passwords: the prompt's
UTF-8 is tried in Latin-1 too.

**Xournal++.** Import finds the PDF where the `.xopp` names it or beside
it under the same name; a PDF missing or unreadable leaves those pages
blank and says so. (Since [ADR 0046](0046-pictures-in-files.md) a PDF
outside the `.xopp`'s folder is taken only if the user says so.) Export writes the PDF to `<file>.xopp.bg.pdf`, where
Xournal++ looks for one attached; other PDFs of the document become
pictures of their pages.

**Packages** carry poppler (shared) and qpdf (static), built the same
way on every system by `.github/scripts/build-poppler.sh` and
`build-qpdf.sh`, with their licences: the AppImage is built on Ubuntu
24.04 (glibc 2.39), the macOS app for Apple silicon and macOS 15 with
Homebrew's libraries, the Windows zip with vcpkg's DLLs, found by their
imports. QInk offers itself in Open With for PDFs on Linux and macOS.

Set aside:

- PoDoFo for the export: qpdf keeps the original page untouched more
  simply.
- Drawing the PDF page as a picture into the export: text would no
  longer be text, and files would grow large.
- A static poppler: its pkg-config names Qt's libraries, which macOS
  has as frameworks.
- Dropping a PDF onto the canvas to insert it, and `/UserUnit`, which
  poppler ignores too.

## Consequences

- Two libraries more at run time, and in every package.
- No release before 0.4 opens these files: 0.3 came before the ZIP
  container (ADR 0031). A build that reads containers but not
  docversion 7 warns that the file is newer and shows the paper where a
  PDF was.
- Ctrl+S writes the whole PDF into the file each time, so saving a
  document on a large PDF takes longer; recovery copies write it once.
- A PDF counts against the 1 GiB a `.qink` may unpack (ADR 0031), with
  its notes and pictures. Raising that limit is left to the backlog's
  soft and hard limit.
- Tests: `tst_pdf` (reading, sizes, rotation and crop boxes, passwords,
  drawing and aborting, the render queue), `tst_fileformat` (saving and
  opening PDFs in `.qink`, export with notes where written),
  `tst_xopp` (PDF backgrounds both ways), `tst_recovery` (PDFs beside
  copies), `tst_commands` and `tst_input` (opening, inserting, pasting,
  the canvas and the Pages tab).
