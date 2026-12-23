# 25. Status bar

- Status: Accepted; a fourth text, "Saving…", came with ADR 0033, and "No
  recovery copy" with ADR 0032
- Date: 2026-12-07

## Context

The status bar showed the canvas's hints, menu tips and the pen width in
points. The user wanted it to tell, at a glance, whether there is unsaved
work, the tool and what changes how it draws, and the page, its paper and the
zoom.

## Decision

**A status, never an actor.** Nothing in the status bar can be clicked. From
left to right:

```
[hints · menu tips]   Pen ● Medium · dash line · Pressure  │  Page 3 / 12 · A4 · 125%  │  Unsaved
```

- **Hints** as before: what the lasso takes, the angle a selection turns by,
  and the menus' tips. They keep their words in a narrow window.
- **The tool chosen**, by its action's name. A tool a pen button lends while
  held is not shown (`Widget::chosenTool()`, not `currentTool()`).
- **Its colour**, a swatch, for the tools that draw in a colour (pen,
  highlighter, shapes, text); made again only when the colour changes.
- **What changes how it draws**, joined by " · ":
  - The width by its preset's name (Very Fine … Very Thick), in points only
    for a width no preset has.
  - The line pattern unless solid (pen and shapes).
  - Pressure or No Pressure (pen).
  - Light Fill or Solid Fill (shapes with an inside).
  - The font and its size (text).
  - Erasers, select and hand show nothing: their names say it.
- **The page** in the middle of the view out of all pages, its paper (A0–A6
  and Letter within a point, either way round, else its size in mm) and the
  zoom.
- **Saved, Unsaved or New**, always shown, far right:
  - Unsaved for a changed document, text being typed, and a cloned window with
    content (which also asks before closing).
  - New for an untitled document with nothing in it.

**Updated only when what a part shows changes**: the tool, pen, pressure,
fill, scroll, page count, each zoom step, a resize, saving. Nothing in the
pen's path.

**Steady and narrow.** The parts other than the hint shorten with "…" when
the window is narrow (`StatusLabel`). The page part keeps the widest it has
been, and the saved part is as wide as its longest word, so nothing moves as
the numbers change.

The words are marked for translation. One mapping from tool to shape
(`shapeOf`) serves the status bar, the main window and the shape tool.

Set aside:

- Clickable parts (a zoom field, a page field): the user wants a status only.
- The width in points or a 1–5 scale: the preset's name is what the menus
  show.

## Consequences

- `src/app/ui/statustext.{h,cpp}` makes the words, `statuslabel.{h,cpp}` the
  shortening label.
- The canvas tells the window of each zoom step (`zoomChanged`) and of text
  being typed (`unsavedTextChanged`).
- Tests:
  - `tst_input`: what each part shows and when, a narrow window at two font
    sizes, steady widths, keeping up with zoom steps, resizes and lent tools,
    paper and width names, tool details, text being typed.
  - `tst_commands`: Saved after saving, a clone with content unsaved.
  - `tst_shapes`: the tool-to-shape mapping.
