# Toolbar icons

QInk shows the desktop theme's icons where the theme has them (ADR 0015). These are the
icons it shows where the theme has none, as on Windows, on macOS and in desktops whose
theme lacks drawing tools. Each file is named after the freedesktop icon name QInk asks
the theme for. QInk draws them in the palette's colours: its text colour replaces the Breeze
text colour `#232629` in the files, and its highlight colour the Breeze accent `#3daee9`
(the square in snap-to-grid). Breeze's red stays red: delete, remove page, and the X of the
stroke eraser.

## Breeze

All files except the four below are unchanged copies from KDE's Breeze icon theme
(breeze-icons 6.32.0), by the KDE Visual Design Group, licensed under the GNU Lesser
General Public License, version 3 or later (`LICENSE.LGPL-3.0`, with the GNU GPL it
extends in the top-level `LICENSE`). They come from Breeze's 24 px `actions` folder, except
`highlight-pointer-spot.svg`, which Breeze has at 16 px only. `application-menu.svg` was taken
from 6.33.0.
Source: <https://invent.kde.org/frameworks/breeze-icons>.

## Drawn for QInk

Four icons are put together from Breeze parts. Two mark a Breeze icon the way Breeze does, with a
5 px emblem in its bottom right corner (`folder-new`, `bookmark-new`, `document-replace`):

- `go-down-add-page.svg`, the next page button on the last page, which adds a page: Breeze
  has no icon for it. It is `go-down` with the plus emblem of `folder-new`.
- `draw-eraser-delete-objects.svg`, the stroke eraser: Breeze's own is the same red trash
  can as `edit-delete`. It is `draw-eraser` with the red X emblem of `document-replace`.

Two are shapes of the Shapes menu that Breeze has no icon for:

- `draw-arrow-double.svg`, the double arrow: `draw-arrow` with the same head at its start.
- `draw-square.svg`, the square: Breeze's `draw-rectangle` is a square already, so this is
  `draw-rectangle` with a tick across the middle of each side, as geometry marks equal sides.

They are under the same license as Breeze.

Of the other shapes, the triangle is Breeze's `draw-triangle3` (apex up), the right triangle
Breeze's `draw-triangle` (the right angle at the bottom left, where a drag down and to the right
puts it), and the axes Breeze's `labplot-xy-plot-two-axes`.
