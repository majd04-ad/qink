# 24. Fill and line ends

- Status: Accepted
- Date: 2026-12-07

## Context

Xournal++ strokes can be filled, and can end flat (`butt`) or square instead
of round. QInk imported them as outlines with round ends and told the user so
(the Fill and LineEnds losses). Exported again, the fill and the ends were
gone for good. Whiteout, a stroke of Xournal++'s eraser, already came in
right: Xournal++ draws it as a plain stroke in its colour, white.

Once QInk could keep a fill, the user wanted to fill the shapes drawn in QInk
too.

## Decision

**A stroke keeps a fill and its line ends.** `Stroke` has `capStyle` (round,
flat or square; round for everything drawn in QInk) and `fill` (-1 for none,
otherwise 0 to 255: how opaque the inside is, in the stroke's colour).

**Drawn as Xournal++ draws them.**

- The fill is the polygon of the points (non-zero winding), under the line.
- A see-through stroke and its fill are one shape, as a filled highlighter in
  Xournal++. Line and fill are painted opaque into a layer, which is laid on
  as see-through as the stroke. The layer covers only what is repainted,
  whole device pixels, and is four times finer than the device off screen
  (PDF), where a filled highlight becomes a picture.
- A stroke of one width with flat or square ends is drawn as one line with
  round joins. With pressure, each segment ends flat and a disc joins it to
  the next. Near an end, the discs are cut at the end, so the end stays flat
  or square however close the points lie. A square-ended stroke whose points
  all lie in one place is a square.
- The pen's stroke in progress is drawn as before: no fill, round ends.

**In Xournal++ files.** `fill` and `capStyle` are read and written. A filled
highlighter stroke, whose fill is how see-through all of it is, comes in as a
see-through colour of that alpha with fill 255, and goes out the same way.
The Fill and LineEnds losses are gone.

**In QInk files.** `<stroke>` takes the same two attributes, written only when
they are not the default (round, no fill). The document version is 4. Files
of versions 0 to 3 load as before; QInk of version 3 opens a file of version
4 with its warning about a newer file, and draws its fills and ends as
outlines with round ends.

**QInk's own shapes can be filled.** No Fill, Light Fill (the pen's colour at
alpha 128, Xournal++'s default) or Solid Fill (255) is chosen at the end of
Tools › Shapes and of the Shapes button's list.

- It fills the shapes with an inside: the rectangle, square, ellipse, circle,
  both triangles and a closed polygon. Lines, arrows, axes and an open
  polygon are not filled, nor a polygon while its corners are tapped.
- One choice for every window, kept for the next start (setting
  `shapeFill`), as pressure is. The three actions have drawn icons: a square,
  empty, lightly filled or filled.
- A filled shape's preview clears and repaints its whole box as it is dragged.

**A highlight given another colour stays see-through.** Changing the colour
of a selection keeps each stroke's alpha. A filled highlight would otherwise
become an opaque shape over what lies under it.

Set aside:

- The fill in the pen buttons' menus. A button's menu lists that button's
  choices, one ticked; a ticked fill there would read as the button's own.
- Filling or unfilling shapes already drawn: deleting and drawing again is
  easy.
- Choosing line ends in QInk: nothing asked for it.
- Saving the version only when a file holds a fill or flat end. Simpler to
  always write 4.

## Consequences

- Xournal++ documents keep their filled shapes and flat ends through QInk.
- The eraser splits a filled stroke into pieces that are each filled, as
  Xournal++'s eraser does.
- A see-through stroke with flat ends and pressure is darker where a disc
  joins two segments, as round ends were.
- Tests:
  - `tst_fileformat`: the attributes and the versions.
  - `tst_model`: painting the fill, an even see-through fill without a seam,
    a large filled highlight in time, on a non-screen device, each end with
    and without pressure, dense points, a bend behind an end, a square tap,
    and a colour change keeping alpha.
  - `tst_xopp`: import, whiteout and export.
  - `tst_commands`: closed shapes taking the fill, the polygon only closed,
    and a filled preview leaving nothing behind.
  - `tst_input`: the fill menus, kept across starts and shared by windows.
  - `tst_icons`: the fill icons.
