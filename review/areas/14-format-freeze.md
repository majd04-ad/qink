# Area 14: Saving and loading (the `.qink` format as a design about to be frozen)

Status: VERIFIED
Reviewer: a14
Verifier: v14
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

Verified (v14): a second document written with the reviewed commit (a dash-dot stroke with flat
ends and a fill, a text, a PNG twice and a BMP, ruled paper) and looked at with `zipinfo -v`,
`xxd` and `unzip`: `mimetype` stored at offset 0 with its content at offset 38, no extra field,
general purpose flag 0x0800 (UTF-8 names); `document.xml` deflated "normal"; pictures stored;
the picture used twice is one entry; the BMP was written as a PNG; no directory entries, no
comment; all stamps the moment of saving. `100000.5` was written `100001`, `99999.95` as
`99999.9`, `-0` as `0`. The XML has the shape shown above.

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
  sets anything (read in the first and last patch release of each line: 6.8.3 and 6.8.6, 6.9.0
  and 6.9.3, 6.10.0 and 6.10.3).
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
  `text`; anything else, and any element of a namespace other than the root's (see candidate 12:
the root may get one), is skipped with all it holds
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
- **Why it happens**: the format grew one ADR at a time from MrWriter's, and each ADR records its
  own change; the one file in `docs/` with "file format" in its name was inherited from upstream
  and never replaced.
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
rest are small and cheap now. Each ends with a line "Verified:" by the verifier (v14), who also
added candidate 13, two paragraphs marked "Added by the verifier" in candidates 6 and 10, and
point (f) of candidate 1; those additions have been checked by nobody else.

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
As (F-012). (d) `docversion` is an integer (F-026), and so is `readversion`: one that does not
read as an integer counts as too new. (e) Say whether unknown ZIP entries are kept;
the simple rule is that they are dropped and (c) protects the original. (f) Say what a child
element inside `text` and `stroke` means to a reader that does not know it; today it makes 1.0
refuse the whole file (F-024, added by the verifier).
*Cost*: reader rewrite of about 60 lines, one attribute, the Save path, tests in `tst_fileformat`
and `tst_commands`; a version bump only if (b) is written.
Verified: `document.cpp:534-537`, `:595-598`, `mainwindow.cpp:2313-2319`, `clipboardformat.cpp:88`
and `snippetstore.cpp:136` read; the reviewer's `docversion="8"` probe run again with the same
result (4 strokes shown: the highlighter stroke gone, the hidden layer's and the bin's shown;
`style="plain" config="r1=10"`; saved as `docversion="7"` with entries `mimetype` and
`document.xml` only; no notice when opened again). The two-number scheme is established
practice: Xournal++ reads `current=` and `min=` from `META-INF/version` (`LoadHandler.cpp`,
master, read again), and EBML's header has DocTypeVersion, "The version of DocType interpreter
used to create the EBML Document", and DocTypeReadVersion, "The minimum DocType version an EBML
Reader has to support to read this EBML Document", which must not be above the first (text of
RFC 8794 in its source, github.com/ietf-wg-cellar/ebml-specification, read). It cannot be added
later: a 1.0 without it opens every later file. The proposal is sound.

**2. A text's font is Qt's private string (F-023).** *Today*: written at `text.cpp:68`, read at
`:85`: `font="DejaVu Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"` with Qt 6.8,
`font="DejaVu Sans,12,-1,5,400,0,0,0,0,0,0,0,0,0,0,1,,0,0"` with Qt 6.11, which Qt 6.8 refuses.
*Why now*: every 1.0 file with text would carry it, and every later reader would have to parse
whatever each Qt wrote. *What to change*: own attributes, `docversion` 8, old form read
by QInk's own reader, which must also take the 19 or more fields that builds with Qt 6.11 and
6.12 write today. *Cost*: writer and reader of `Text`, the `.xopp` mapping untouched, a
golden-string test; files up to 7 read as before.
Verified: see F-023 (Qt 6.11.0 run: it writes the second string; Qt 6.8.3 run: it refuses it).
The `.xopp` code builds and reads fonts by family, size, bold and italic of its own
(`xopp.cpp:139-156`, `:224`, `:646-653`) and never touches the string. Attributes of the
format's own for family, size, weight and slant are what SVG, ODF and Xournal++ (`font`,
`size`) do; no format known to the verifier stores a toolkit's serialized font.

**3. No description and no golden files (F-027).** *Today*: old versions are tested by putting
`docversion="0"` to `"8"` on XML made from `tests/data/parts/*.part.moj`
(`tst_fileformat.cpp:454-463`, `:528-531`); the only real files are MrWriter's
(`tests/data/MrWriter.moj`, plain XML, `version="0.1" docversion="1"`, and `pen_button_menu.moj`,
gzipped, `version="0.03" docversion="0"`; `tests/data/parts/*.part.moj` are pieces of the first). There is no
file as QInk 0.1 to 0.4 wrote it (docversion 2 to 5 gzipped, 6 and 7 as ZIP), and no test compares
a whole written `document.xml` with a kept one (only fragments, for example `:1293`). *What to
change*: `docs/file-format.md`; `tests/data/format/` with one file per docversion that was ever
released, and two or three written by the 1.0 release candidate (ink, text, pictures, a PDF, each
paper), read in a test to their `pagesummary.h` text; one test that writes a fixed document and
compares `document.xml` byte for byte. Say in the description when old versions may be dropped
(today: never, CLAUDE.md 6.4), or that they never are. *Cost*: a day of writing, no code.
Verified: `tests/data/` listed and its two `.moj` files opened (the reviewer had their versions
the wrong way round; corrected above); `tst_fileformat.cpp:452-464`, `:526-531` and `:1293`
read: the versions are attributes put on one MrWriter page, and written XML is compared in
fragments only. See F-027.

**4. Which characters a text may hold (F-008).** *Today*: the text goes into the XML as it is
(`text.cpp:69`). Characters XML 1.0 cannot hold make the writer fail and the document unsaveable
(F-008). `\r\n` and `\r` are written raw and come back as `\n` (the parser's line-end rule): not
the same text, harmless. Tab, leading and trailing spaces, U+0085, U+2028, emoji and Hebrew survive
(logical order; a text is always laid out left-aligned from its matrix, `text.cpp:157`, there is
no direction or alignment to store). *What to decide*: the description says a text is XML 1.0
character data with `\n` as its only line break; QInk removes what does not fit where text comes
in. No escape scheme is needed, and none should be invented later.
Verified: the reviewer's probe run again: form feed, vertical tab, U+0001, NUL, U+FFFE, U+FFFF
and a lone surrogate each give no XML and no archive; `a\r\nb\rc` comes back `a\nb\nc`; tab,
leading, trailing and only spaces, an emoji, U+0085 and U+2028 come back the same. `text.cpp:157`
measures with `Qt::AlignLeft` and no wrapping flag, so `\n` is the only line break there is.

**5. The entry limit, and reading every entry (F-025).** Besides the number: the reader unpacks
every entry that is not `document.xml` or `mimetype` into memory before it reads the pages
(`document.cpp:252-257`), known or not, and counts them all against the size question of ADR 0036.
A 1.x file with 2 GB of recordings would be asked about, or refused, by a 1.0 that would not use
them. *What to change now*: unpack only what 1.0 can use, and count only that. ADR 0039 (lines
24-26) chose to copy "the entries it may need (pictures, PDFs)" out of the archive and free it
before the pages are read, so the entries cannot be fetched as pages name them; the change that
keeps that decision is to copy only the entries in the folders 1.0 knows, `images/` and `pdfs/`,
which needs candidate 10's rule that pictures and PDFs lie there (today a picture may be any
entry).
Verified: `document.cpp:252-257` copies every entry but `document.xml` and `mimetype`, which is
more than ADR 0039 says; `container.cpp:153-171` adds every entry's size to what ADR 0036's
question is asked about; in the verifier's probe an entry `extra/unknown.bin` was read and then
dropped by the next save. The reviewer's "unpack an entry when a page names it" is replaced
above, because it contradicts ADR 0039.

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
*Added by the verifier, the separator*: numbers are split at the space character only
(`stroke.cpp:361-366`, `geometry.cpp:135`). A stroke whose points are separated by a line break
or a tab (another writer, or an editor that wraps the long line; points are element content,
where the parser keeps line breaks) makes 1.0 refuse the whole file. In attributes the parser
turns a typed line break or tab into a space, so `pressures` and `matrix` fail this way only
when written with character references (`&#10;`: the stroke's file is refused, the matrix is
read as none). A matrix of six numbers, as SVG has them, is read as no matrix at all (the
element lands at the page's top left) without a word; `1,5` is read as 0. Cheap now: split at
any XML white space, and say in the description what separates numbers.
Verified: ADR 0038 read (it keeps `QString::number(value, 'g', 6)` character for character, as
a rule about speed, not about precision); `numbertext.cpp` and `stroke.cpp:301-357` read; run:
`100000.5` is written `100001`, `99999.95` as `99999.9`, `-0` as `0`, `width="nan"` and a point
`1 inf` are written and read back; a matrix `1 0 0.001 0 1 0.002 5 6 1`, one ending in `2`, and
one of nine zeros are read and written back as they are. That more digits can be written later
without harm holds: every number is read with `toDouble()`.

**7. Line patterns** are area 01's F-013 and FF-2 (four names, anything else written as solid).
Nothing to add, except that the fix should be made with candidate 2 in one version step.
Verified: `stroke.cpp:306-318` writes `solid`, `dash`, `dashdot` or `dot` and `solid` for any
other pattern; `:374-378` reads any other name as solid; F-013, F-028 and FF-2 are in area 01.

**8. Markup that is written and means nothing.** `<title>` holds a fixed sentence with the
project's URL, not the document's title (`document.cpp:722-724`); a later real title cannot use the
name, since 1.0 rewrites it. `<layer>` is written once a page and never read (`:762`): 1.0 merges
several layers. `type="solid"` on `<background>` is never read (`:747`). `tool="pen"` is the only
value; a stroke with another is dropped silently (`:402`). `capStyle` is the one attribute in
camel case (`pdfpage`, `docversion` are not); it is Xournal++'s name. *What to decide*: either drop
`title` and `type` in the version that changes the font, or say in the description that they are
fixed text; say that a page has exactly one layer in this version.
Verified: `document.cpp:722-724`, `:747`, `:762` and `:402` read; nothing in the reader looks at
`title`, `layer`, `type` or the root's `version`. Run: a stroke with `tool="highlighter"` or
without `tool` is left out silently; a page without `<background>` and `<layer>` reads. The
name `capStyle` is Xournal++'s and was taken with it on purpose (ADR 0024). Dropping `title` or
`type` does not harm an older reader, which reads neither.

**9. Colours.** One form everywhere, `#RRGGBBAA` (stroke, text, background), which is good. The
reader gives an invalid colour, drawn black, for anything else that starts with `#`, for example
`#ff0000` (`qinkdoc.cpp:9-23`, `:41-54`; probe: "color #ff0000 read as INVALID"), and takes
Xournal's eleven colour names. The paper's `config` holds colours in Xournal++'s own form inside
a `k=v,k=v` string. *What to decide*: write the form down; accept `#RRGGBB` as opaque, or refuse.
Verified: `qinkdoc.cpp:9-54` read; run: `#ff0000` and a missing `color` give an invalid colour,
`red` and `#FF0000FF` give red; `qinkdoc.h` has eleven names. The paper's `style` and `config`
are Xournal++'s on purpose (ADR 0028: "A format of QInk's own for papers" was set aside, and
keys QInk does not know are kept and written back), so the description has to point to
Xournal++ for them, or list the keys.

**10. Pictures and PDFs.** Stored as they came if PNG or JPEG, otherwise as PNG; named by the
SHA-256 of their bytes with `.png` or `.jpg` (`image.cpp:80-94`); a PDF as it came, password and
all, `pdfs/<SHA-256>.pdf`, the password never stored (ADR 0034). The reader does not ask that a
name is a hash or lies in `images/`, takes any format a Qt plugin decodes (area 02 F-017), and does
not compare content with name; saving names everything anew, so two files claiming one name cannot
survive a save. *What to write down*: PNG and JPEG only; the picture's size is its pixels, its
resolution and EXIF turn are not used (the turn is in the matrix from the moment it is dropped,
`image.cpp:113-139`); names are for the writer's convenience and a reader takes any (or, with
candidate 5, that pictures lie in `images/` and PDFs in `pdfs/`).
*Added by the verifier*: a second place a reader looks. A PDF the archive lacks is taken from
the folder `<file name without .qink>.pdfs/` beside the file, if its SHA-256 is the name asked
for (`document.cpp:79-95`, `:271`; ADR 0034 lines 35-37, made for recovery copies). It holds for
every `.qink` that is opened, so it is part of the format and belongs in its description, with
the sentence that QInk writes such a folder only for recovery copies. And a picture may still
stand inside the XML as base64 (`image.cpp:50-56`, the form of files before 6 and of the
clipboard): say whether a container may hold that form too (today it may).
Verified: `image.cpp:35-139` read; run: a BMP is written as `images/<hash>.png`; a container
whose `<image src>` is `thumb.png` at the top of the archive opens; a BMP stored under a name
ending in `.png` opens and is written as PNG by the next save; `src="document.xml"` and a
percent-encoded name are refused. ADR 0034 line 61: passwords are asked every time.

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
Verified: `clipboardformat.h:29`, `:38`, `clipboardformat.cpp:50-125` (the XML of
`toQInkXml()` without entries, so pictures and PDFs are inside it; no look at
`isFromNewerVersion()`), `snippetstore.cpp:90-91`, `:136-139`, ADR 0030, `recovery.cpp:145-158`,
`:169`, `:184-207` (a copy whose description is not read is not listed) and `:251-268` (it has
its description, so it is no orphan and stays; any other old file is removed),
`appsettings.cpp:14` (INI) read. All as the reviewer says; none of it was run.

**12. Identification** is in good shape: `mimetype` first, stored, no extra field, so
`mimetypeapplication/x-qink` stands at offset 30 as in ODF and EPUB, and the MIME file matches it
there (`artwork/io.github.majd04_ad.QInk.xml`). The root records the writing version
(`version="0.4.0"`, without `-beta.1`). Open points, all small: the root has no XML namespace
(adding `xmlns` now costs today's reader nothing: in the probe a root with a default namespace
reads as before; if it is added, F-024's tree reader must skip elements of *other* namespaces,
not every element that has one); QInk itself tells the three forms apart by their first bytes
(`PK\x03\x04`, gzip's `1f 8b`, otherwise plain XML: `document.cpp:233`, `gzip.cpp:153`, `:172`),
but the MIME file knows the two older forms by extension only and calls `*.moj` a kind of ZIP,
which it is not (its own comment says so); a `.qink` without `mimetype` is accepted, one with
another content refused (`document.cpp:246-249`), also one with a line break after the name, as
`echo` writes it; the reader does not ask that `mimetype` comes first.
Verified: the first 64 bytes of a file written here (`PK\x03\x04 0a00 0008 0000`, then
`mimetype` at offset 30 and its content at 38); `artwork/io.github.majd04_ad.QInk.xml` read;
run: a root with a default namespace reads (one thread; the threaded reader hands the root's
declarations to each piece, `document.cpp:524`, `:467`); the same document zipped again by
Info-ZIP (with and without extra fields) and by Python's `zipfile`, with `mimetype` last, with
a directory entry, with an archive comment: all open; `mimetype` holding
`application/x-qink\n` or ODF's type: refused.

**13. Which ZIP features a `.qink` may use (added by verifier).** *Today*: QInk writes stored and
deflated entries only (`container.cpp:80`), but the reader takes whatever its libzip can
unpack and never looks at an entry's method (`container.cpp`, no `comp_method`). The release
packages and CI build libzip with deflate only (ADR 0031; `.github/scripts/build-libzip.sh:41`);
a QInk built against a distribution's libzip has more. Run here: the document above with
`document.xml` compressed with bzip2 (Python `zipfile.ZIP_BZIP2`) or LZMA is refused by the
build of the reviewed commit ("could not be opened"), and Ubuntu 24.04's own libzip 1.7.3
(`zip_compression_method_supported`: bzip2 yes), opened with the flags QInk uses, reads that
`document.xml`. So, as with the font (F-023), what is a readable `.qink` depends on the build,
here only for files another program wrote. *Why now*: a description has to say it, and the
first tool written against a distribution's QInk will otherwise make files the packages
refuse. *What to change*: the description says entries are stored or deflated, not encrypted,
names in UTF-8, and whether ZIP64 is allowed (libzip writes it when needed; not tried); the
reader refuses any other method in every build (`zip_stat`'s `comp_method`), so that all
builds agree. A few lines and one test. Verified by the verifier only (nobody has checked it):
the two runs above; that a distribution build of QInk opens the bzip2 file is inferred from its
libzip, no such build was run.

### What the format cannot say yet, and whether it can be added later

Under today's reader (before candidate 1):

| Need | What 1.0 does with a later file that has it | Door |
|---|---|---|
| Layers (names, hidden) | merges all layers; hidden ones show; saves one | closed, unless hidden strokes get element names of their own (F-024) |
| Time of a stroke, element identity for syncing | attribute ignored, dropped on save | open, but an id cannot be relied on after a 1.0 edit |
| Document metadata (title, author, dates) | ignored, dropped; `<title>` is taken | open, lossy |
| Links, tags, page labels | ignored, dropped | open, lossy |
| Audio, embedded fonts (new ZIP folders) | unpacked into memory, counted against the size limit, dropped on save | open, lossy and costly (candidate 5) |
| A picture as a page's background | attribute ignored: paper shown, dropped | open, lossy (as PDFs were for 0.3) |
| New kinds of stroke, line end, pattern, paper | stroke not shown, or shown as round, solid, plain; saved so | open, lossy, silent |
| A child element inside `text` or `stroke` (rich text, a time for each point) | refuses the whole file | closed (F-024) |
| Anything that must not be shown or dropped by an old reader | no way to say so | closed |

With candidate 1 every row becomes "skipped, said so, original kept", and the last row has an
answer (`readversion`).

### Practice elsewhere (sources)

- Xournal++ `.xopp` (zipped form): `META-INF/version` holds `current=<n>` and `min=<m>`; a newer
  file asks "The file being loaded has a file format version newer than the one currently
  supported by this version of Xournal++, so it may not load properly. Open anyways?" (read in
  <https://github.com/xournalpp/xournalpp/blob/master/src/core/control/xojfile/LoadHandler.cpp> and
  `src/core/control/Control.cpp`, fetched 2026-12-18; the verifier read `LoadHandler.cpp` again,
  where both numbers are parsed, and did not read `Control.cpp`).
- Matroska/EBML: `DocTypeVersion`, "The version of DocType interpreter used to create the EBML
  Document", and `DocTypeReadVersion`, "The minimum DocType version an EBML Reader has to support
  to read this EBML Document. The value of the DocTypeReadVersion Element MUST be less than or
  equal to the value of the DocTypeVersion Element" (RFC 8794,
  <https://www.rfc-editor.org/rfc/rfc8794.html>; wording read by the verifier in the RFC's source,
  <https://github.com/ietf-wg-cellar/ebml-specification>, `specification.markdown`).
- OpenDocument: `mimetype` first, stored, no extra field; foreign elements, with
  `office:process-content` saying whether a reader looks inside them (ODF 1.0 and 1.1 section
  1.5: the content of a foreign element is processed unless the attribute is `false`; the
  default changed in 1.2 and the attribute was deprecated later; from the issue tracker and
  mailing lists quoting the specification, which neither reviewer nor verifier read itself)
  (<https://issues.oasis-open.org/browse/OFFICE-2050>, <https://issues.oasis-open.org/browse/OFFICE-4034>,
  <https://bz.apache.org/ooo/show_bug.cgi?id=41809>).
- PNG: each chunk says by its name whether a reader may skip it and whether an editor may copy it
  unknown, the same two questions as candidate 1. "Ancillary bit: first byte. 0 (uppercase) =
  critical, 1 (lowercase) = ancillary"; a decoder that meets an unknown critical chunk "shall
  indicate to the user that the image contains information it cannot safely interpret".
  "Safe-to-copy bit: fourth byte. 0 (uppercase) = unsafe to copy, 1 (lowercase) = safe to copy
  ... needed by PNG editors. This bit defines the proper handling of unrecognized chunks in a
  datastream that is being modified" (the W3C's PNG specification, read by the verifier in its
  source, <https://github.com/w3c/png>, `index.html`, the table "Semantics of property bits").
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
- **`application/x-qink`.** The `x-` form is what Krita uses too (`application/x-krita`, from
  memory), and Xournal++ for its file type (`application/x-xopp`, as QInk's own `.desktop` file
  names it; the `mimetype` entry inside a zipped `.xopp` is `application/xournal++`,
  `LoadHandler.cpp`); it is in every file from 1.0 on. If a registered `application/vnd.…+zip` name is ever wanted, now is the last cheap
  moment.
- **ADR 0010's 96/72** assumes the old file was written on Linux or Windows; a MrWriter file from
  macOS (72 DPI) gets its text enlarged by a third. The ADR knows it and says so (lines 34-36:
  "Text in old documents made on macOS grows by a third ... the file does not say where it was
  made"); nothing to change now, but the description should say it.
- **6 significant digits** rather than a fixed number of decimals makes precision depend on
  position. It is enough for any page a person writes on; a fixed 4 decimals would be simpler to
  explain. Can change later without a version step.

## Notes for other areas

- **Area 01**: F-008 confirmed independently, also for U+FFFE, U+FFFF, NUL and a lone surrogate;
  the Qt 6.11 font change (F-023) turns your FF-3 into a present defect.
- **Area 01 and the main session** (verifier): F-012's "Related" calls F-024 "the same finding".
  They are two defects with two fixes (Save over a newer file; the grammar the reader accepts)
  and should stay two entries; FF-1 there and candidate 1 here are one candidate.
- **Area 02** (verifier): what `.qink` a build opens depends on its libzip (candidate 13: bzip2
  and LZMA entries are refused by the packages' deflate-only libzip, read by a distribution's);
  a stroke whose points are separated by a line break is refused whole (candidate 6).
- **Tests** (verifier): the evidence READMEs of F-023 to F-026 named `qink_add_test(<name>)`
  without `QInkCore`; corrected.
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
  The verifier read ADRs 0009, 0024, 0028 and 0038 through, ADR 0030's and 0039's parts about
  files (lines 17-31 and 20-58), and searched 0033, 0035 and 0040 for anything about the format
  (nothing); of `xopp.cpp` only how fonts are read and written (`:139-156`, `:224`, `:646-653`),
  of `gzip.cpp` only how the three forms are told apart (`:153`, `:172`), of `readthreads.cpp`
  and `page.cpp` only that they decide nothing about the format (threads and piece size; a
  page's default size 595 x 842). What changed in the text because of it: F-027 (three items),
  candidates 5 (ADR 0039), 9 (ADR 0028), 3 and 12.
- A QInk built with Qt 6.11 was not run. Since verification, `QFont::toString()` of Qt 6.11.0
  itself was run (F-023), so only the step "QInk passes that string on unchanged" rests on
  reading (`text.cpp:68`).
- The verifier's probes are not evidence of a finding and lie outside the repository
  (`/opt/qink-review/scratch/v14/src/`: `tst_v14_probe.cpp`, `tst_v14_open.cpp`, the reviewer's
  `probe2.cpp`; `rezip/` holds the archives made with Info-ZIP and Python). What they showed is
  written into the candidates' "Verified" lines.
- Archives past 4 GiB or 65,535 entries (ZIP64) were not made: from the code, libzip writes them
  and the reader's entry limit refuses the second kind (F-025).
- What `ZIP_CHECKCONS` refuses of archives rewritten by other tools was not tried beyond the
  project's own test of a re-zipped container.
- Windows and macOS (default fonts, the registry and plist forms of the settings) were not run.
- Krita and OpenRaster practice was not looked up; the EBML and PNG statements are from memory.
- The review was cut off once (usage limit) and restarted from nothing; the time went to the
  questions ranked highest, so the settings file's keys across versions got only a glance
  (no version key; `migrateFromMrWriter` copies every old key).

## Dropped after verification

None. All five findings were kept at the severity the reviewer gave (F-023 high, F-024 high,
F-025 medium, F-026 low, F-027 low), each with corrections; F-022 was never used.
