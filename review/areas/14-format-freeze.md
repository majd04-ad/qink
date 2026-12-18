# Area 14: Saving and loading (the `.qink` format as a design about to be frozen)

Status: DRAFT (unverified)
Reviewer: a14
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

This file judges the format itself, not the code paths around it (area 01) or hostile input
(area 02). Findings of those areas are referred to by ID and not repeated. Everything said about
behaviour was run on the review machine (Qt 6.8.3, GCC Debug build of the reviewed commit, through
the evidence kit) unless it says "from the code".

## Files read

Fully:
- `CLAUDE.md` (sections 6.4 and 7 are the format rules)
- `src/version.h` (44 lines; the only written history of `docversion`)
- `src/core/model/document.cpp` (837), `document.h` (113)
- `src/core/model/stroke.cpp` (495), `text.cpp` (160), `image.cpp` (197)
- `src/core/formats/qinkdoc.cpp` (56), `qinkdoc.h` (53), `numbertext.cpp` (154)
- `src/core/formats/container.cpp` (240), `container.h` (83), `sizelimit.h` (80)
- `src/core/formats/clipboardformat.cpp` (125), `xmlpieces.cpp` (138)
- `src/app/panels/snippetstore.cpp` (156), `src/app/appsettings.cpp` (75)
- `docs/line-based-file-format.md` (49), `docs/adr/0031-zip-container.md`, `0034-pdf-annotation.md`
- `artwork/io.github.majd04_ad.QInk.xml`
- `review/areas/01-saving-loading.md` (findings F-008 to F-015 and its freeze candidates),
  `review/areas/02-untrusted-input.md` (headings, freeze candidates, notes)

In part (the lines that write, read or decide something about files):
- `src/core/model/pagebackground.cpp` (20-170: style names and `config`), `src/core/geometry.cpp`
  (105-151: the matrix), `src/core/formats/recovery.cpp` (140-276: the description and pruning),
  `src/app/ui/mainwindow.cpp` (1119-1160, 2299-2319), `src/app/canvas/widget.cpp` (2350-2373),
  `src/core/editing/editor.cpp` (148-156), `src/app/canvas/tools/selecttool.cpp` (296-378),
  `src/core/formats/clipboardformat.h` (MIME names), `artwork/…QInk.desktop`, `artwork/macos/Info.plist`
- `docs/adr/0010`, `0017`, `0032` (14-73), `0036` and `0038` (searched for limits and numbers), all
  ADR titles; `docs/QInkDoc.md` (the Files section, 131-165)
- `tests/tst_fileformat.cpp` (searched for what it pins: versions, written XML), `tests/data/`
  (listing; `MrWriter.moj` unpacked)
- Outside the project: `QFont::toString`/`fromString` of qtbase v6.8.3, v6.10.1, v6.11.0 and dev;
  Xournal++ `LoadHandler.cpp` and `Control.cpp` (master)

Not read: see "Not covered".

## What 1.0 writes today

Written by the reviewed commit, unzipped (probe in `/opt/qink-review/scratch/a14/t1`, not evidence
of a finding). The archive: `mimetype` (stored, at offset 30: `mimetypeapplication/x-qink`),
`document.xml` (deflated, level 6), `images/<SHA-256>.png|.jpg` (stored), `pdfs/<SHA-256>.pdf`
(stored); names flagged UTF-8, no directory entries, no comment, every entry stamped with the
moment of saving.

```xml
<?xml version="1.0" encoding="UTF-8" standalone="no"?>
<QInk version="0.4.0" docversion="7">
    <title>QInk document - see https://github.com/majd04-ad/qink</title>
    <page width="595.276" height="841.89">
        <background type="solid" color="#ffffffff" style="plain"/>
        <layer>
            <stroke tool="pen" color="#01020380" style="dash" width="1.41732" pressures="1 0.333333 0.5 1e-09" capStyle="square" fill="128">10.1235 20.5 1234.57 0 1e-07 123457 1.23457e-05 1e+15</stroke>
            <text matrix="0.333333 0.123457 0 -0.123457 0.333333 0 100.123 200.988 1" color="#ff0000ff" font="DejaVu Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1">Hello
wörld שלום ]]&gt; &lt;&amp;&gt;</text>
            <image src="images/15647c47512d017c63a95db3498fd5f2ec4d7b4834ec96901cd312c8a7a0b8f5.png" matrix="1 0 0 0 1 0 5 6 1"/>
        </layer>
    </page>
</QInk>
```

The model held `595.27559055 x 841.88976378`, width `1.41732283`, points `10.123456789`,
`1234.56789`, `123456.789`, and a matrix of thirds: every number is written with 6 significant
digits. Read back and written again, the XML is the same byte for byte.

## Findings

F-022 is unused: it was taken for "a pasted text with a control character
makes the document impossible to save" before I saw that area 01 has it as **F-008**. My runs
confirm F-008 (form feed, vertical tab, U+0001, NUL, U+FFFE, U+FFFF and a lone surrogate each make
`toQInkXml` return nothing; the paste path `widget.cpp:2369-2373` to `editor.cpp:148-156` filters
nothing). The format side of it is freeze candidate 4 below.

### F-023 · high · Saving and loading · Text written by a QInk built with Qt 6.11 or newer loses its font and size in the release packages (Qt 6.8), without a word, and saving there makes it permanent

- **Where**: `src/core/model/text.cpp:68` (writes `m_font.toString()`), `:85` (reads with
  `m_font.fromString(...)`, result not looked at)
- **Status**: proven (test)
- **What is wrong**: the `font` attribute of `<text>` is whatever `QFont::toString()` of the Qt in
  use returns: a comma-separated list that belongs to Qt, not to QInk. Qt 6.11.0 made it longer
  (the style name always, then the number of font features and of variable axes: 19 fields or
  more instead of 16 or 17; Qt's release notes for 6.11.0 list it as QTBUG-141412).
  `QFont::fromString()` of Qt 6.8 to 6.10 refuses more than 17 fields: it returns false before it
  sets anything, in every patch release of those lines (6.8.3, 6.8.6, 6.9.3 and 6.10.3 were read).
  So two builds of the same QInk, both writing `docversion` 7, do not read each other's text.
- **How it fails**: the release packages carry Qt 6.8 (`.github/workflows/release.yml:94`, `:234`,
  `:384`: `version: '6.8.*'` for the AppImage, Windows and macOS; ADR 0012, ADR 0017); a QInk built
  on a current distribution uses that distribution's Qt (ADR 0017 line 17: "its one user builds with a
  current Arch Linux Qt"; Qt 6.11.0 to 6.12.1 are released, so that build very likely writes the
  long form already: inferred from the ADR and Qt's tags, its files were not seen). Write a 24 point bold serif title in the Arch build and open the file
  in the AppImage, the Windows zip or the macOS app: no warning (the version is the same), and
  the title shows in the application's default font, `Sans Serif` 9 point in the run here (box
  182 x 28 units becomes 57 x 10). Every text of the document is affected. Save, and the file
  says `font="Sans Serif,9,..."`: family, size, weight and slant are gone for the Arch build too.
  The words of the text are kept. The other direction works (Qt 6.11.0, run: it reads 10, 11, 16
  and 19 fields). The clipboard (`application/x-qink-elements`) and saved drawings carry the same
  attribute, so a paste from the one build into the other loses the font the same way.
- **Evidence**: `review/evidence/F-023/` (`tst_f023_font_string.cpp`, its log, and
  `qt-qfont-excerpts.txt`: the two Qt functions with their URLs). Built with Qt 6.8.3:
  `QWARN QFont::fromString: Invalid description 'DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0'`,
  then `Actual (qt611->m_font.family()): "Sans Serif"`, `Expected: "DejaVu Serif"`. The 19-field
  string is what Qt 6.11.0 returns: `qt611_fontstring.py` and its log, run by the verifier on
  Qt 6.11.0 (PySide6-Essentials 6.11.0), print
  `toString: DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0 | fields: 19`.
  **Proven by running**: Qt 6.11.0 writes that string; Qt 6.8.3 refuses it and `Text::fromXml`
  keeps a default font. **Read in Qt's sources, not run**: 6.9, 6.10 and 6.8.4 to 6.8.6 refuse it
  too; 6.11.3 and 6.12.1 write it too. **Not run**: a QInk built with Qt 6.11 (nothing in QInk
  touches the string between `QFont` and the file, `text.cpp:68` and `:85`).
- **Why it happens**: `writer.writeAttribute(QXmlStreamAttribute("font", m_font.toString()));` and
  `m_font.fromString(font.toString());`. The string also carries Qt's enum numbers (style hint
  `5`, style, capitalisation, spacing type, style strategy `1`) and, in MrWriter's files, Qt 5's
  10 fields with weights from 0 to 99, which only Qt's own reader knows how to convert.
- **Suggested fix**: give a text attributes of QInk's own, such as `family`, `size` (page points),
  `weight` (100 to 900), `italic`, `underline`, `strikeout`, and whatever else the font dialog can
  set that QInk means to keep; `docversion` 8. Keep reading `font` for files up to 7, but with a
  reader of QInk's own that takes the fields it knows by position and ignores any after them,
  so that no Qt can refuse a file; that reader must take the 10 and 11 field form of MrWriter
  (weights 0 to 99), the 16 and 17 field form, and the 19 or more fields that builds with Qt 6.11
  and 6.12 have already written. If the attribute is to stay as it is for 1.0, the least is:
  cut the string to its first 17 fields before `fromString` (the 17th is the style name, which may
  be empty), and write a string QInk builds itself from the font's values, never `toString()`.
- **Test to add**: `tst_fileformat`: the two tests of the evidence (a text with the Qt 6.11 form
  keeps family, size and weight; what is written for a known font equals a literal string, so that
  a Qt upgrade cannot change the format unnoticed).
- **Related**: area 01's freeze candidate FF-3 names the same attribute as a risk for the future;
  this shows it has happened with Qt 6.11. ADR 0010 (text sizes), ADR 0017, CLAUDE.md 6.4 and 7.
  No ADR chose the attribute's form (searched `docs/adr/` for `QFont`, `toString`, "font").
- **Format impact**: yes.
- **Verification**: read `QFont::toString`/`fromString` in qtbase at v6.8.3 (local clone), v6.8.6-lts-lgpl,
  v6.9.0, v6.9.3, v6.10.0, v6.10.3, v6.11.0, v6.11.3 and v6.12.1 and the 6.11.0 release notes;
  rebuilt and re-ran the test on Qt 6.8.3 (same two failures); ran `QFont::toString()` on a real
  Qt 6.11.0 and got the test's 19-field string; `text.cpp:85` and its only caller
  (`document.cpp:445-453`) do not look at the result. Severity high holds: silent loss of every
  text's font and size between builds that both exist today, and the attribute is about to be frozen.

### F-024 · high · Saving and loading · What a later version puts inside an element 1.0 does not know (deleted strokes, a page inside a template, the text of an embedded drawing) is shown and saved by 1.0 as the page's own ink

- **Where**: `src/core/model/document.cpp:61-64` (`isStart`: the local name only), `:328-341`
  (`readPagePart`: no parent, no depth), `:589-621` (every start tag of the document is offered
  to it), `:470-485` (`readPiece`, the same on threads)
- **Status**: proven (test)
- **What is wrong**: the reader does not read a tree. It walks every start tag and acts on each
  `page`, `background`, `stroke`, `image`, `text` and `pdf` it meets, at any depth and in any XML
  namespace. An element it does not know is passed over, but what is inside it is read as if the
  wrapper were not there. There is no way for a later version to add something that 1.0 leaves
  alone, and nothing written says which names are taken.
- **How it fails**: five `docversion="8"` pages, each with one stroke of its own and one addition
  a 1.x could make. 1.0 reads: `<deleted>` with two strokes: three strokes on the page;
  `<template>` holding a `<page>`: a second page in the document; an `<svg>` (SVG's namespace)
  with `<text>` and `<image>`: a text and a picture; `<x:stroke>` of another namespace: a second
  stroke; `<comment><text>`: a text. A `<background>` anywhere inside a page also sets that
  page's colour and paper (`<theme><background color="#000000ff" style="graph"/></theme>` made
  the page black graph paper), and a second `<layer hidden="true">` is shown. The user sees one
  box when the file opens (F-012), then ink that was deleted or hidden in 1.x, and Ctrl+S writes
  it as ordinary ink. The other face of the same reader: a `text` or `stroke` element that has a
  child element, at any depth and in any namespace (`<text>a<span>b</span></text>`, SVG's
  `<text><tspan>`, `<stroke>1 1 2 2<time>5</time></stroke>`), or one of the four names inside
  `<title>` before the first page, makes 1.0 refuse the whole file ("could not be opened").
- **Evidence**: `review/evidence/F-024/` (`tst_f024_unknown_elements.cpp`, 5 of 5 rows fail; the
  log shows what each page holds; `tst_f024_more_probes.cpp` and its log, added by the verifier,
  show the nested background, the hidden layer and the three refusals).
- **Why it happens**: `readPagePart` is called for every start element (`document.cpp:618`) and
  asks only `reader.name() == name`; `QXmlStreamReader::name()` is the name without its prefix.
  The refusals: `readElementText()` (`text.cpp:76`, `stroke.cpp:397`) is called with its default,
  `ErrorOnUnexpectedElement`, and `document.cpp:339-341` refuses a known name before any page.
- **Why it cannot wait**: it is the 1.0 reader's behaviour toward files that do not exist yet. Once
  1.0 is out, every later version must avoid these six names everywhere in `document.xml`, also
  inside foreign markup (SVG has `text` and `image`), can never hide or set aside content by
  wrapping it, and can never give a `text` or `stroke` a child element. Layers that can be
  hidden, a bin, groups, alternative content: possible only with a second set of element names
  for strokes, texts and pictures that 1.0 must not show (or in another ZIP entry, which 1.0
  drops on save). That is the price, paid in every later version; it is not a wall.
- **Suggested fix**: read as a tree, in the reader 1.0 ships. Root `QInk` or `MrWriter`; in it
  `title`, `pdf`, `page`; in a page `background` and `layer`; in a layer `stroke`, `image`,
  `text`; anything else, and any element with a namespace, is skipped with all it holds
  (`skipCurrentElement()`), and the document remembers that something was skipped. What QInk
  writes today and `tests/data/MrWriter.moj` have exactly this nesting; whether an older QInk or
  MrWriter ever wrote elements straight under `page` needs one look at their sources before the
  rule is made strict (if so, the three element names are taken under `page` too); the project's
  own tests hold strokes straight under `page` (`tests/tst_fileformat.cpp:913`, `:916`), so the
  simplest rule accepts the three names under `page` and under `layer`. Decide also what a child
  element inside `text` and `stroke` means to 1.0 and call `readElementText` accordingly
  (`IncludeChildElements` keeps the words of a later rich text, `SkipChildElements` fits a
  stroke). `XmlPieces::cut` already cuts pages only as children of the root. Then write the rule
  down (freeze candidate 1): ODF had `office:process-content` for the same question, whether a
  reader looks inside a foreign element.
- **Test to add**: `tst_fileformat`: the rows of the evidence test; plus one that the files in
  `tests/data` read as before.
- **Related**: F-012 (area 01: the newer file is saved over, unknown content stripped; area 01
  calls F-024 "the same finding", but the two have different causes and fixes: F-012 is the Save
  path and what the model keeps, F-024 is the grammar the reader accepts; fixing either leaves the
  other), F-026, freeze candidate 1, area 01's FF-1, CLAUDE.md 6.4. No ADR chose the flat reading.
- **Format impact**: yes (no change to what is written; the grammar readers accept is part of
  what is frozen).
- **Verification**: read `document.cpp:61-64`, `:328-456`, `:459-492`, `:565-643` and the two
  `fromXml`; rebuilt and re-ran the test (5 of 5 rows fail as described); added probes for the
  nested `<background>`, a hidden second layer and child elements inside `text` and `stroke`
  (the last refuse the whole file). It is a defect of its own beside F-012. Severity high kept
  under the clause "a file-format mistake that cannot be fixed after the 1.0 freeze": no file
  that exists today is harmed, and a later version can route around it with new element names,
  so by harm to today's user alone it would be medium (a judgement the main session may revisit).

### F-025 · medium · Saving and loading · A document with more than 9,998 different pictures is saved without a word and can never be opened again

- **Where**: `src/core/formats/container.cpp:149-152` and `container.h:31` (the reader's
  `MaxEntries = 10000`); nothing in `Container::build` (`container.cpp:47-114`) or
  `Document::qinkFileData` (`document.cpp:645-694`)
- **Status**: proven (test)
- **What is wrong**: the reader refuses an archive of more than 10,000 entries; the writer writes
  any number. Each different picture and each PDF is one entry, beside `mimetype` and
  `document.xml`.
- **How it fails**: a document grown past 9,998 different pictures: Save works. Opening says only
  that the file could not be opened; the log has "A ZIP archive with more than 10000 entries is
  not read". The work is in the file but QInk will not read it. In the test, 100 pages with 9,999
  pictures of 2 x 2 pixels (3.7 MB) do this; with 9,998 the file opens.
  How an honest user gets there: QInk takes pictures one at a time (a paste,
  `widget.cpp:2363`, or one dropped file, `:2497`; several files dropped together are not taken),
  the same picture used twice is one entry, and a PDF is one entry however many pages it has. So
  it takes 9,999 separate pastes or drops into one document (a notebook of pasted screenshots or
  phone scans kept for years in one file), or one imported `.xopp` that holds as many. Rare. But
  nothing warns on the way, there is no way back once it is saved except a later QInk with a
  higher limit, and (from the code) copies of unsaved work are read by the same reader
  (`document.cpp:234` is its only caller), so they cannot be restored either.
- **Evidence**: `review/evidence/F-025/` (`tst_f025_entry_limit.cpp` and its log).
- **Why it happens**: the limit was set against crafted files (ADR 0031 lines 54-55, "Against
  crafted files ...: at most 10,000 entries", with no reason given for the number; kept by
  ADR 0036 line 86) and only on the reading side. Neither ADR says that QInk may write what it
  will not read: the limit is a decision, the missing check on the writing side is not. For bytes the writer does measure "as opening will measure it"
  (`document.cpp:666-682`); the entry count was left out.
- **Why it matters for the freeze**: the limit is part of the format. A later version that keeps
  one entry per page (ADR 0031 lines 12-13 name "a thumbnail, recordings, attachments" as content
  to come) must stay under what 1.0 accepts, or 1.0 cannot open the file at all; ADR 0034 line 59
  already speaks of a PDF of 17,150 pages (one entry today, more than 10,000 with anything kept
  per page).
- **Suggested fix**: one rule for both sides. Raise the reader's limit to a number no honest
  document reaches (libzip keeps the archive's directory in memory, so the cost grows with the
  number of entries, not with what they hold; not measured here), or count while saving and refuse with a reason, as the size check does. State the number in the
  format's description.
- **Test to add**: `tst_fileformat`: whatever `saveQInk` returns true for, `loadQInk` opens, at the
  entry limit and one past it.
- **Related**: ADR 0031 ("at most 10,000 entries"), ADR 0036, F-016 (area 02, the same shape of
  defect for the picture size limit).
- **Format impact**: yes (the number of entries a reader accepts).
- **Verification**: read `container.cpp:47-114` and `:135-175`, `container.h:31`,
  `document.cpp:645-694`, ADR 0031 and ADR 0036 line 86; rebuilt and re-ran the test (9,998
  pictures open, 9,999 are saved and refused). Medium kept: the way there is long (pictures come
  in one at a time, checked in `widget.cpp`), the effect is the whole document, and the fix is a
  few lines; the freeze side is candidate 5.

### F-026 · low · Saving and loading · A `docversion` that is missing or not a whole number is taken for MrWriter's 0: every text grows by a third and nothing is said

- **Where**: `src/core/model/document.cpp:594` and `:525` (`attributes.value("docversion").toInt()`),
  `:450-452` (text sizes times 96/72 below version 3), `:592` (the root's name is looked for, not
  required)
- **Status**: proven (test)
- **What is wrong**: `toInt()` gives 0 for anything that is not a plain integer, and 0 is the
  version of upstream MrWriter. So `docversion="7.1"` or `"8-beta"`, or a `<QInk>` root without
  the attribute, is read as a file older than 3: no "newer version" notice, and each text's point
  size is multiplied by 96/72. A document with another root (`<xournal>` with `<page>`s) is read
  the same way.
- **How it fails**: a later QInk that writes `docversion="7.1"` for a small addition, or another
  program that writes `.qink` and leaves the attribute out: 1.0 opens it silently with 12 point
  text at 16 points, and saves it so.
- **Evidence**: `review/evidence/F-026/` (`tst_f026_docversion.cpp`: `7.1`, `8-beta` and no
  attribute give size 16 and `isFromNewerVersion()` false).
- **Why it happens**: no check of the conversion; the comment at `document.cpp:310` ("Files without
  a docversion are upstream MrWriter's") is right only for the root `MrWriter`.
- **Suggested fix**: 0 only for a `MrWriter` root without the attribute. A `QInk` root whose
  `docversion` is missing or does not read as a non-negative integer counts as newer (the notice,
  no scaling). Refuse a root that is neither. Write into the format's description that
  `docversion` is a decimal integer and will stay one.
- **Test to add**: `tst_fileformat`, beside `docversion` rows at lines 454-463: the rows of the
  evidence test.
- **Related**: F-012, F-024, ADR 0010, freeze candidate 1.
- **Format impact**: no (a sentence in the description; no file QInk writes changes).
- **Verification**: read `document.cpp:525`, `:592-599`, `:450-452` and `version.h:24-42`; rebuilt
  and re-ran the test (`7.1`, `8-beta` and a `QInk` root without the attribute give 16 points and
  no notice; `" 8 "` reads as 8). ADR 0010 gives 0 and 1 to MrWriter only; nothing chose 0 for an
  unreadable value. No file that exists is read wrongly, so low holds.

### F-027 · low · Saving and loading · There is no description of the `.qink` format, and the file named as its notes describes a format that was never built

- **Where**: `docs/line-based-file-format.md` (all of it), `CLAUDE.md:45` and `:108`,
  `src/version.h:24-42`
- **Status**: proven (test)
- **What is wrong**: the format about to be frozen is defined only by the code, by the comment
  in `version.h`, and piecemeal by the ADRs that changed it (0008, 0009, 0010, 0024, 0028, 0031,
  0034, 0036: each records one change, none describes the whole).
  `docs/line-based-file-format.md`, which CLAUDE.md lists as "the line-based file
  format notes", is upstream's draft of a different, line-based format
  (`MrDoc; doc-version:1; app-version:0.0.1`) that nothing reads or writes. A third party cannot
  write a reader from `docs/`, and neither can a later maintainer check a change against
  anything but today's behaviour.
- **How it fails**: every question of this review (units, the order of a matrix, which colours,
  which characters, what an old reader does with new content) had to be answered by running the
  code. After 1.0, "what the code happens to accept" is the format, including its accidents
  (F-024, F-026, `nan`).
- **Evidence**: `review/evidence/F-027/` (`check.log`: the commands and their output, for the
  first two differences below; `check-v14.log`, added by the verifier: one command for each of
  the others).
- **Differences between `docs/` and the code**:
  - `docs/line-based-file-format.md:1-49`: not the format (above).
  - `CLAUDE.md:108` names `src/xopp.cpp`; the file is `src/core/formats/xopp.cpp`.
  - `docs/adr/0031-zip-container.md:55-58` ("each entry and all entries read together unpack to
    at most 1 GiB"): replaced by ADR 0036 (ask above 1 GiB, stop at half the memory); ADR 0031
    itself does not say it was amended.
  - `docs/QInkDoc.md:133` ("each picture ... kept exactly as it came in"): true for PNG and JPEG
    files only; any other picture file and every pasted picture is encoded as PNG
    (`image.cpp:109`, `:63-78`).
  - Said, but only in the ADR of one change, where nobody looking for the format finds it:
    `fill` is how opaque the inside is, in the stroke's colour (ADR 0024 lines 20-21; the code,
    `stroke.cpp:238`, multiplies it with the colour's own alpha); `pressures` are relative to
    the pen width (ADR 0009 lines 33-34); a page is measured in points (ADR 0010 lines 8-9); at
    most 10,000 entries and the size question (ADR 0031 line 55, ADR 0036); `pdfpage` counts
    from 0 (only `src/version.h:40`). (The reviewer's draft said these were written nowhere;
    corrected by the verifier.)
  - Said nowhere in `docs/` (searched for `RRGGBB`, `exif`, `m11`, `m31`, "mean of"): a segment
    of a stroke is as wide as the mean of its two ends (`stroke.cpp:66-67`); a matrix is nine
    numbers `m11 m12 m13 m21 m22 m23 m31 m32 m33` with the move in `m31 m32`
    (`geometry.cpp:109-151`); a colour is `#RRGGBBAA` (`qinkdoc.cpp:9-39`); a picture is as large
    as its pixels, one pixel one unit, before its matrix, and its EXIF turn is not applied
    (`image.cpp:31`, `:113-139`).
- **Suggested fix**: one file, `docs/file-format.md`, that says what a `.qink` of docversion 7 (or
  8, after the changes chosen here) is and what a reader does with what it does not know;
  remove or clearly mark the old draft; correct CLAUDE.md. Add files written by the 1.0 release
  candidate to `tests/data/` and a test that later builds read them to the same page summaries
  (freeze candidate 3).
- **Test to add**: `tst_fileformat`: golden files, see candidate 3.
- **Related**: CLAUDE.md 6.4, 6.5; area 11 (manual and docs).
- **Format impact**: no.
- **Verification**: checked every listed difference against the files (commands and output in
  `check-v14.log`). The main claim holds: no file describes the format, and
  `docs/line-based-file-format.md` is a draft nothing reads or writes. Three "said nowhere"
  items were wrong (fill, pressures and the unit are in ADRs 0024, 0009 and 0010; the limits are
  in ADRs 0031 and 0036) and are corrected above. `proven (test)` kept: the two logs show each
  check; low holds (a documentation gap, though the one that matters most at a freeze).

## Format freeze candidates

Ranked. The first three should not ship as they are; 4 to 6 need a decision written down; the
rest are small and cheap now.

**1. No rule for what an older reader does with a newer file (F-012, F-024, F-026).**
*Today*: `docversion` above 7 sets a flag and logs (`document.cpp:595-598`, `:534-537`); the window
shows one box, "This file was saved by a newer version of QInk. Parts of it may not be shown, and
saving it with this version may remove them." (`mainwindow.cpp:2313-2319`). Then, from a
`docversion="8"` file crafted for this review (meta data, a page label, `tool="highlighter"`,
`style="wavy"`, `capStyle="arrow"`, paper `hexagons`, an `<audio>`, a `<link>`, a second layer
marked hidden, a `<deleted>` bin, entries `audio/lecture.ogg` and `meta.xml`): the highlighter
stroke is not shown; wavy and arrow become solid and round; `hexagons` becomes `plain` but keeps
the other paper's `config`; the hidden layer's and the bin's strokes show as ink; saving writes
`docversion="7"`, one layer, and drops every unknown element, attribute and ZIP entry; opened
again, no notice. Clipboard pastes and saved drawings read the same way without any notice
(`clipboardformat.cpp:88`, `snippetstore.cpp:136`).
*Why now*: this is the one thing a later release cannot repair, because it is 1.0's own behaviour.
There is no way for 1.1 to add something 1.0 must not ignore or must not drop.
*What to change*: (a) the tree reader of F-024, with the written rule "an element a reader does
not know is skipped with all it holds; an attribute it does not know is ignored". (b) A second
number beside `docversion`: the lowest reader version that may open the file, as Xournal++ has
(`META-INF/version`: `current=` and `min=`) and Matroska (`DocTypeVersion` and
`DocTypeReadVersion`). 1.0 writes `docversion="8" readversion="8"`, refuses a file whose
`readversion` is above its own with a clear message, and opens one with only `docversion` above
its own as it does now. (c) 1.0 never writes over a file it flagged as newer: Save becomes Save
As (F-012). (d) `docversion` is an integer (F-026). (e) Say whether unknown ZIP entries are kept;
the simple rule is that they are dropped and (c) protects the original.
*Cost*: reader rewrite of about 60 lines, one attribute, the Save path, tests in `tst_fileformat`
and `tst_commands`; a version bump only if (b) is written.

**2. A text's font is Qt's private string (F-023).** *Today*: written at `text.cpp:68`, read at
`:85`: `font="DejaVu Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"` with Qt 6.8,
`font="DejaVu Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1,,0,0"` with Qt 6.11, which Qt 6.8 refuses.
*Why now*: every 1.0 file with text would carry it, and every later reader would have to parse
whatever each Qt wrote. *What to change*: own attributes, `docversion` 8, old form read
by QInk's own reader. *Cost*: writer and reader of `Text`, the `.xopp` mapping untouched, a
golden-string test; files up to 7 read as before.

**3. No description and no golden files (F-027).** *Today*: old versions are tested by putting
`docversion="0"` to `"8"` on XML made from `tests/data/parts/*.part.moj`
(`tst_fileformat.cpp:454-463`, `:528-531`); the only real files are MrWriter's
(`tests/data/MrWriter.moj`, version 0.03, docversion 0, and `pen_button_menu.moj`). There is no
file as QInk 0.1 to 0.4 wrote it (docversion 2 to 5 gzipped, 6 and 7 as ZIP), and no test compares
a whole written `document.xml` with a kept one (only fragments, for example `:1293`). *What to
change*: `docs/file-format.md`; `tests/data/format/` with one file per docversion that was ever
released, and two or three written by the 1.0 release candidate (ink, text, pictures, a PDF, each
paper), read in a test to their `pagesummary.h` text; one test that writes a fixed document and
compares `document.xml` byte for byte. Say in the description when old versions may be dropped
(today: never, CLAUDE.md 6.4), or that they never are. *Cost*: a day of writing, no code.

**4. Which characters a text may hold (F-008).** *Today*: the text goes into the XML as it is
(`text.cpp:69`). Characters XML 1.0 cannot hold make the writer fail and the document unsaveable
(F-008). `\r\n` and `\r` are written raw and come back as `\n` (the parser's line-end rule): not
the same text, harmless. Tab, leading and trailing spaces, U+0085, U+2028, emoji and Hebrew survive
(logical order; a text is always laid out left-aligned from its matrix, `text.cpp:157`, there is
no direction or alignment to store). *What to decide*: the description says a text is XML 1.0
character data with `\n` as its only line break; QInk removes what does not fit where text comes
in. No escape scheme is needed, and none should be invented later.

**5. The entry limit, and reading every entry (F-025).** Besides the number: the reader unpacks
every entry that is not `document.xml` or `mimetype` into memory before it reads the pages
(`document.cpp:252-257`), known or not, and counts them all against the size question of ADR 0036.
A 1.x file with 2 GB of recordings would be asked about, or refused, by a 1.0 that would not use
them. *What to change now*: unpack an entry when a page names it; count only what is named.

**6. Numbers.** *Today*: every number is `QString::number(value, 'g', 6)` or `NumberText` with the
same result (ADR 0038): 6 significant digits, `.` as the decimal sign whatever the system language
(area 01 checked a German locale), exponent forms such as `1e-07` and `1e+15`, `-0` written as `0`,
and `nan` and `inf` written and read back as such (`width="nan"`, a point `1 inf`; area 02 F-018).
Precision depends on where a point is: 0.0001 unit near the top left, 0.001 from 100, 0.01 from
1,000, 1 unit past 100,000. On an A4 page that is far below anything visible; the first save
moves each value once and later saves change nothing (probe: second write equal to the first).
Nothing is recomputed on load except text sizes of files older than 3, once. *What to decide*:
the description gives the grammar (a finite decimal, optional exponent, no `nan` or `inf`: the
reader refuses or repairs them, see F-006 and F-018) and the units (1/72 inch for coordinates,
widths, page sizes and text sizes; pressures are factors). A later version may write more digits
without breaking any reader, so the precision itself is not frozen. The matrix: say that its
third column must be `0 0 1`; today the reader takes any nine numbers, a perspective included
(`geometry.cpp:132-151`).

**7. Line patterns** are area 01's F-013 and FF-2 (four names, anything else written as solid).
Nothing to add, except that the fix should be made with candidate 2 in one version step.

**8. Markup that is written and means nothing.** `<title>` holds a fixed sentence with the
project's URL, not the document's title (`document.cpp:722-724`); a later real title cannot use the
name, since 1.0 rewrites it. `<layer>` is written once a page and never read (`:762`): 1.0 merges
several layers. `type="solid"` on `<background>` is never read (`:747`). `tool="pen"` is the only
value; a stroke with another is dropped silently (`:402`). `capStyle` is the one attribute in
camel case (`pdfpage`, `docversion` are not); it is Xournal++'s name. *What to decide*: either drop
`title` and `type` in the version that changes the font, or say in the description that they are
fixed text; say that a page has exactly one layer in this version.

**9. Colours.** One form everywhere, `#RRGGBBAA` (stroke, text, background), which is good. The
reader gives an invalid colour, drawn black, for anything else that starts with `#`, for example
`#ff0000` (`qinkdoc.cpp:9-23`, `:41-54`; probe: "color #ff0000 read as INVALID"), and takes
Xournal's eleven colour names. The paper's `config` holds colours in Xournal++'s own form inside
a `k=v,k=v` string. *What to decide*: write the form down; accept `#RRGGBB` as opaque, or refuse.

**10. Pictures and PDFs.** Stored as they came if PNG or JPEG, otherwise as PNG; named by the
SHA-256 of their bytes with `.png` or `.jpg` (`image.cpp:80-94`); a PDF as it came, password and
all, `pdfs/<SHA-256>.pdf`, the password never stored (ADR 0034). The reader does not ask that a
name is a hash or lies in `images/`, takes any format a Qt plugin decodes (area 02 F-017), and does
not compare content with name; saving names everything anew, so two files claiming one name cannot
survive a save. *What to write down*: PNG and JPEG only; the picture's size is its pixels, its
resolution and EXIF turn are not used (the turn is in the matrix from the moment it is dropped,
`image.cpp:113-139`); names are for the writer's convenience and a reader takes any.

**11. The neighbours.** Clipboard: `application/x-qink-page` and `application/x-qink-elements`
hold the same XML with `docversion`, pictures and PDFs inline as base64; a paste from a newer QInk
drops what is unknown without the notice. Saved drawings: `.qink` files named
`<time in ms, 15 digits>-<8 hex>.qink` in `snippets/`, never rewritten, so an older QInk cannot
damage a newer one's; one it cannot read is skipped silently (`snippetstore.cpp:136-139`).
Recovery: the `.json` beside a copy has `version` 1 (`recovery.cpp:147-158`); one with a higher
version is not read (`:169`), so the copy is neither offered nor ever pruned, and the user of the
older build is not told that unsaved work lies there. `prune` deletes every file older than a
week in `recovery/` whose name does not end in `.qink`, `.json` or `.lock` (`:262-264`): a later
version that keeps another kind of file beside a copy loses it to a 1.0 started on the same
data folder. Settings: `QInk.conf`, INI, no version key. *What to decide*: paste and saved
drawings follow candidate 1's rule; `prune` leaves what it does not know.

**12. Identification** is in good shape: `mimetype` first, stored, no extra field, so
`mimetypeapplication/x-qink` stands at offset 30 as in ODF and EPUB, and the MIME file matches it
there (`artwork/io.github.majd04_ad.QInk.xml`). The root records the writing version
(`version="0.4.0"`, without `-beta.1`). Open points, all small: the root has no XML namespace
(adding `xmlns` now costs today's reader nothing: in the probe a root with a default namespace
reads as before); older gzipped `.qink` and `.moj` are known by extension only, and the MIME file calls
`*.moj` a kind of ZIP, which they are not; a `.qink` without `mimetype` is accepted, one with
another content refused (`document.cpp:246-249`).

### What the format cannot say yet, and whether it can be added later

Under today's reader (before candidate 1):

| Need | What 1.0 does with a later file that has it | Door |
|---|---|---|
| Layers (names, hidden) | merges all layers; hidden ones show; saves one | closed (F-024) |
| Time of a stroke, element identity for syncing | attribute ignored, dropped on save | open, but an id cannot be relied on after a 1.0 edit |
| Document metadata (title, author, dates) | ignored, dropped; `<title>` is taken | open, lossy |
| Links, tags, page labels | ignored, dropped | open, lossy |
| Audio, embedded fonts (new ZIP folders) | unpacked into memory, counted against the size limit, dropped on save | open, lossy and costly (candidate 5) |
| A picture as a page's background | attribute ignored: paper shown, dropped | open, lossy (as PDFs were for 0.3) |
| New kinds of stroke, line end, pattern, paper | stroke not shown, or shown as round, solid, plain; saved so | open, lossy, silent |
| Anything that must not be shown or dropped by an old reader | no way to say so | closed |

With candidate 1 every row becomes "skipped, said so, original kept", and the last row has an
answer (`readversion`).

### Practice elsewhere (sources)

- Xournal++ `.xopp` (zipped form): `META-INF/version` holds `current=<n>` and `min=<m>`; a newer
  file asks "The file being loaded has a file format version newer than the one currently
  supported by this version of Xournal++, so it may not load properly. Open anyways?" (read in
  <https://github.com/xournalpp/xournalpp/blob/master/src/core/control/xojfile/LoadHandler.cpp> and
  `src/core/control/Control.cpp`, fetched 2026-12-18).
- Matroska/EBML: `DocTypeVersion` and `DocTypeReadVersion`, the lowest version a reader needs
  (RFC 8794, <https://www.rfc-editor.org/rfc/rfc8794.html>; cited from memory of the RFC, the
  search confirmed the element, not its wording).
- OpenDocument: `mimetype` first, stored, no extra field; foreign elements, with
  `office:process-content` saying whether a reader looks inside them (ODF 1.0 to 1.2, deprecated
  since; from the issue tracker, not the specification's text)
  (<https://issues.oasis-open.org/browse/OFFICE-2050>, <https://issues.oasis-open.org/browse/OFFICE-4034>,
  <https://bz.apache.org/ooo/show_bug.cgi?id=41809>).
- PNG: each chunk says by its name whether a reader may skip it and whether an editor may copy it
  unknown (critical/ancillary, safe-to-copy), the same two questions as candidate 1 (from memory;
  not looked up again).
- Qt: `QFont::toString`/`fromString`,
  <https://github.com/qt/qtbase/blob/v6.8.3/src/gui/text/qfont.cpp> and
  <https://github.com/qt/qtbase/blob/v6.11.0/src/gui/text/qfont.cpp> (fetched; excerpts in
  `review/evidence/F-023/`).

Krita's `.kra` and OpenRaster were not looked up.

## Design notes

- **ZIP time stamps.** Every entry carries the moment of saving (in the probe's first bytes: DOS
  time 21:57:44, 2026-12-18), so saving an unchanged document twice gives different bytes. A fixed
  stamp would make saves reproducible, which helps sync tools, backups that compare content, and
  byte-for-byte tests. Not a freeze matter: readers ignore the stamps.
- **Pictures keep their metadata.** A dropped JPEG is stored as it came (ADR 0031), with its EXIF
  data: a photo's place and time travel inside the `.qink` to whoever gets it. Worth a line in
  the manual, or a choice when the picture comes in.
- **`application/x-qink`.** The `x-` form is what Xournal++ and Krita use too; it is in every file
  from 1.0 on. If a registered `application/vnd.…+zip` name is ever wanted, now is the last cheap
  moment.
- **ADR 0010's 96/72** assumes the old file was written on Linux or Windows; a MrWriter file from
  macOS (72 DPI) gets its text enlarged by a third. The ADR says "the size they had on Linux and
  Windows screens"; nothing to change now, but the description should say it.
- **6 significant digits** rather than a fixed number of decimals makes precision depend on
  position. It is enough for any page a person writes on; a fixed 4 decimals would be simpler to
  explain. Can change later without a version step.

## Notes for other areas

- **Area 01**: F-008 confirmed independently, also for U+FFFE, U+FFFF, NUL and a lone surrogate;
  the Qt 6.11 font change (F-023) turns your FF-3 into a present defect.
- **Area 02**: `document.cpp:252-257` unpacks every entry of the archive, named by a page or not.
- **Model and undo / Tools**: `stroke.cpp:448` `sqrt(_transform.determinant())` is NaN for a
  mirroring transform; dragging cannot make one today (`selecttool.cpp:357-367` clamps), but any
  later flip command would save `width="nan"`. `selecttool.cpp:317-352` divides by the box's
  width and height.
- **Tests**: no file in `tests/data` was written by any QInk release (docversion 2 to 7); the
  written XML is pinned only in fragments. `Text::fromXml` ignoring `fromString`'s result has no
  test.
- **Manual and docs**: `docs/QInkDoc.md:133` "kept exactly as it came in" (see F-027); the manual
  does not say what happens with a file from a newer version.
- **Packaging**: `artwork/io.github.majd04_ad.QInk.xml` declares `*.moj` a sub-class of
  `application/zip` (they are gzipped XML); `artwork/macos/Info.plist` lists extensions only, no
  type identifier for `.qink`.
- **Recovery (area 01)**: `recovery.cpp:262-264` deletes unknown files after a week;
  `:169` hides a copy described by a newer QInk without telling the user.

## Not covered

- `src/core/formats/xopp.*` and `tests/tst_xopp.cpp`: the Xournal++ mapping was not read (areas 01
  and 02 read it). `gzip.*`, `readthreads.*`, `loadprogress.*`, `recoverywriter.*`, `page.cpp`,
  `pagelist.*`, `selection.*`: not read; `pagebackground.cpp` and `recovery.cpp` only in the
  parts listed above. ADRs 0009, 0024, 0028, 0030, 0033, 0035, 0038, 0039, 0040 were searched,
  not read through.
- A QInk built with Qt 6.11 was not run (F-023 rests on Qt's source for what it writes and on a
  run with Qt 6.8.3 for what is read).
- Archives past 4 GiB or 65,535 entries (ZIP64) were not made: from the code, libzip writes them
  and the reader's entry limit refuses the second kind (F-025).
- What `ZIP_CHECKCONS` refuses of archives rewritten by other tools was not tried beyond the
  project's own test of a re-zipped container.
- Windows and macOS (default fonts, the registry and plist forms of the settings) were not run.
- Krita and OpenRaster practice was not looked up; the EBML and PNG statements are from memory.
- The review was cut off once (usage limit) and restarted from nothing; the time went to the
  questions ranked highest, so the settings file's keys across versions got only a glance
  (no version key; `migrateFromMrWriter` copies every old key).
