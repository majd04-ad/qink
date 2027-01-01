# The `.qink` file format

This describes document version 9 whole: what QInk writes, and what a program that reads `.qink`
files has to know. The history of the versions is at the end, the reasons in the decision records
named here ([adr/](adr/)). The code and this page are to say the same: a change to one is a change
to the other, and raises `DOC_VERSION` in `src/version.h` when files written before or after read
differently. Files kept in `tests/data/format/`, one for each form, are read by a test and compared
with what QInk writes.

An example, `document.xml` of a page with one stroke, one text and one picture:

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no"?>
<QInk version="1.1.0" docversion="9" readversion="8">
    <page width="595.276" height="841.89">
        <background color="#ffffffff" style="lined" config="r1=18"/>
        <layer>
            <stroke tool="pen" color="#3333ccff" style="solid" width="1.41" pressures="0.5 1 0.75">20 20 60.5 23 100 20</stroke>
            <text matrix="1 0 0 0 1 0 150 40 1" color="#000000ff" family="DejaVu Sans" size="12" weight="400">Notes</text>
            <image src="images/15647c47…b8f5.png" matrix="1 0 0 0 1 0 5 6 1"/>
        </layer>
    </page>
</QInk>
```

## The archive

A `.qink` file is a ZIP archive ([ADR 0031](adr/0031-zip-container.md)):

| Entry | Content |
| --- | --- |
| `mimetype` | `application/x-qink`, without a line break. The first entry, stored, with no extra field, so that the type stands at byte 30 of the file. |
| `document.xml` | The pages. Must be there. |
| `images/…` | A picture each, a PNG or JPEG file as it is ([`image`](#image)). |
| `pdfs/…` | A PDF each, as it is, password and all. |

- Entries are **stored or deflated**, never encrypted, and their names are UTF-8. An entry packed
  otherwise is not read, whatever the ZIP library at hand could do.
- An archive has at most **100,000 entries**.
- An entry unpacks to no more than the size the archive lists for it. The size may be in a ZIP64
  field, as QInk writes that of `document.xml`, however small it is.
- QInk names a picture or a PDF by the SHA-256 of its bytes, in lower case hex:
  `images/<hash>.png`, `images/<hash>.jpg`, `pdfs/<hash>.pdf`. The same bytes are one entry, however
  often they are used. A reader does not need the names to be hashes, but they lie in these two
  folders.
- A reader does without `mimetype`, wherever it lies, and passes over white space around the type;
  it refuses a file with another type in it.
- Entries with other names are a later version's or another program's: a reader neither unpacks nor
  counts them, and treats the file as one that holds something unknown (below).

How large a document QInk opens depends on the computer, not on the format
([ADR 0036](adr/0036-very-large-documents.md)).

**PDFs beside the file.** A PDF that `document.xml` names and the archive lacks may lie in a folder
beside the file, named as the file with `.pdfs` in place of `.qink`, under the same file name. It is
taken only if its SHA-256 is the one in its name. QInk writes this form only for its copies of
unsaved work.

## `document.xml`

XML 1.0, in UTF-8, without a document type declaration. The root and all elements of the format are
in one XML namespace, the root's; QInk writes none.

So that no file keeps a reader busy for hours, a tag has at most **64 attributes**, the whole
document declares at most **16 namespaces**, and elements lie at most **64 deep**. A reader refuses
a file past these ([ADR 0047](adr/0047-damaged-and-crafted-files.md)). A later version keeps to them.

```
QInk
├── page           one or more
│   ├── background
│   └── layer
│       ├── stroke
│       ├── text
│       └── image
└── pdf            only without an archive, see "Without an archive"
```

The order of the pages is the document's, and the order of the elements is the order they are drawn
in: the last is on top. QInk writes one `background` and then one `layer` a page. A reader takes
several layers as one, in their order, and `stroke`, `text` and `image` straight in a `page` too.

### What a reader does not know

This is what lets a later version add to the format:

- **An element** that is not in the tree above at its place, or that is of another namespace, is
  passed over **with all it holds**, whatever is in it.
- **A `stroke`** whose `tool` is not `pen` is passed over in the same way.
- **An element inside a `text`** is left out, but its words stay in the text. One inside a `stroke`
  is left out with what it holds.
- **An attribute** that is not known is ignored. A value that is not known is read as the attribute's
  usual one (an unknown line `style` is solid, an unknown paper is plain).
- A document in which an element or an archive entry was passed over, or whose `docversion` is above
  the reader's, holds something the reader cannot write back. **QInk says so when it opens the file
  and does not save over it**: Save asks for another name.

### Versions

The root has three attributes:

- `docversion`: the version of the format the file is written in, a whole number. A reader that
  knows a lower one opens the file all the same, as above. Missing, or no whole number, counts as
  higher than any known.
- `readversion`: the lowest version a reader has to know to open the file at all. A reader that knows
  a lower one refuses the file and says that a newer QInk is needed. Missing, any reader may open it;
  no whole number counts as higher than any known.
- `version`: the version of QInk that wrote the file. For people; readers ignore it.

A later version that only adds what may be passed over raises `docversion`; one whose files would be
misread raises `readversion` too.

### Units and values

- **Lengths** are in points of 1/72 inch, as in a PDF: page sizes, coordinates, line widths and the
  size of text. The origin is the page's top left corner, x goes right and y goes down. Elements may
  lie partly or wholly outside their page.
- **Numbers** are decimal, with `.` whatever the language, and may have an exponent: `12`, `-0.25`,
  `1e-07`. They are finite, `nan` and `inf` being no numbers of this format, and none is above
  10,000,000 or below -10,000,000. QInk writes 6 significant digits; a reader takes any number of
  them.
- **Lists of numbers** are told apart by any XML white space.
- **Colours** are `#RRGGBBAA` in hex, the last two digits the opacity. A reader also takes `#RRGGBB`,
  which is opaque, and Xournal's names: black, blue, red, green, gray, lightblue, lightgreen, magenta,
  orange, yellow, white.
- **A matrix** is nine numbers, `m11 m12 m13 m21 m22 m23 m31 m32 m33`, by rows. A point (x, y) of the
  element lies on the page at (m11·x + m21·y + m31, m12·x + m22·y + m32). The third column
  (`m13 m23 m33`) is `0 0 1`, and it leaves an area to see.
- **True or false** is `true` when true; the attribute is left out when false.

### What cannot be used

A number that is none, or out of its range, never costs the document. A reader puts it right or
leaves out what it belongs to:

| | |
| --- | --- |
| A page's side | above 14,400, it is 14,400; above 0 and below 1, it is 1; otherwise that of A4 (595 × 842), as when it is left out. |
| A point | is left out, with its pressure; so is a coordinate without its other one. |
| A pressure | is 1. Missing ones are 1 too, and those past the last point are left out. |
| A pen's width | is 1.41. |
| A stroke's angle | is 0. |
| A matrix | is that of the page's top left corner, without turn or scale. |
| A font's size | is the application's usual one. |

A `stroke` without points and a `text` without words are passed over. **QInk says that it repaired
the file and does not save over it**: Save asks for another name.

### `page`

`width` and `height`, each from 1 to 14,400 (200 inches, the most a PDF page has too).

### `background`

| Attribute | |
| --- | --- |
| `color` | The page's colour. White without a `background`. |
| `style` | The paper: `plain`, `ruled`, `lined`, `staves`, `graph`, `dotted`, `isodotted` or `isograph`. |
| `config` | The paper's settings, `key=value` with commas between; left out when there are none. |
| `pdf` | The PDF shown under the page's elements, by its name in the archive. The page has that page's size, and its paper is not drawn. |
| `pdfpage` | Which page of the PDF, from 0. Goes with `pdf`. |

`style` and `config` are Xournal++'s, with its keys and its usual values
([ADR 0028](adr/0028-page-backgrounds.md)): `r1` the spacing, `lw` the line width, `m1` the margin
(from the right if negative), `rm` rounds it to the grid, `bli` makes every so many lines bold, `blw` is
their width, `f1` and `f2` are the colours of lines and margin on a light page, `af1` and `af2` on a
dark one, as `0xAARRGGBB`, whose opacity is
not used. Settings that are not known are kept.

### `stroke`

The points, as `x y x y …`, are the element's text.

| Attribute | |
| --- | --- |
| `tool` | `pen`. A missing one is `pen`. |
| `color` | |
| `width` | The pen's width, from 0 to 14,400. |
| `pressures` | A factor of the width for each point, as many as there are points, none above 1,000. The line between two points is as wide as the mean of theirs. |
| `style` | `solid`, `dash`, `dashdot`, `dot` or `custom`. |
| `dashes` | For `custom`: the lengths of dashes and gaps by turns, starting with a dash, in pen widths. An odd number of them goes round twice. |
| `capStyle` | How the line ends: `butt` or `square`; round when left out. |
| `fill` | How opaque the inside is, 0 to 255, in the stroke's colour and on top of that colour's own opacity; not filled when left out. |
| `angle` | How far the stroke was turned since it was drawn, in degrees, clockwise; 0 when left out, as it is within 0.01 of that. It moves nothing, as the points lie where the turn left them: it is the angle of the box around the stroke when it is selected ([ADR 0062](adr/0062-strokes-remember-their-angle.md)). QInk writes it from -180 to 180. |

`dash` is `6 3`, `dashdot` is `6 3 0.5 3` and `dot` is `0.5 3`, in the same measure as `dashes`. At
most 64 lengths, none negative and not all together shorter than 0.05: otherwise the line is solid.

### `text`

The words are the element's text: XML characters, with a line feed as the only line break. A line is
never broken elsewhere, and lines start at the left.

| Attribute | |
| --- | --- |
| `matrix` | Places the text's top left corner. |
| `color` | |
| `family` | The font's family. Another is shown where it is missing; the name stays. |
| `size` | The font's size, in points, above 0 and up to 14,400. |
| `weight` | 1 to 1000: 400 is normal, 700 is bold. |
| `slant` | `italic` or `oblique`; upright when left out. |
| `stretch` | The font's width in per cent, 1 to 4000; the family's usual one when left out. |
| `underline`, `strikeout` | `true`, or left out. |
| `face` | The name of the style in its family, such as `Condensed Light`, where one was chosen by name. |

Why not the font string of Qt, as before: [ADR 0045](adr/0045-document-version-8.md).

### `image`

| Attribute | |
| --- | --- |
| `src` | The picture, by its name in the archive. |
| `matrix` | Places the picture, one of its pixels being 1 unit wide and high before the matrix. |

The picture's own resolution and its EXIF orientation are not used: a photo's turn is in its matrix.

A picture is a **PNG or JPEG** file, told by its first bytes, not by its name. It has at most
67,108,864 pixels (8,192 × 8,192), and no side is longer than 65,500.

A picture that breaks these rules, is cut short or cannot be decoded does not make the file
unreadable. QInk shows a crossed frame in its place, as large as the picture's header says or else
200 × 150, and writes its bytes back as they came. If they are neither PNG nor JPEG, the entry is
named by its hash with no suffix. A picture that `src` names and the archive lacks is shown the same
way, and its `src` is written again. An `image` with neither `src` nor data is passed over.
Why: [ADR 0046](adr/0046-pictures-in-files.md).

## Without an archive

The same XML stands alone on the clipboard (`application/x-qink-page`, `application/x-qink-elements`).
Pictures and PDFs are then in it, as base64:

- `<image matrix="…">base64</image>`, without `src`;
- `<pdf name="pdfs/<hash>.pdf">base64</pdf>` in the root, before the pages that show it.

QInk opens a file of plain or gzipped XML as well, which is how files were before version 6.

## Versions so far

QInk reads all of them, and will go on doing so. It writes the last.

| `docversion` | Written by | |
| --- | --- | --- |
| 0, 1 | MrWriter | The root is `MrWriter`; a missing `docversion` is 0 here. The files end in `.moj`. |
| 2 | QInk | The root is `QInk`. |
| 3 | | The size of text is in points as all else. In files before, it is multiplied by 96/72. |
| 4 | | `capStyle` and `fill`. |
| 5 | | The paper: `style` and `config`. |
| 6 | | The archive; before, the XML was gzipped, with its pictures in it. |
| 7 | | `pdf` and `pdfpage`. |
| 8 | | The font's own attributes; `custom` with `dashes`; `readversion`; elements are read by their place. |
| 9 | | `angle` on a `stroke`. QInk 0.5 to 1.0 open the files without it. |

Files before version 8 also have:

- `font` in place of the font's attributes on a `text`: a string of Qt's `QFont::toString()`. Between
  commas: family, size, size in pixels (-1 when `size` counts), a hint, weight, slant (1 italic, 2 oblique),
  underline, strikeout, and two more. Then either nothing or a style's name (Qt 5, whose weights go from 0
  to 99: 50 is normal, 75 bold), or six more, the fifth of them the stretch, and a style's name and
  whatever else (Qt 6);
- a `title` in the root, always the same words, and `type="solid"` on a `background`: they mean nothing;
- `style="solid"` on strokes that had other dashes than the three named.
