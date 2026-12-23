# 9. Xournal++ import and export instead of Xournal export

- Status: Accepted
- Date: 2026-12-05
- Amended: 2026-12-24 (named dash styles, font weights, what is told, turned
  pictures)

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

## Amended 2026-12-24

- Xournal++'s named dash styles are lengths in points too (`StrokeStyle.cpp`,
  `StrokeViewHelper.cpp`): the import divides them by the pen width as it
  does custom ones, and the export writes the name where the lengths are
  those of a named style. Before, `dash` at a width of 2 showed twice as long
  as in Xournal++ and went back as `cust: 12 6`.
- A text's font is a Pango font name. The export writes any weight Pango has a
  word for (`Semi-Bold`), and a comma after a family whose last word Pango
  would take for a style or a size (`Arial Black,`); the import reads both.
- The export also tells of underlined, struck out or stretched text and of
  weights between Pango's, and of see-through colors: Xournal++ draws texts
  opaque, and has one see-through for strokes, unless they are filled. The
  last point's pressure is still changed without a word: that is so for every
  stroke, and too little to see.
- The picture of a turned, squeezed image has as many pixels as the image has
  for its size, but no more than four times the image's own, or 2^20 if that is
  more: a narrow strip turned by 45 degrees asked for hundreds of times its
  pixels, up to gigabytes.
