What 1.0 would make permanent in `.qink` (and in the formats beside it), and should therefore be
changed, or decided and written down, **before** the release. Ranked: FF-01 to FF-03 should not ship
as they are; FF-04 to FF-09 need a decision that is cheap now and expensive later; the rest are small.
Each entry is a summary: the full text, with the lines of writer and reader, samples of real output,
what other formats do and what the verifier re-ran, is in the area file named under "Full text".
IDs are never reused. Several entries can be done in **one** version step (`docversion` 8): FF-01,
FF-02, FF-07 and the parts of FF-06, FF-08 and FF-10 that change what is written.

### FF-01 · A rule for what an older QInk does with a newer file

- **Today**: a `docversion` above 7 only sets a flag and shows one notice on opening. The reader then
  takes `page`, `background`, `stroke`, `image` and `text` elements at any depth and in any namespace,
  under any root element, drops every element, attribute, enum value and ZIP entry it does not know,
  and Save writes the result over the file as `docversion="7"` without a question.
- **Why now**: this is 1.0's own behaviour, so no later release can repair it. Without a rule there is
  no way for 1.1 to add something that 1.0 must not show as ink, must not drop, or must not open.
- **Change**: (a) read the tree strictly: an unknown element is skipped with all it holds, an unknown
  attribute ignored, the root must be `QInk` (or `MrWriter`); (b) a second number beside `docversion`,
  the lowest reader that may open the file (`readversion`), as Xournal++ (`current`/`min`) and
  Matroska (`DocTypeVersion`/`DocTypeReadVersion`) have; 1.0 refuses a file whose `readversion` is above
  its own with a clear message; (c) a file flagged as newer is never saved over: Save becomes Save As;
  (d) `docversion` that is not a whole number counts as too new, not as 0; (e) say that unknown ZIP
  entries are dropped; (f) say what a child element inside `text` or `stroke` means to an older reader
  (today it makes 1.0 refuse the whole file).
- **Findings**: F-012, F-024, F-026.
- **Full text**: `review/areas/14-format-freeze.md` candidate 1; `01-saving-loading.md` FF-1; `02-untrusted-input.md` FZ-6.

### FF-02 · A text's font is Qt's private string

- **Today**: `<text font="...">` is `QFont::toString()`: 16 or 17 fields from Qt 6.8, 19 or more from
  Qt 6.11 and later, and Qt 6.8 to 6.10 refuse the longer form, so the text falls back to the default
  font with no warning (the release packages use Qt 6.8).
- **Why now**: every 1.0 file with text would carry it, and every later reader would have to parse
  whatever each Qt version wrote.
- **Change**: attributes of the format's own (family, size, weight, slant, underline), in `docversion` 8;
  the old string is read by a parser of QInk's own that takes every length Qt has written (10, 11, 16,
  17, 19 fields). The clipboard and saved drawings carry the same attribute.
- **Findings**: F-023.
- **Full text**: `14-format-freeze.md` candidate 2; `01-saving-loading.md` FF-3.

### FF-03 · No description of the format, and no files kept from any release

- **Today**: `docs/line-based-file-format.md` describes a format that was never built; nothing describes
  the real one. Old versions are tested with a version number put on one MrWriter page; no file as QInk
  0.1 to 0.4 wrote it is kept, and no test compares a whole written `document.xml` with a kept one.
- **Why now**: a frozen format needs something to be frozen against; after 1.0 the only definition is
  the code of 1.0, mistakes included.
- **Change**: `docs/file-format.md` (the grammar, units, limits, what a reader does with what it does
  not know, when old versions may be dropped); `tests/data/format/` with one real file per released
  `docversion` and two or three written by the release candidate, read in a test; one test that writes a
  fixed document and compares `document.xml` byte for byte.
- **Findings**: F-027.
- **Full text**: `14-format-freeze.md` candidate 3.

### FF-04 · Which characters a text may hold

- **Today**: a text goes into the XML as it is; a character XML 1.0 cannot hold (form feed, vertical
  tab, other control characters, a lone surrogate) makes the writer fail and the whole document
  impossible to save. `\r\n` and `\r` come back as `\n`.
- **Change**: say that a text is XML 1.0 character data with `\n` as its only line break, and remove
  what does not fit where text comes in (typing, paste, import, clipboard). No escape scheme.
- **Findings**: F-008.
- **Full text**: `14-format-freeze.md` candidate 4; `01-saving-loading.md` FF-6.

### FF-05 · The entry limit, and which entries a reader unpacks

- **Today**: the reader refuses an archive with more than 10,000 entries; the writer has no such limit,
  so a document with more than 9,998 pictures saves and never opens. The reader also unpacks every
  entry into memory, known or not, and counts them all against the size question of ADR 0036.
- **Change**: one limit, known to writer and reader, stated in the description; unpack and count only
  the folders 1.0 knows (`images/`, `pdfs/`), which keeps ADR 0039's choice to free the archive early.
- **Findings**: F-025.
- **Full text**: `14-format-freeze.md` candidate 5.

### FF-06 · Numbers: what is a valid one, in which range and unit, and what separates them

- **Today**: `nan`, `inf` and `1e300` are valid file content and are written back; a page may have any
  size; numbers are split at the space character only (points separated by a line break make 1.0 refuse
  the file, a six-number matrix is silently read as none); any nine numbers are a matrix, a perspective
  included. Units are stated nowhere. Six significant digits are written (stable after the first save).
- **Change**: the description gives the grammar (a finite decimal, optional exponent), the units (1/72
  inch; pressures are factors), the range of a page's size and of widths, and that a reader repairs or
  refuses what is outside; split at any XML white space; require the matrix's third column to be `0 0 1`.
  More digits can be written later without breaking a reader, so the precision itself is not frozen.
- **Findings**: F-006, F-018, F-039.
- **Full text**: `14-format-freeze.md` candidate 6; `02-untrusted-input.md` FZ-1; `01-saving-loading.md` FF-4; `04-model-undo.md` (format freeze candidates).

### FF-07 · Line patterns

- **Today**: only four names can be written (`solid`, `dash`, `dashdot`, `dot`); any other pattern, such
  as a custom one imported from Xournal++, is saved as solid.
- **Change**: a way to write a custom pattern (an attribute holding the dash lengths), in the same
  version step as FF-02; a reader that does not know a name keeps the stroke and draws it solid.
- **Findings**: F-013, F-028.
- **Full text**: `14-format-freeze.md` candidate 7; `02-untrusted-input.md` FZ-5; `01-saving-loading.md` FF-2.

### FF-08 · What a stroke must hold

- **Today**: the reader refuses the whole file for a stroke with no point or with a number of pressures
  other than its number of points, and the writer writes such strokes if the model holds them (an
  imported `.xoj` can put them there).
- **Change**: state the rule (at least one point, one pressure a point), make a reader repair or leave
  out a stroke that breaks it instead of refusing the file, and hold writer and reader together with a
  test: the writer never writes what the reader refuses.
- **Findings**: F-005.
- **Full text**: `02-untrusted-input.md` FZ-4.

### FF-09 · Pictures and PDFs: formats, sizes, names and places

- **Today**: a picture is "whatever the reader's Qt can decode" (BMP, GIF, XPM, PPM and SVG with the
  packages' plugins; an SVG can read local files); no limit counts pixels; one picture that cannot be
  decoded makes the container refuse the whole file; a name need not be a hash nor lie in `images/`; a
  PDF missing from the archive is taken from a folder `<name>.pdfs/` beside any `.qink`; a picture may
  still stand inside the XML as base64.
- **Change**: write down PNG and JPEG only, told by their signature; the largest picture in pixels; a
  reader leaves out a picture it cannot decode and says so; pictures lie in `images/`, PDFs in `pdfs/`;
  the sidecar folder and the inline form are either part of the description or not read.
- **Findings**: F-016, F-017, F-021, F-040.
- **Full text**: `14-format-freeze.md` candidate 10; `02-untrusted-input.md` FZ-2, FZ-3.

### FF-10 · Markup that is written and means nothing

- **Today**: `<title>` holds a fixed sentence with the project's URL, not the document's title (a later
  real title cannot use the name, since 1.0 rewrites it); `<layer>` is written once a page and never
  read (several layers are merged); `type="solid"` on `<background>` is never read; `tool="pen"` is the
  only value and a stroke with another is dropped silently; `capStyle` is the one attribute in camel case.
- **Change**: drop `title` and `type` in the version step of FF-02, or state in the description that
  they are fixed text; say that a page has exactly one layer in this version.
- **Full text**: `14-format-freeze.md` candidate 8.

### FF-11 · Colours

- **Today**: `#RRGGBBAA` everywhere, which is good; `#ff0000` is read as an invalid colour and drawn
  black; Xournal's eleven colour names are taken; the paper's `style` and `config` are Xournal++'s on
  purpose (ADR 0028).
- **Change**: write the form down; accept `#RRGGBB` as opaque or refuse it; point to Xournal++ for the
  paper's keys, or list them.
- **Full text**: `14-format-freeze.md` candidate 9.

### FF-12 · Which ZIP features a `.qink` may use

- **Today**: QInk writes stored and deflated entries only, but reads whatever its libzip can unpack. The
  release packages' libzip has deflate only; a distribution's has more, so a file with a bzip2 or LZMA
  entry opens in one build of QInk and is refused by another.
- **Change**: say "stored or deflate, no encryption" in the description, and check an entry's method
  in the reader so that every build agrees.
- **Full text**: `14-format-freeze.md` candidate 13 (added by its verifier; checked by nobody else).

### FF-13 · The formats beside `.qink`: clipboard, saved drawings, recovery descriptions

- **Today**: a paste from a newer QInk, and a saved drawing from one, drop what is unknown without the
  notice a file gets; a recovery description with a higher `version` is not read, so its copy is neither
  offered nor ever removed, and the user is not told that unsaved work lies there; pruning deletes every
  old file in `recovery/` whose kind it does not know, so a later version that keeps another kind of file
  there loses it to a 1.0 started on the same data folder. The settings file has no version key.
- **Change**: paste and saved drawings follow FF-01's rule; pruning leaves what it does not know; a
  description from a newer version is told to the user.
- **Full text**: `14-format-freeze.md` candidate 11 (verified by reading only).

### FF-14 · Identification (in good shape; small open points)

- **Today**: `mimetype` first and stored, as ODF and EPUB have it, and the MIME file matches it there;
  the root records the writing version (without `-beta.1`). Open: the root has no XML namespace; the
  MIME file knows the two older forms by extension only and calls `*.moj` a kind of ZIP; a `.qink`
  without `mimetype` is accepted, one whose `mimetype` ends in a line break is refused.
- **Change**: decide on a namespace now (adding one costs today's reader nothing; FF-01's reader must
  then skip elements of other namespaces); correct the MIME file; state what a reader requires of
  `mimetype`.
- **Full text**: `14-format-freeze.md` candidate 12.
