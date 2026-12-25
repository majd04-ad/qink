# 36. Very large documents: a question, and a limit tied to the machine

- Status: Accepted; amended by ADR 0047
- Date: 2026-12-12
- Amends: ADR 0031 (the fixed 1 GiB limit)
- Amended by: [ADR 0052](0052-pictures-of-a-xopp-once.md) (a `.xopp`'s pictures
  count once each),
  [ADR 0046](0046-pictures-in-files.md) (the pictures' decoded
  pixels count too, as they are read) and
  [ADR 0047](0047-damaged-and-crafted-files.md) (pages and elements count at
  400 bytes each where that is more than 7 × the XML)

## Context

ADR 0031 refused any file that unpacks to more than 1 GiB, as a guard
against zip bombs (small crafted files that unpack to many GB). Save
checked nothing. The stress benchmark saved a document of 1.15 GB
unpacked in 111 s, and QInk then refused to open it: someone who keeps
writing could save work they can never open again. A `.xopp` QInk
exported (1,450 MB unpacked) was refused on import for the same reason.
Memory, not page count, is what limits a document: opening one takes
several times its page XML.

## Decision

**An estimate of the memory a document needs**
(`core/formats/sizelimit`): 7 × its page XML, plus its pictures and
PDFs at their own size. The factor was measured on the stress benchmark:
file A opened at 6.25 times its XML and file E at 5.4, rounded up to be
strict.

**Three outcomes when opening.**
- Up to 1 GiB unpacked, it opens as before.
- Past 1 GiB it asks first: "very large, may need about X of memory,
  open anyway?". Yes opens it; No is a Cancel.
- If the estimate is more than half the machine's total physical memory,
  it is not opened, nothing is asked, and the window says how much it
  needs and how much the computer has. Half, because the system and
  other programs need the rest. Total rather than free memory, so that
  the answer is the same every time on one machine. Qt has no API for
  it: `sysconf` on Linux and macOS, `GlobalMemoryStatusEx` on Windows,
  and 8 GiB when neither answers.

On a small machine the stop can come below 1 GiB; then there is only
the stop.

**Decided before reading, once per document.** A ZIP lists every entry's
size: the `.qink` reader sums them, adds the PDFs kept beside a file
(recovery copies' `<name>.pdfs/`), and decides before unpacking
anything. The list is held to: an entry that unpacks to more than its
listed size, counted while unpacking, is refused as damaged. So an
archive that understates its sizes gets nothing past, and a Yes cannot
wave a zip bomb through. gzip lists no trustworthy size (its size field
wraps at 4 GiB), so `.xopp`, `.xoj` and older `.qink` files are counted
while they unpack and stop as soon as the count passes the limit. An
`.xopp`'s PDF background is found by a byte search and added before its
pages are parsed. A file whose size alone is past the stop is not read
into memory at all. A PDF opened or inserted counts at its file size.
The question travels in `LoadProgress` and is asked on the main thread,
as passwords are (ADR 0035).

**Save never refuses.** Save and Export Xournal++ measure what they
write. Past the stop of this machine they warn that QInk could not open
the file here; Save writes it, Cancel leaves the document unsaved. Save
asks once per document, until it is back within the limit; export asks
each time. The save is built on the writer's thread (ADR 0033), which
never waits for the answer: past the limit it returns without writing,
the window asks, and a Yes saves again as confirmed. A question that
would come while the pen is down waits for it to lift. Saves that finish
while a question is open take its answer. Recovery copies never ask.

**Unchanged:** the side panel's saved drawings and the clipboard have no
one to ask, so they stay within 1 GiB.

Set aside:

- Asking while unpacking, for ZIP too: the question could come minutes
  into an open, and the stop after the memory is already taken.
- Unpacking everything first, then deciding: twice the time and memory.
- A blocking question from the writer thread: `Writer::finish`, called
  on the main thread, would wait for it forever.
- A second estimate from the model on the main thread, for Save: it
  could disagree with the open's, letting a file pass Save and be
  stopped at Open.

## Consequences

- A confirmed save or export builds its file twice, once per document
  past the limit: tens of seconds on a 1 GB document.
- The estimate errs high: an `.xopp` counts its base64 pictures at 7×,
  and stale PDFs left in a `.pdfs/` folder count too.
- Container limit of 10,000 entries (ADR 0031) stays.
- Tests: `tst_fileformat` (estimate, verdicts, listed sizes, a lying
  archive, `.qink` question and stop, beside PDFs, gzip and plain XML,
  size before reading), `tst_xopp` (counting while unpacking, PDF
  background, export), `tst_recovery` (the writer's stop, copies never
  stop), `tst_commands` (the window's question and stop, restore, Insert
  PDF, Save asked once, Cancel, saves in flight, closing, the pen down,
  export).
