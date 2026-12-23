# 9. Xournal++ import and export instead of Xournal export

- Status: Accepted
- Date: 2026-12-05

## Context

QInk could import and export the original Xournal's `.xoj` format, pen
strokes only. Xournal is no longer developed; its successor Xournal++ uses
`.xopp`, gzipped XML much like `.xoj`, and it is what people share notes in
today. There is no published specification of `.xopp`: Xournal++'s
`SaveHandler.cpp` and `LoadHandler.cpp` (release 1.3) are the reference.

QInk's own format (`.qink`, ADR 0008) stays the default: it keeps everything
QInk can draw, including turned text, which `.xopp` cannot hold.

## Decision

- Import `.xopp` and keep importing `.xoj`; export `.xopp` only. The `.xoj`
  export is removed.
- Import everything QInk can show: pages with their size and background color,
  strokes with pressure and dash patterns, text, images, and LaTeX formulas
  stored as pictures (as pictures, without their LaTeX). Each page's layers are
  merged into one. Highlighter strokes stay see-through.
- Leave out what QInk cannot show: PDF and picture backgrounds, ruled or graph
  paper, fills, flat or square line ends, audio, LaTeX stored as PDF. After an
  import, one message lists the kinds that were changed or left out.
- Export as Xournal++ 1.3 writes: one layer per page; see-through strokes as
  highlighter strokes; a one-point dot as two points (Xournal++ refuses
  strokes of fewer); turned or flipped images as pictures of how they look.
  Xournal++ 1.3 cannot turn text, so turned text is saved upright and the
  export says so.
- Pressures: Xournal++ stores the width at every point but the last; QInk
  stores pressures relative to the pen width. The import divides by the pen
  width and gives the last point the pressure before it, so an export and
  import keep every pressure but the last point's.
- Characters XML 1.0 cannot hold (control characters but tab and line ends,
  U+FFFE, U+FFFF, halves of a surrogate pair) are cleaned from the bytes
  before they are parsed, raw or as references: Xournal++ writes a control
  character pasted into a text as it is, and Qt's reader refuses the whole
  file for one. Vertical tabs and form feeds become line breaks, the others
  are left out, and the import says so. The same rule (`formats/xmltext`)
  cleans texts as they are pasted into QInk and as they are written, to
  `.qink` and `.xopp` alike: one such character would fail the whole save.
- The code is in `src/xopp.cpp` (`QInkDoc::loadXopp`, `QInkDoc::saveXopp`),
  tested in `tests/tst_xopp.cpp` with documents written as Xournal++ writes
  them.

## Consequences

- A see-through stroke of one width is now drawn as one line, so it does not
  darken where its segments overlap. Opaque strokes are drawn as before.
- Xournal++ draws text sizes in page points, and so does QInk since ADR 0010,
  so text sizes are written and read unchanged.
- Xournal++'s zip-based files and attachments are not read; images in them
  are reported as left out.
- No Xournal++ release is run in the tests: the test documents follow its
  writer's code, not files it wrote. Checked once by hand with Xournal++ 1.3.8
  (its own settings kept apart): it opens QInk's exports and draws them as
  QInk's PDF export does, except turned text, and QInk imports a document it
  saved. That check found two fixes: Xournal++'s dash lengths are in points,
  not multiples of the pen width, so the export writes QInk's dashes as custom
  styles of their lengths and the import divides custom styles by the pen
  width; and Xournal++ drops points of width 0, so the export gives points
  without pressure a thousandth of the pen width.
