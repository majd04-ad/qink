# 45. Document version 8: the format is written down, and older readers know what to do

- Status: Accepted
- Date: 2026-12-23

## Context

From 1.0 on, files stay as they are and older versions of QInk will meet
newer files. Four things stood in the way of that:

- A text's font was the string `QFont::toString()` gives. It belongs to
  Qt: Qt 6.11 made it longer, and Qt 6.8, which the release packages
  carry, refuses the longer one. Text written on Arch Linux opened in the
  packages in the default font, and saving there made that permanent.
- The reader took every `stroke`, `text`, `image`, `background` and
  `page` it met, however deep and in whatever element. Whatever a later
  version would put aside (deleted strokes, hidden layers, a template) an
  older one would have shown, and saved, as ink.
- A newer file opened with a warning, and Ctrl+S then wrote over it
  without all that this version had not understood.
- A line pattern that is none of the three named ones was saved as solid.

And the format was described nowhere.

## Decision

**Document version 8**, described whole in `docs/file-format.md`.

**A text's font is in attributes of QInk's own**: family, size, weight,
and slant, stretch, underline, strikeout and face where they are not as
usual. That is what the font dialog can set. The strings in older files
are read by QInk's own code (`FontAttributes`), which takes the fields
of every Qt by their position and ignores what follows them, so that no
Qt can refuse a file.

**The document is read as a tree.** An element that is unknown at its
place, or of another XML namespace, is passed over with all it holds. The
words of elements inside a text are kept, so that text with marks in it,
should it come, stays readable. Entries of the archive outside `images/`
and `pdfs/` are neither unpacked nor counted against the size limits.

**A second number, `readversion`**, says which version a reader has to
know at least. Most additions can be passed over and leave it alone; one
that must not be misread raises it, and older versions then refuse the
file and say why, instead of showing something wrong. It cannot be added
later: a version that does not know it would open every file.

**A file with something in it that this version does not know is not
saved over.** Whether its `docversion` is higher or only something was
passed over, Save is Save As, and proposes another name. A copy of
unsaved work says so in its description, as the copy itself is in this
version's format.

**`docversion` is a whole number.** Anything else counts as newer; a
missing one is 0 only under MrWriter's root. Another root is refused.

**Dashes are kept** as `style="custom"` with their lengths.

**One limit for reading and writing**: 100,000 entries. It was 10,000 for
reading and none for writing, so a document of 9,999 pictures was saved
and never opened again.

**Entries are stored or deflated.** What else could be read depended on
how libzip was built.

**Dropped**: `title`, always the same sentence, and the background's
`type`, always `solid`. Neither was ever read.

**Tests hold it in place**: files written by the released 0.3 and 0.4 and
by this version are kept in `tests/data/format/`. They must open to what
was in them, and this version's must be written again byte for byte
(`tst_qinkformat`).

Set aside:

- Writing the string of Qt 6.8 ourselves: every later version and every
  other program would have to know Qt's enumerations.
- Keeping what is not understood and writing it back. What it refers to
  may have been moved or deleted meanwhile, and nothing would notice.
- An XML namespace for the root. Nothing needs it; a reader takes one.
- Refusing any file with a higher `docversion`: most additions do no harm
  to a reader that does not know them.

## Consequences

- QInk 0.4 opens files of version 8 with its warning about newer files.
  It shows their text in the default font, as it does not know the new
  attributes, and custom dashes as solid lines. Versions before 0.4
  cannot open them, as before.
- From here on a new kind of content needs a new element, attribute or
  folder, and a choice whether older versions may open the file.
- Other programs can read and write `.qink` files by the description; what
  it does not say is not promised.
