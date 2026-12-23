# 46. Pictures in files: PNG and JPEG, a largest size, and a placeholder for the rest

- Status: Accepted
- Date: 2026-12-23
- Amends: ADR 0031 (an unreadable picture refused the file), ADR 0034
  (the PDF of a `.xopp`), ADR 0036 (what counts towards the limit)

## Context

- One picture that could not be read made its whole document unreadable.
  QInk could write such a file itself: a picture went in with the bytes it
  was dropped with, in any format Qt could read on that computer, and the
  next computer might lack the plugin.
- Only bytes were limited. A PNG of a few KB can hold gigabytes of
  pixels, so a small file could take all memory. The clipboard had no
  limit at all.
- Qt draws the files an SVG names. An SVG dropped on a page could bring in
  a file of the user's, unseen.
- A `.xopp` names its PDF by path. QInk put whichever PDF that was into
  the document, so a `.xopp` from somebody else could bring one of the
  user's own PDFs into a document that is then sent back. On Windows,
  only looking for a path on another computer sends it the login.

## Decision

**A document holds PNG and JPEG**, told by their first bytes. A picture
of another format is decoded when it is added, and kept as PNG.

**A picture has at most 2^26 pixels** (8,192 × 8,192: 256 MB decoded, more
than any page shows), and no side over 65,500, the longest libjpeg
writes. A larger one is made smaller when it is added, and the window
says so; a JPEG stays a JPEG. The same limit holds for reading, so that
what QInk writes it reads.

**A picture that cannot be shown leaves a placeholder**: a crossed frame
where the picture lies, which moves and copies as the picture would. The
window names the pages. Its bytes are kept and written back as they came,
as another program or a later version may read them. A picture the archive
lacks keeps its name.

**A damaged entry is different**: its bytes fail their checksum, so they
cannot be written back. Save is then Save As, as for a file from a newer
version (ADR 0045), and the damaged file stays for a repair tool.

**Decoded pixels count** towards the limits of ADR 0036, each picture
once, by its header, before it is decoded. The question or the stop can
so come while a document is read; reading threads share one count. The
clipboard and saved drawings, with no one to ask, stop at 1 GiB.

**An SVG that names another file is not read.** Links to click, places
within the SVG and PNG or JPEG pictures inside it are fine.

**A `.xopp`'s PDF is taken without a question only from the `.xopp`'s
folder or below it**, links followed. Elsewhere QInk asks, showing the
whole path, with No as the default. A path on the network is asked about
before it is looked for. A PDF is counted where it is opened.

**A picture that cannot be encoded fails the save**, rather than being
left out of it.

Set aside:

- Refusing a too large picture: made smaller, it still does its job.
- Leaving an unreadable picture out: the next save would lose it for good.
- Reading any format Qt knows: which those are depends on the computer.
- Never taking a PDF from elsewhere: Xournal++ itself writes such paths
  when a PDF is annotated where it lies.

## Consequences

- QInk 0.4 refuses a file with a picture that this version keeps
  unreadable, as it refused the file before.
- A `.xopp` in the home folder itself may name any PDF below it without a
  question.
- A document of many large pictures may ask a question when it opens that
  it did not ask before.
- Tests: `tst_pictures` (limits, placeholders, damage, SVG, counting, the
  clipboard), `tst_xopp` (PDFs elsewhere and on the network),
  `tst_commands` (what the window says and asks).
