# Area 02: Untrusted input

- Status: DRAFT (unverified)
- Reviewer: a02 (manual audit and crafted files; the fuzzers are a02fuzz's, in `02-untrusted-input-fuzzing.md`)
- Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

The question of this area: what can a file, a clipboard or a dropped object that somebody else
made do to QInk and to the user's data? Every finding below was reached by reading the code and
then, where it says `proven`, by a test program run against the prebuilt `build` (GCC) or
`build-asan` (Clang, ASan + UBSan) folders on the offscreen platform.

## Files read

Fully: `src/core/formats/` (`container`, `qinkdoc`, `gzip`, `sizelimit`, `loadprogress`,
`xmlpieces`, `readthreads`, `numbertext`, `xopp`, `pdfreader`, `pdfexport`, `pdfexport_p.h`,
`clipboardformat`, `recovery`), `src/core/model/` (`document`, `stroke`, `strokeoutline.cpp`,
`text`, `image`, `page`, `pagebackground`, `pdfsource`, `pagelist`, `element`, `selection.cpp`),
`src/core/geometry`, `src/app/panels/snippetstore`, `src/app/panels/savedlist.cpp`,
`src/app/appsettings.cpp`, `src/app/penpresets.cpp`, `src/main.cpp`,
`src/app/input/tabletapplication.cpp`, `src/app/ui/passwordprompt.cpp`,
`src/app/ui/backgroundopen`, ADRs 0009, 0031, 0034, 0035, 0036, 0039, `CLAUDE.md`.

In part (the places where outside data comes in): `src/app/ui/mainwindow.cpp` (open, import,
insert PDF, export, restore: lines 1040-1682 and 2095-2354), `src/app/canvas/widget.cpp` (copy,
paste, drop: 2100-2585), `src/app/canvas/pagerenderer.cpp` (page buffers: 170-260, 595-705),
`src/core/editing/editor.cpp` (`imageSelection`, `textSelection`), `docs/QInkDoc.md` (the lines
on Xournal++, PDFs and large documents).

## Findings

### F-004 · high · Untrusted input · A crafted .xopp makes QInk read any PDF on the disk and put it into what the user saves and sends back

- **Where**: `src/core/formats/xopp.cpp:447` (`pdfCandidates`), `:466` (`placePdf`); the notice that never mentions it: `src/app/ui/mainwindow.cpp:1553` (`xoppLossMessage`)
- **Status**: proven (test)
- **What is wrong**: the `filename` of a `.xopp`'s `<background type="pdf">` is followed wherever it points: an absolute path, or a relative one with `../`. The PDF found there is read whole and becomes part of the document, with no question and no notice. From then on its bytes are in every `.qink` saved (`pdfs/<sha256>.pdf`) and in the `.bg.pdf` written beside an exported `.xopp` (both tested); by the code, Export PDF also writes the pages of it that the document shows (not tested).
- **How it fails**: an attacker sends `homework.xopp` whose page 1 has `filename="/home/victim/Documents/payroll.pdf"` (or `../Documents/payroll.pdf`) and makes the page easy to miss: a late page of a long document, or a picture laid over it (elements are drawn over the background). The victim imports it, writes the answers, saves as `.qink` (the only format QInk saves) and sends the file back. The attacker unzips `pdfs/*.pdf` and has the victim's PDF, all of its pages. The victim saw nothing: the import reports zero losses when the PDF is found. Only PDFs are taken (anything poppler opens), and the attacker must know or guess the path.
- **Evidence**: `review/evidence/F-004/` (`tst_f004_xopp_reads_local_pdf.cpp`, both rows fail: "Documents/payroll.pdf is inside the saved .qink, byte for byte, and the user was told nothing"). **Reasoned only, never run (it needs Windows; nothing in this review ran there):** on Windows `filename="\\host\share\x.pdf"` (or `//host/share/x.pdf`) is an absolute UNC path, so `pdfCandidates` passes it on as it is and `QFileInfo(candidate).isFile()` at `xopp.cpp:480` asks the system for the file's attributes, which makes Windows open an SMB connection to `host` and offer the user's NTLM credentials. If that holds, importing the file is enough: no save, no sending back. Somebody with a Windows machine should confirm it before it is relied on or dismissed.
- **Why it happens**: `candidates.append(QFileInfo(named).isRelative() ? folder + '/' + named : named);` then `opened = Pdf::openFile(candidate, prompt, progress);` and `setPdf(opened.source, pdfPage)`. ADR 0034 decided that the PDF is looked for "where the .xopp names it or beside it", as Xournal++ does. But Xournal++ only *shows* such a PDF and writes its path back; QInk *copies* it into the document (ADR 0034: PDFs are kept inside the `.qink`). The two decisions together turn a display path into a file-copy primitive, and neither ADR weighs that. `tst_xopp` (`importFindsThePdfWhereNamed`) tests the absolute path as wanted behaviour.
- **Suggested fix**: decide by where the PDF lies. Beside the `.xopp` or below its folder (and `domain="attach"`): take it as now. Anywhere else (absolute path outside that folder, any path with `..`, and on Windows any UNC path, which must not even be probed): ask on the main thread before reading it, naming the full path and saying that the PDF will be copied into the document ("This Xournal++ document is drawn on /home/…/payroll.pdf. Use it? It becomes part of the document."), the way the password prompt is already passed down (ADR 0035). Declined: the pages come in blank, as when the PDF is missing. Other option, weaker: keep following the path but always say after the import which PDF was copied in.
- **Test to add**: the evidence test, in `tst_xopp`: a PDF outside the `.xopp`'s folder, named absolutely and by `../`, is not in the imported document unless the prompt said yes; plus a row that a PDF below the folder still comes in without a question.
- **Related**: ADR 0034, ADR 0009, F-007, manual line 153 ("opens with its PDF if the PDF is where the document says" does not say the PDF is copied in).
- **Format impact**: no.
- **Verification**: holds, severity kept. Read `xopp.cpp:447-497` and the import path (`mainwindow.cpp:1259-1279`: no question, no notice when the PDF is found); rebuilt and re-ran the evidence test: both rows fail as described (the PDF's bytes are in `pdfs/<sha256>.pdf` of the saved `.qink` and in `<name>.xopp.bg.pdf` of the export, zero notices). ADR 0034 line 67 and the manual do choose "where the `.xopp` names it", so following the path is decided behaviour; what no ADR weighs is that QInk then copies the whole PDF into the document. Compared with Xournal++'s source (xournalpp master `3d18ea0`, `LoadHandler::getAbsoluteFilepath` and `SaveHandler.cpp:313-352`): it resolves absolute and relative names exactly as QInk does, but on saving writes the path back and copies the PDF only for `domain="attach"`; so honest files name PDFs anywhere on the disk as a matter of course, and the question in the suggested fix will be an ordinary step of many imports, not a rare warning: word it so. High is kept because a crafted file that takes a private document out of the machine is no milder than the crafted-file crash the scale puts at high, but it needs a known path, a PDF without a password, a page the victim overlooks and a file sent back: the main session may reasonably settle on medium. The Windows UNC variant is reasoning only (see Evidence); Export PDF was not tested either.

### F-005 · high · Untrusted input · An imported .xoj can be saved as a .qink that QInk then refuses to open

- **Where**: `src/core/model/document.cpp:176-190` (`loadXOJ` builds the stroke), `:405` (the reader refuses it); `src/core/model/stroke.cpp:369` (`fromXml`) and `toXml` write and read both lists as they are
- **Status**: proven (test)
- **What is wrong**: the `.xoj` importer accepts strokes whose number of widths differs from the number of points (it only pads when there are too few) and strokes with no points at all. Saving writes them as they are. The `.qink` reader refuses a whole file as soon as one stroke has `pressures.size() != points.size()`.
- **How it fails**: the user imports a `.xoj` with one such stroke (`width="1.41 1.00 2.00"` with two points is enough; an empty `<stroke>` too), works on it, saves: saving succeeds. The next time, "Couldn't open file". Every recovery copy of that work is read by the same reader, so they do not open either. The notes are in the file but QInk cannot get at them; the user would have to repair the XML by hand. Xournal itself writes one width per point, so its own files are safe; the risk is files from other programs that write `.xoj`, damaged files, and files made on purpose.
- **Evidence**: `review/evidence/F-005/` (`tst_f005_xoj_unopenable.cpp`, both rows fail: "QInk refuses to open the .qink file it has just saved").
- **Why it happens**: `loadXOJ` appends one pressure per entry of the `width` list, then `while (newStroke.points.size() > newStroke.pressures.size()) pressures.append(1.0);`: nothing cuts a list that is too long, and nothing drops a stroke without points. `readPagePart` then has `if (newStroke.pressures.size() != newStroke.points.size()) { return false; }`. There is no rule that what `saveQInk` writes, `loadQInk` reads. (A `<stroke>` without `width` gives `penWidth` 0 and a first pressure of `0/0 = NaN`, which is saved and read back as `nan`.)
- **Suggested fix**: three places, all small. (1) The importer normalises: cut or pad the pressures to the points, drop strokes with no points, a width that is not a positive finite number falls back to a default. (2) The `.qink` reader repairs instead of refusing: a stroke with a wrong pressure count is read with its pressures cut or padded (or dropped), and the user is told once that the file was repaired, as for `.xopp` losses. One bad stroke should never cost the whole notebook. (3) `Stroke::toXml` or `Page::appendElement` asserts the invariant, so that a stroke of this kind made anywhere in the program is caught where it is made.
- **Test to add**: the evidence test in `tst_fileformat`; and a general one there: for every importer (`.xoj`, `.xopp`, PDF, clipboard), what is imported, saved and opened again is equal to what was imported.
- **Related**: F-016 and F-025 (the same pattern: saving writes what opening refuses), F-006, CLAUDE.md section 6 rule 4 (file format stability).
- **Format impact**: no (the format already says one pressure per point; the readers and writers must hold to it).
- **Verification**: holds, severity kept. Read `document.cpp:167-190` and `:402-407`: the importer only pads, nothing between import and save repairs the stroke, and the reader refuses the file at line 405; File > Import reaches it directly (`mainwindow.cpp:1270`). Rebuilt and re-ran the evidence test: both rows fail as described. Honest files are safe by the arithmetic (a nominal width plus one width for each further point gives exactly one pressure a point), but Xournal++'s own reader carries code for "wrong count of points/pressures", so such files do exist; with one of them the user's work after the import is in a file QInk will not open, which is data loss in an unusual but realistic situation.

### F-006 · high · Untrusted input · A file of 200 bytes can ask for a page of any size: gigabytes of memory, or the program ends

- **Where**: `src/core/model/page.cpp:103-126` (`pixelWidth`, `pixelHeight`, `setWidth`, `setHeight`), `src/core/model/document.cpp:71` (`.qink`, `.xoj`, clipboard), `src/core/formats/xopp.cpp:296` (`.xopp`), `src/core/formats/pdfreader.cpp:64` and `src/app/ui/mainwindow.cpp:1298` (PDF page sizes), `src/core/model/pagebackground.cpp:59` (`indexBounds`) and its dotted paper, `src/app/canvas/pagerenderer.cpp:179` and `:645` (whole-page buffers)
- **Status**: proven (test); the undefined behaviour proven (ASan build, UBSan report)
- **What is wrong**: a page's width and height are taken from the file with one check, `> 0`. So `300000`, `1e300` and `inf` are all page sizes (QInk's number reader accepts "inf" and "nan"). Everything after that trusts the size: the canvas draws each visible page whole into buffers of page size x zoom, the patterned papers loop over or list every line and dot of the page, and `pixelWidth()` converts the product to `int` without a range check.
- **How it fails**: (a) a 188-byte `.qink` or a 677-byte PDF with one page of 595 x 60000 points: the window takes 1.1 GB (measured); with 300000 points, 5.4 GB and 3 s of frozen window (measured). (b) a 200-byte `.qink` with a page of 60000 x 60000 points of dotted paper, spacing 1 point: the paper code lists 3.6e9 dots before drawing, and the program ends with `std::bad_alloc` (SIGABRT, measured under a 5 GB cap) or is killed by the system, taking every open QInk window's unsaved work with it. (c) `width="inf"` or `1e300`: `static_cast<int>(std::ceil(inf))`, undefined behaviour (UBSan: `page.cpp:105:29: runtime error: inf is outside the range of representable values of type 'int'`); on x86-64 the result is INT_MIN, the canvas gets size 0 x 0 and the document shows nothing. The same page arrives through `.xoj`, `.xopp` (finite values only), a PDF's MediaBox, the clipboard formats and the Saved tab's files.
- **Evidence**: `review/evidence/F-006/` (`tst_f006_page_size_core.cpp`: 10 rows fail; `tst_f006_page_size_app.cpp`: 2 rows fail, a third row ends the program and runs only on request under `ulimit -v`).
- **Why it happens**: `void Page::setWidth(qreal width) { if (width > 0) { m_width = width; …` and `return static_cast<int>(std::ceil(m_width * zoom * devicePixelRatio));`. In `pagerenderer.cpp`, `QPixmap pixmap(page.pixelWidth(…), page.pixelHeight(…))` and `QImage image(size, …)` are the whole page; the 256 MB budget only covers pages kept beyond the visible ones. ADR 0036's estimate counts bytes of XML and attachments, so a page size never enters it. In `xopp.cpp:298`, `if (!(page.width() > 0 && page.height() > 0)) return false;` can never be true, because `setWidth` has already ignored the bad value and kept A4: the comment above it ("false if it has no usable size") describes a check that does not exist.
- **Suggested fix**: one bound, in one place. `Page::setWidth/setHeight` (or a `Page::validSize()` the readers call) accept only finite sizes between a minimum (say 1 point) and a maximum, and every reader refuses or clamps outside it. 14400 points (200 inches) is the PDF specification's own limit for a page without `UserUnit` and far above any paper; if long "scroll" pages are wanted, the bound can be higher only once the canvas stops drawing whole pages (tiles, or buffers clipped to the viewport). Independently: `pixelWidth/pixelHeight` clamp before the cast; `PageBackground` clips its lists to the painter's clip rectangle and refuses a spacing that would give more than some thousands of lines a page; the page-settings dialog gets the same bound.
- **Test to add**: the two evidence tests (core half in `tst_fileformat`, window half in `tst_commands`), plus rows for the clipboard formats in `tst_fileformat` and for a PDF with a 300000-point MediaBox in `tst_pdf`.
- **Related**: ADR 0036 (the estimate does not see page sizes), ADR 0031, F-005; Canvas area (whole-page buffers: an ordinary A4 page at zoom 10 on a 2x display is already about 800 MB a buffer).
- **Format impact**: yes, small: the format notes should state the allowed range of `width` and `height` (and that numbers are finite decimals) before 1.0 freezes them. See FZ-1 below.

### F-016 · medium · Untrusted input · A picture of more than 64 megapixels is saved into a .qink that cannot be opened again

- **Where**: `src/core/model/image.cpp:63-80` (`fileData`: PNG of whatever the picture is), `:96-111` (`loadFromData`: `QImageReader` with its default limit), `src/core/model/document.cpp:429` (one picture that cannot be decoded refuses the file); the ways in without the reader: `src/core/editing/editor.cpp:137` (`imageSelection`), `src/app/canvas/widget.cpp:2540` (dropped image data)
- **Status**: proven (test) for "the document holds such a picture, saving succeeds, the saved file does not open"; how such a picture gets in on each platform is reasoned, not tested (below)
- **What is wrong**: `QImageReader` refuses any picture whose pixels need more than 256 MB (64 megapixels at 4 bytes; an A3 sheet scanned at 600 dpi is 69.6). QInk never sets or checks this limit. A picture that is already a `QImage` (pasted or dropped as image data) enters the document without passing the reader, saving writes it as PNG without complaint, and opening then fails on that PNG, and with it on the whole file.
- **How it fails**: the document holds one 8200 x 8200 picture. Save: a 217 KB `.qink`, no warning. Open: Qt logs "Rejecting image as it exceeds the current allocation limit of 256 megabytes", `loadQInk` returns false, the window says "Couldn't open file". Everything else in the notebook is locked in with it; recovery copies are read the same way. Ways in: (1) image data from the clipboard or a drag, where the platform hands Qt a ready image; on X11, Wayland and Windows Qt itself decodes clipboard pictures with the same reader, so the limit probably stops them there, on macOS probably not (not tested on any real platform; offscreen passes the `QImage` through). (2) A `.moj` or `.qink` written where the limit was different: Qt 5 had none, and `QT_IMAGEIO_MAXALLOC` changes it, so an old MrWriter notebook with a large scan, or a file from a machine with the variable set, is refused. CLAUDE.md promises to keep opening `.moj`.
- **Evidence**: `review/evidence/F-016/` (`tst_f016_big_picture.cpp`: "QInk refuses to open the .qink file it has just saved").
- **Why it happens**: `QImageReader reader(&buffer); … const QImage image = reader.read(); if (image.isNull()) return false;` and in `readPagePart`, `if (!data || !newImage.loadFromData(*data)) { … return false; }`. Nothing on the way in (`element.m_image = image;`) or on the way out (`m_image.save(&buffer, "PNG")`) knows about the limit.
- **Suggested fix**: make the limit QInk's own and the same in both directions. Choose the largest picture QInk supports, set it on every reader (`QImageReader::setAllocationLimit`, a process-wide setting, once at start) and check it where a picture enters (paste, drop, import): a larger one is scaled down or refused with a message. Independently, a picture that cannot be decoded should cost that picture, not the file: open the document with a placeholder and say so (see Design notes).
- **Test to add**: the evidence test in `tst_fileformat`; in `tst_commands`, pasting an image past the limit either scales it or tells the user, and what is saved opens.
- **Related**: F-005, F-025 (saving writes what opening refuses), F-020, F-021, ADR 0031.
- **Format impact**: yes, small: the format notes should say how large a picture may be.

### F-017 · medium · Untrusted input · Pictures in a file are decoded by every image plugin Qt has, not only PNG and JPEG

- **Where**: `src/core/model/image.cpp:96-111` (`Image::loadFromData`), reached from `.qink` entries and inline pictures (`document.cpp:414-440`), `.xopp` pictures (`xopp.cpp`, `readImage`), the clipboard formats and the Saved tab's files
- **Status**: proven (test)
- **What is wrong**: QInk writes PNG and JPEG only, and the entry is always named `.png` or `.jpg`. But it reads a picture by giving the bytes to `QImageReader` with no format, so Qt picks any decoder it has by the bytes' own signature. In the review environment that is bmp, cur, gif, icns, ico, pbm, pgm, ppm, svg, svgz, tga, tiff, wbmp, webp, xbm, xpm; on a KDE desktop the kimageformats plugins add about twenty more (PSD, XCF, EXR, RAW, AVIF, HEIF, JXL, …).
- **How it fails**: two ways. (1) Attack surface: a `.qink`, `.xopp` or clipboard from somebody else reaches every one of those decoders, and the whole SVG renderer, through an entry called `images/x.png`. A memory-safety bug in any plugin on the user's system becomes reachable by opening a notes file; QInk needs none of them. (2) Portability, which the format freeze makes permanent: a file with a WebP or TIFF picture opens on a machine that has the plugin and is "Couldn't open file" on one that does not (which plugins a release package carries depends on how it was packaged; I did not check the three packages). After 1.0 such files must keep opening wherever they opened before.
- **Evidence**: `review/evidence/F-017/` (`tst_f017_picture_formats.cpp`: BMP, PPM, XPM and SVG data in `images/a.png` are decoded and the file opens; the test wants PNG and JPEG only). What the SVG renderer does with an SVG that refers to other files was not tested.
- **Why it happens**: `QImageReader reader(&buffer); const QByteArray format = reader.format(); const QImage image = reader.read();`. The comment two lines below ("Other formats may need a plugin that another computer lacks") shows the problem was seen, but only the writing side was restricted.
- **Suggested fix**: look at the first bytes; if they are the PNG signature read with `QImageReader(&buffer, "png")`, if JPEG with `"jpeg"`, anything else is not a picture QInk reads from a document. Dropping a picture file by hand (`loadDropped`) may stay open to more formats, since the user chose that file and the result is saved as PNG.
- **Test to add**: the evidence test in `tst_fileformat`, and the same rows for `.xopp` pictures in `tst_xopp`.
- **Related**: ADR 0031, F-021; `docs/` has no statement of the picture formats (see F-027).
- **Format impact**: yes: the format must say "PNG or JPEG" before 1.0, or every format any Qt can decode is part of `.qink` for good.

### F-021 · medium · Untrusted input · A .qink of a few KB opens into gigabytes of pixels, and no limit counts them

- **Where**: `src/core/model/document.cpp:414-440` (each named picture decoded once), `src/core/formats/container.cpp:149` (10,000 entries), `src/core/formats/sizelimit.h` (`Size` counts bytes of XML and of entries); ADR 0031 ("Not limited yet: the pixels of many different pictures")
- **Status**: proven (test)
- **What is wrong**: the limits of ADR 0031 and 0036 count bytes: the XML times 7 and the entries as they are. A picture's cost in memory is its pixels, which have nothing to do with its bytes: a one-colour PNG of 7900 x 7900 is about 200 KB and, deflated again in the ZIP, about 2 KB, and takes 238 MiB decoded. The reader's own limit only stops a single picture past 256 MB.
- **How it fails**: a file of 8,925 bytes with four such pictures opens, without a question, into 952 MiB of pixels (measured). Each further picture costs the file 2 KB and the machine 238 MiB; an archive may hold 10,000. Fifty are enough to exhaust a 16 GB laptop: the system swaps, then kills QInk or something else, and every QInk window's unsaved work goes with it. The read threads of ADR 0039 decode several at a time. The same applies to `.xopp` and the older `.qink` with pictures as base64, where the XML is larger but compresses as well.
- **Evidence**: `review/evidence/F-021/` (`tst_f021_pixel_bomb.cpp`: "file: 8925 bytes; pixels held after opening: 952 MiB").
- **Why it happens**: the ADR names it as open. The estimate is made before the pages are read, from sizes the archive lists; pixel sizes are only known from each picture's header.
- **Suggested fix**: count pixels as the pictures are met. `QImageReader::size()` reads the header without decoding: add `width x height x 4` for each distinct picture to a running sum in `PageReading` (it has the lock already) and give the sum to the same `SizeLimit::Gate`: ask past 1 GiB, stop past half the memory. This fits ADR 0036's "counted while unpacking". Cheaper still: also refuse a single picture above a size no note needs.
- **Test to add**: the evidence test in `tst_fileformat` (with the limit lowered through `setAskAboveForTests`, it needs no large pictures at all).
- **Related**: ADR 0031, ADR 0036, ADR 0039, F-006, F-016.
- **Format impact**: no.

### F-028 · medium · Untrusted input · A custom dash pattern imported from Xournal++ becomes a solid line when the document is saved

- **Where**: `src/core/model/stroke.cpp:306-318` (`toXml`), `:374-377` (`fromXml`); the importer that makes such strokes: `src/core/formats/xopp.cpp:126`
- **Status**: proven (test)
- **What is wrong**: the `.xopp` importer reads `style="cust: …"` into a stroke's dash pattern (and `tst_xopp` tests that), the canvas draws it, the `.xopp` and PDF exports write it. The `.qink` writer knows four names (`solid`, `dash`, `dashdot`, `dot`) and writes `solid` for every other pattern. The format has no way to say anything else.
- **How it fails**: import a Xournal++ document with a custom dash, save as `.qink`, open it: the line is solid. Nothing is reported, at import (it looked right) or at save. Xournal++'s own menus offer only its named styles, so such files are rare, which is why the severity is not higher; but it is silent loss in QInk's own format of something QInk shows on screen.
- **Evidence**: `review/evidence/F-028/` (`tst_f028_custom_dash_lost.cpp`: imported `QList(2, 1.5, 0.25, 1)`, after save and open `QList(1, 0)`).
- **Why it happens**: `} else { patternString = "solid"; }` at the end of the chain of names.
- **Suggested fix**: decide before the freeze. Either the format gets a way to write a pattern (for example `style="custom"` plus `dashes="2 1.5 0.25 1"`, read by 1.0 and ignored by nothing older, with the docversion raised), or the importer maps custom styles to the nearest named one and reports it as a loss, like the other `XoppLoss` kinds. The first keeps what the user sees.
- **Test to add**: the evidence test in `tst_xopp` (import, save, open, compare), and a `tst_fileformat` test that every pattern a stroke can hold survives `toXml`/`fromXml`.
- **Related**: ADR 0009, F-005 (the importer and the saver disagree about what a stroke may be), CLAUDE.md section 7 (a schema change needs confirmation).
- **Format impact**: yes.

### F-018 · low · Untrusted input · Numbers in a file are not checked: "nan", "inf" and 1e308 become widths, pressures and coordinates

- **Where**: `src/core/model/stroke.cpp:369-410` (`fromXml`), the matrices of text and pictures (`readPlacement`), `src/core/model/document.cpp:176-181` (`.xoj`), `src/core/model/strokeoutline.cpp:57`; for comparison `src/core/formats/xopp.cpp:52-56` (`number()` drops values that are not finite)
- **Status**: proven (ASan build, UBSan report) and proven (test)
- **What is wrong**: `toDouble()` accepts "nan", "inf" and "-inf", and the `.qink` and `.xoj` readers use every result as it is. The `.xopp` reader filters values that are not finite but accepts any magnitude and sign.
- **How it fails**: no crash or hang was found (Qt's raster engine and the PDF export survive all of the cases tried, including dash lengths that are negative, zero or infinite). What happens: the element's bounding rectangle is `nan` or infinite (tested), and the values stay in the file through a save (a `nan` pressure was written and read back as `nan`); what such bounds do to selecting and erasing was not tried case by case; drawing code converts such values to `int`, which is undefined behaviour (UBSan: `strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'`, and signed overflows inside `qrect.h`; exporting a picture with a matrix of no area to `.xopp` reports the same in `qmath.h:39`). Undefined behaviour that happens to be harmless with today's compilers on x86-64 is not a promise.
- **Evidence**: `review/evidence/F-018/` (`tst_f018_numbers.cpp`: five rows, each with bounds that are not numbers).
- **Why it happens**: no reader has a "usable number" helper; each attribute is `value(...).toDouble()`.
- **Suggested fix**: one helper in `core/formats/numbertext` (finite, and within a range given by the caller) used by all three readers; an element whose numbers fail is left out and counted, so that the user can be told. `addArc` and the other float-to-int casts clamp first.
- **Test to add**: the evidence test in `tst_fileformat`; the same values through `.xoj` and the clipboard.
- **Related**: F-006 (page sizes are the same problem with worse effects), F-005, FZ-1.
- **Format impact**: yes, small (FZ-1).

### F-007 · low · Untrusted input · A .xopp can keep its PDF out of the size check that ADR 0036 promises

- **Where**: `src/core/formats/xopp.cpp:766-807` (`pdfBackgroundSize`), used at `:820`; `src/core/formats/pdfreader.cpp` `openFile` (reads the file whole, no check of its own)
- **Status**: proven (test)
- **What is wrong**: before reading a `.xopp`'s pages, QInk adds the size of its PDF to the one estimate that decides "open, ask, or refuse". It finds the PDF by searching the raw bytes for `<background` up to the next `>` and matching `type="pdf"` with a regular expression. The XML reader that later places the PDF understands more spellings than that search, so a file can name a PDF that the estimate never sees.
- **How it fails**: `<background type="&#112;df" …>` or `<background name="a>b" type="pdf" …>`: the estimate counts no PDF, and `placePdf` then reads the whole file with `QFile::readAll()`. With F-004 the file can be any large file whose path the attacker knows: it is read into memory whole before poppler says it is not a PDF. A file larger than the free memory ends QInk (`std::bad_alloc` is not caught on this path) instead of the "needs more memory than this computer has" message.
- **Evidence**: `review/evidence/F-007/` (`tst_f007_xopp_pdf_escapes_estimate.cpp`: the honest spelling is refused at a lowered limit, the two others are opened with the PDF in memory).
- **Why it happens**: two parsers for one question. `const qsizetype end = xml.indexOf('>', start);` and `\stype\s*=\s*["']pdf["']` against bytes, versus `QXmlStreamReader` attributes in `readPage`.
- **Suggested fix**: let `placePdf` do the counting where the PDF is really opened: give `Pdf::openFile` the `SizeLimit::Gate` (it has the progress already) and check the file's size against it before `readAll()`. `pdfBackgroundSize` can stay as the early estimate for honest files.
- **Test to add**: the evidence test, in `tst_xopp`.
- **Related**: ADR 0036, F-004.
- **Format impact**: no.
- **Verification**: holds, severity kept (low). Read `xopp.cpp:766-806` and `:811-822`, and `pdfreader.cpp:113-120` (`readAll()` with no check of its own); rebuilt and re-ran the evidence test: the honest spelling is refused at the lowered limit, the two other spellings open with the PDF in memory, as described. What the bypass costs is only the question and the refusal of ADR 0036 for a PDF (or, with F-004, any regular file) that is already on the victim's disk and whose path the sender knows, so it stays low; the `std::bad_alloc` for a file larger than memory is by reading (`QFile::readAll()` on the open thread, nothing catches it), not run.

### F-019 · low · Untrusted input · The clipboard has no size limit, though ADR 0036 says it stays within 1 GiB

- **Where**: `src/core/formats/clipboardformat.cpp` (`Clipboard::elements`, `Clipboard::page`), `src/core/model/document.cpp:565` (`fromQInkXml`: no `SizeLimit::Gate`), called from `src/app/canvas/widget.cpp` (`paste`, `pastePage`) on the window's thread
- **Status**: proven (test)
- **What is wrong**: ADR 0036: "the side panel's saved drawings and the clipboard have no one to ask, so they stay within 1 GiB." The saved drawings do, because `loadQInk` without a `LoadProgress` refuses past the limit. The clipboard path never meets a gate.
- **How it fails**: whatever another program (or another QInk with a huge page and its PDFs as base64) puts on the clipboard as `application/x-qink-page` or `application/x-qink-elements` is parsed whole, on the GUI thread, with no progress and no way to cancel. With the limit lowered to 1 KiB in the test, 12 KiB of clipboard XML are read all the same.
- **Evidence**: `review/evidence/F-019/` (`tst_f019_clipboard_limit.cpp`).
- **Why it happens**: the gate lives in the file loaders (`document.cpp:56`, `:221`), not in `fromQInkXml`, which the clipboard calls directly.
- **Suggested fix**: check `xml.size()` (times `XmlFactor`) against `SizeLimit::askAbove()` at the top of `Clipboard::elements` and `Clipboard::page` and refuse past it; or correct the ADR.
- **Test to add**: the evidence test in `tst_fileformat`.
- **Related**: ADR 0036, F-021 (pictures on the clipboard are pixels too), F-006 (a pasted page has a size).
- **Format impact**: no.

### F-020 · low · Untrusted input · Dropping a file that cannot be read as a picture adds an empty picture and an undo step, and says nothing

- **Where**: `src/app/canvas/widget.cpp:2540-2577` (`dropEvent`)
- **Status**: proven (test)
- **What is wrong**: the result of `image.loadDropped(...)` is ignored. Whatever the file was, a picture element is made, selected and pushed on the undo stack.
- **How it fails**: drop a damaged picture, a file that only has a picture's suffix, or a photo past the image reader's limit (a 108-megapixel phone photo: F-016). An empty selection box of 10 x 10 points appears, the undo list gets "Drop image", the document counts as changed, and the user is not told that the file could not be read. (A picture without pixels is left out on saving, so nothing wrong reaches the file.) The dropped file is also read whole with `readAll()` on the window's thread, whatever its size.
- **Evidence**: `review/evidence/F-020/` (`tst_f020_drop_undecodable.cpp`: "undo steps: 1 "Drop image"", "selection holds 1 element(s)").
- **Why it happens**: `if (file.open(QIODevice::ReadOnly)) { image.loadDropped(file.readAll()); }` and then the paste, unconditionally.
- **Suggested fix**: if neither the image data nor the file gave a picture, do nothing and show a message ("… could not be read as a picture"); refuse files past a size before reading them.
- **Test to add**: the evidence test in `tst_commands`, beside `droppedPhotoLiesUpright`.
- **Related**: F-016, F-017.
- **Format impact**: no.

## Format freeze candidates

Things the `.qink` reader accepts or the writer cannot express today, which 1.0 would make permanent.
Each belongs to a finding above; the IDs here are only names for this list.

- **FZ-1 (F-006, F-018)**: the range of a page's `width` and `height`, and the rule that every number in `document.xml` is a finite decimal within a stated range. Today `inf`, `nan` and `1e300` are valid file content.
- **FZ-2 (F-017)**: the picture formats. Say "PNG or JPEG, told by their signature" and read nothing else; today the format is "whatever the reader's Qt can decode".
- **FZ-3 (F-016, F-021)**: the largest picture, in pixels, and what a reader does with a picture it cannot decode (leave it out and say so, rather than refuse the file).
- **FZ-4 (F-005)**: the stroke rule: at least one point, exactly one pressure a point; and what a reader does with a stroke that breaks it (repair, not refuse). The writer must never write what the reader refuses: a test should hold the two together.
- **FZ-5 (F-028)**: how a dash pattern outside the four names is written. This needs a new attribute or value, so it is far cheaper before 1.0.
- **FZ-6 (by reading, not tested)**: the single-thread reader does not require the root element to be `QInk` or `MrWriter` (`document.cpp`, `fromQInkXml`): any XML with `<page>` elements is a `.qink`. Harmless today, but it means 1.0 cannot later give meaning to another root. Worth one check and one test before the freeze.

## Design notes

- **ADR 0034 and `.xopp` paths**: following a path written in somebody else's file was copied from Xournal++, where it only shows a PDF. Combined with "the PDF is kept inside the document" it copies files (F-004). The ADR should record the rule that replaces it.
- **Refusing a whole file for one bad element** (`document.cpp:405` for a stroke, `:429` for a picture): for a notes program the safer default is to open what can be opened and say what was left out, as the `.xopp` importer already does with its list of losses. Refusal protects the model's invariants at the price of the user's access to everything else in the file. F-005 and F-016 are both cases where QInk itself wrote the file it then refuses; a01's F-025 is a third.
- **ADR 0036 measures bytes, the costs are elsewhere**: the estimate (7 x XML + attachments) is a good model for honest documents and no model for hostile ones: page sizes (F-006) and pixels (F-021) cost memory without costing bytes. A second, cheap line of defence would be hard caps on the few quantities that turn into allocations: page size, pixels a picture, pixels a document.
- **`std::bad_alloc` ends the program**: only PDF export catches it (`pdfexport.cpp`, inside its `try`). Everywhere else an allocation that fails (F-006's dotted page, a huge local file under F-007) is `std::terminate`, in a program whose other windows may hold unsaved work. Opening a file runs on its own thread (ADR 0035): catching `std::bad_alloc` at the top of that thread's work and reporting "not enough memory to open this file" would turn several of these into a message.
- **Two parsers for one question** (`pdfBackgroundSize`, F-007; and the byte-level cutting of ADR 0039's `XmlPieces`): wherever raw bytes are searched to predict what the XML reader will see, a crafted file can make the two disagree. The `XmlPieces` cut falls back to the single-thread reader in the cases I tried by reading (`<pdf`, non-UTF-8, content in the head), and a02fuzz compares the two readers by fuzzing; I found no disagreement there, but the pattern deserves a comment in the ADR.

## Notes for other areas

- **Saving and loading / recovery (a01)**: `Recovery::Copy` names its files `<time> <document name> <random>`; a document whose base name is longer than about 220 bytes cannot get a recovery copy (NAME_MAX), and by the code the write fails without a word. Not tested.
- **Saving and loading (a01)**: `.xoj` import reads pen strokes only; highlighter strokes, text and pictures of a Xournal file are left out with no notice (`document.cpp:168`, `tool == u"pen"`). Read, not tested. The manual should say so or the import should report it as the `.xopp` import does.
- **Saving and loading (a01)**: F-005, F-016 and a01's F-025 are the same shape (save writes what open refuses). One test would catch the whole class: after every save in the test suites, open the result.
- **Canvas**: page buffers are whole pages at zoom x display scale (`pagerenderer.cpp:179`, `:645`); an ordinary A4 page at zoom 10 on a 2x display is about 800 MB a buffer by arithmetic (not measured). F-006 is the hostile form of the same design.
- **UI**: "Couldn't open file" does not say why. With F-005, F-016 and F-017 the user cannot tell a damaged disk from one stroke or picture QInk dislikes; the reason is known at the point of refusal (it goes to `qCDebug`).
- **Tests**: `xopp.cpp:298` is a check that can never be true (see F-006); `tst_xopp` has no test for a `.xopp` page with a size of zero, which would have shown it.

## Not covered

- **Fuzzing**: none here by design; see `02-untrusted-input-fuzzing.md` (a02fuzz).
- **ZIP edge cases, by reading only**: encrypted entries, entries with bzip2/zstd/other methods, duplicate entry names, a wrong or missing `mimetype`, sizes that lie in either direction, more than 10,000 entries. By the code (`container.cpp`: `ZIP_RDONLY|ZIP_CHECKCONS`, sizes held to while unpacking, entry names never used as paths, nothing unpacked to disk) these end in "not opened" and the promises of ADR 0031 hold. I did not build crafted archives for them.
- **poppler against qpdf**: a PDF that poppler opens and qpdf refuses, or in which the two count pages differently. By the code, Export PDF then fails with "The PDF could not be made: …" and nothing is lost (`pdfexport.cpp`, `try`/`catch` around `processMemoryFile` and `pages.at`). Not proven: it needs a crafted PDF.
- **PDF content**: hostile PDFs inside poppler and qpdf themselves (their CVEs, JavaScript, embedded files, huge page counts) were not examined beyond page size (F-006) and the password prompt (the loop is the user's own: each wrong password asks again until Cancel).
- **SVG**: that the SVG renderer is reachable is shown (F-017). What it does with an SVG that refers to other files or is deeply nested was not tested.
- **Windows and macOS**: nothing here ran on them. The UNC path in F-004 and the clipboard routes in F-016 are reasoning from Qt's sources as I remember them, and are marked so.
- **Settings and recovery descriptions**: `appsettings.cpp`, `penpresets.cpp` and `recovery.cpp` were read; they parse the user's own files in the user's own folders, which I did not treat as hostile. I did not test out-of-range values in the settings file (`mainwindow.cpp:639`, `690`, `1924`, `2553-2568` read them).
- **EXIF**: `loadDropped` takes the orientation from `QImageReader::transformation()`, which only yields Qt's eight values; read, not tested with out-of-range tags.
- **Deep XML nesting and quadratic inputs**: entity expansion is refused by `QXmlStreamReader` (tested: a billion-laughs `.qink` is refused in 54 ms). Deeply nested elements and very long attribute lists were not timed.
- **Not read**: `recoverywriter`, the rest of `mainwindow.cpp` and `widget.cpp` outside the lines listed under "Files read", `docs/line-based-file-format.md` (a01's F-027 covers it).
