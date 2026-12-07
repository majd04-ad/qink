# 28. Page backgrounds as in Xournal++

- Status: Accepted
- Date: 2026-12-07

## Context

A page had only a size and a colour. The window could show a square grid
(View › Show Grid), but it was neither saved nor printed, and Xournal++'s
ruled, graph, dotted and other papers came in plain. QInk replaces
Xournal++ for the user, so its papers are wanted as Xournal++ has them:
the same papers, drawn the same way, kept both ways.

## Decision

**Xournal++ 1.3's papers, 1:1** (`QInkDoc::PageBackground`, in
`src/core/model/pagebackground.{h,cpp}`). A page has a paper: one of
Xournal++'s eight styles (plain, ruled, lined, staves, graph, dotted,
isodotted, isograph) and its settings, its `config`, by Xournal++'s own keys
(`r1` spacing, `lw` line width, `m1` margin, `rm`, `bli`, `blw`, `f1`/`af1`
line colour, `f2`/`af2` margin colour), in the order read, keys QInk does
not know included, so they are written back as they were. A missing or
unreadable setting, or a spacing under 1 pt, takes Xournal++'s default for
the style. As in Xournal++, a part without `=` sets nothing; it is kept and
written back.

**Drawn as Xournal++ draws them**: its cairo code ported to QPainter, in
points: the same header and footer, line and dot positions
(`getIndexBounds`), widths, defaults and colours, and its rule for a dark
page (red, green and blue together at most `0x180`), which uses the
settings for dark pages (`af1`, `af2`). Dots are filled circles, drawn
together; isometric lines have flat ends, their round ends filled the same
way. Checked against Xournal++ 1.3.8's PDF export on 17 pages (the 11
papers of its Page menu, dark pages, a coloured and a small page): 16 have
no pixel off by more than 64 of 255; the 17th differs only in the last
column at the page's edge, where Xournal++'s square line ends reach 0.25 pt
past the page and QInk's are cut at it.

**Where they are drawn.** Into the page buffers (`PageRenderer`), once,
under the strokes; a region drawn again draws only the lines and dots in
it, widened to whole device pixels so no seam shows. A page changed while
out of view is drawn when it comes into view. In exported PDFs, under the
strokes; a plain white page is not drawn at all.

**Stored as Xournal++ stores them.** `.qink` gets Xournal++'s own
`style` and `config` attributes on `<background>` (`config` only when not
empty), `docversion` 5. Older files open with plain pages. `.xopp` import
and export keep every paper both ways; the "papers came in plain" loss is
gone.

**Chosen in Page Settings**: **Paper** lists Xournal++'s Page menu, its 11
entries in its order and English names; **Spacing** in millimetres, from
2 mm; **Line Color**, which is the colour for dark pages on a dark page.
Settings not shown there are kept, not editable. Changing them is one undo,
also with **Apply to all pages**, which gives every page the paper. A page
added takes the paper of the page beside it.

**One grid.** The window-only grid (View › Show Grid, G, its quick menu
button and icon) is removed: the papers replace it. Snap to Grid stays
5 mm whatever the paper; the papers' default 14.17 pt (Xournal++'s) is a
hair under, within 0.1 mm across a page.

Set aside:

- Drawing the papers our own way: they would not match Xournal++'s.
- A format of QInk's own for papers: Xournal++'s attributes keep both
  formats the same and nothing to translate.
- Keeping Show Grid beside the papers: two grids, one not printed.
- Spacing under 2 mm in Page Settings: dots every 1 mm took about 0.4 s a
  page at zoom 2 on a 125% display. Files may still have it.

## Consequences

- A `.qink` with papers opened by an older QInk shows plain pages, with the
  warning about newer files; saving it there drops the papers.
- Line colour in Page Settings follows the page colour: on a dark page it
  sets the dark-page colour, Xournal++'s default until set.
- The quick menu keeps an empty place where Show Grid was, so the other
  buttons stay where they were.
- Tests: `tst_model` (reading and writing configs, defaults and bad values,
  drawing each style, drawing quickly), `tst_fileformat` (`.qink` both ways,
  older and damaged files, versions, PDF export), `tst_xopp` (every paper
  both ways), `tst_editor` (Page Settings' undo, a new page's paper),
  `tst_commands` (the dialog, line colour, Apply to all pages, pages out of
  view, regions drawn again without seams), `tst_icons` (26 quick-menu
  buttons).
