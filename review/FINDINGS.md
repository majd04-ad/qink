# QInk full review before 1.0.0

- **Reviewed commit**: `263abef932ac753fbeb21389aef1dc2c8160c7e4` (`master`, "docs: ADR 0042, drawing without waiting")
- **Date**: 2026-12-18
- **Model**: claude-fable-5-2 (main session and every helper)
- **Branch**: `review/full-1.0`
- **Status**: IN PROGRESS. This file is generated (see "How to resume") as areas are verified and merged. Until an area is
  ticked below, its findings live only in `review/areas/NN-name.md` (unverified drafts are marked so).

## Area checklist

Ticked once the area's findings have been verified by a second reviewer and merged below.

- [ ] 1. Saving, loading and data loss (`review/areas/01-saving-loading.md`)
- [ ] 2. Untrusted input (`review/areas/02-untrusted-input.md`, `02-untrusted-input-fuzzing.md`)
- [ ] 3. Threads (`review/areas/03-threads.md`)
- [ ] 4. Document model and undo (`review/areas/04-model-undo.md`)
- [ ] 5. Canvas and drawing (`review/areas/05-canvas-drawing.md`)
- [ ] 6. Tools (`review/areas/06-tools.md`)
- [ ] 7. Input (`review/areas/07-input.md`)
- [ ] 8. UI (`review/areas/08-ui-windows.md`, `08-ui-panels.md`)
- [ ] 9. Build, CI and packaging (`review/areas/09-build-ci-packaging.md`)
- [ ] 10. Tests (`review/areas/10-tests-core.md`, `10-tests-app.md`, `00-baseline.md`, `13-static-analysis.md`)
- [ ] 11. Manual and docs (`review/areas/11-manual-docs.md`)
- [ ] 12. Across areas (`review/areas/12-across-areas.md`)

## How to resume (for a session picking this up after a cut-off)

State at 2026-12-18 22:10 UTC (second 5-hour window; the helpers were stopped by the limit a second
time at 15:05 UTC and the machine was restarted in between, keeping its disk). Earlier: the three builds exist and their test runs are done (see
`review/tools.md`); findings F-001 to F-003 are verified (`review/areas/00-baseline.md`). Fifteen
area reviewers were started at about 14:45 UTC; twelve were stopped after about seven minutes by the
account's 5-hour usage limit (HTTP 429) and were resumed from their saved conversations with
`SendMessage` between 14:56 and 15:02 UTC, a few at a time. If they are stopped again, resume them
the same way (agent ids below); do not start new reviewers for areas that have one.

1. Read this file and everything in `review/areas/`. An area file whose status line says
   `DRAFT (unverified)` was written by its reviewer and not yet checked; `VERIFIED` means a second
   reviewer tried to disprove each finding and the file holds only what survived.
2. Carry on with the first unticked area in the checklist. Do not start over.
3. `FINDINGS.md` and `findings.json` are **generated**: `python3 review/helpers/merge/build_findings.py`
   builds them from the VERIFIED area files, `review/helpers/merge/meta.json` (fix groups, duplicates,
   severity and area corrections by the main session) and the hand-written sections in
   `review/helpers/merge/parts/`. To change a finding, change its area file or `meta.json` and run the
   script again; to change the summary, fix order, format freeze, design notes or "not covered",
   change the part.
4. The review machine is set up as `review/tools.md` says. If the machine is still the same one,
   everything is under `/opt` (`/opt/qink-env.sh`, `/opt/qink-review/`), and the builds are
   `build/`, `build-asan/`, `build-tsan/` in the checkout. If it is a new machine, rebuild the
   environment from `review/tools.md` and copy `review/helpers/` to `/opt/qink-review/`
   (`BRIEF.md`, `VERIFY.md`, `as-user.sh`, `next-id.sh`, `kit/`; `qink-env.sh` and `build-deps.sh`
   go to `/opt/`), and set `/opt/qink-review/id.counter` to the highest ID in `review/helpers/id.log`.
5. `review/helpers/BRIEF.md` is what every reviewer is given (ground rules, machine, severity scale,
   finding format); `review/helpers/VERIFY.md` is the verifiers' brief. Finding IDs come from
   `next-id.sh` and are never reused.

Helpers and the files they write (tag, area file, agent id for `SendMessage`):

| Tag | Area file | Agent id |
|---|---|---|
| a01 | `01-saving-loading.md` | a4d04c998d50cfa14 |
| a02 | `02-untrusted-input.md` | aee4c91da8cd9ffa7 |
| a02fuzz | `02-untrusted-input-fuzzing.md` (build folder `build-fuzz`) | a7501b7dfbe30fe8d |
| a03 | `03-threads.md` | ae234e21b21cdd51f |
| a04 | `04-model-undo.md` | ab24a4357e19e5d01 |
| a05 | `05-canvas-drawing.md` | acc6f0269095ba6bb |
| a06 | `06-tools.md` | a41a4bb7fa871110c |
| a07 | `07-input.md` | aea55985de6e972bb |
| a08a | `08-ui-windows.md` | a9c7563586bd89edc |
| a08b | `08-ui-panels.md` | aa53599fd13e26ae2 |
| a09 | `09-build-ci-packaging.md` (build folders `build-a09-*`) | a9959da8ff4e17d05 |
| a10a | `10-tests-core.md` | ac9cc6df2565cdb4a |
| a10b | `10-tests-app.md` | a4848f5379a316f6f |
| a11 | `11-manual-docs.md` | a093db97b4a31315e |
| a13 | `13-static-analysis.md` (clang-tidy, clazy, cppcheck, leaks) | a10c192a8f4317245 |
| a14 | `14-format-freeze.md` (the format as a design about to be frozen) | a04f93183f8b28a6a |

Area 12 (across areas) starts when the others are done. Verifiers (one per area file, a fresh agent
given `VERIFY.md`) are listed here as they are started:

| Area file | Verifier agent id | State |
|---|---|---|
| `02-untrusted-input.md` | a640f591c50eeb001 (tag v02) | started 22:10 UTC |
| `14-format-freeze.md` | a762dd1c517321b31 (tag v14) | started 22:25 UTC |
| `01-saving-loading.md` | a21d5cb86e68fe08c (tag v01) | started 22:20 UTC |
| `04-model-undo.md` | a7d2cfdd7be1252de (tag v04) | started 22:23 UTC |

Running in the background on the review machine (no helper needed; restart them if the machine was restarted):

- Fuzzers: `/opt/qink-review/scratch/a02fuzz/run/drive.sh` (17 libFuzzer harnesses written by a02fuzz, two at a
  time, 10 minutes each, in rounds; started 21:58 UTC; `touch run/STOP` ends it after the current round; results in
  `run/summary.tsv`, `run/logs/`, `run/crashes/`). The harness sources are to be copied to
  `review/evidence/fuzz-harnesses/` by a02fuzz when it is resumed.
- TSan with an instrumented Qt: Qt 6.8.3 built with `-fsanitize=thread` is in `/opt/qt-tsan`, QInk built against it
  in `build-tsan-qt`; the full test run's log is `/opt/qink-review/scratch/ctest-tsan-qt.log`.

Usage limit: one 5-hour window pays for only about 15 helpers working 8 minutes. Run **four helpers at a time**,
most valuable areas first, and let each finish. Order of the waves: (1) a02, a01, a14, a04 and the verifier of
area 2; (2) a03 (give it the TSan-with-instrumented-Qt log), a02fuzz (give it the fuzzers' results), a05, a06;
(3) a07, a08a, a08b, a09; (4) a10a, a10b, a11, a13; verifiers as area files are finished; area 12 last.

## Summary

| Severity | Findings |
|---|---|
| critical | 0 |
| high | 4 |
| medium | 5 |
| low | 6 |
| **all** | **15** |

_Not written yet._

## Fix order

_Not written yet._

## Findings

<!-- ===== high ===== -->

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
- **Verification**: holds, severity kept (high), one finding is the right shape. Re-ran every part. Core test: all 10 rows fail; `.qink`, `.xoj` and `.xopp` all take `inf`/`1e300`/`300000` as a page height. Window test under a memory cap: a 188-byte `.qink` and a 677-byte PDF each made the window reach ~1.1-1.3 GiB (the memory grows with the height; the reviewer's 5.4 GB at 300000 is consistent). Dotted-paper row under `ulimit -v 1500000`: `terminate called after throwing an instance of 'std::bad_alloc'`, SIGABRT (exit 134) in ~4 s. UBSan: `page.cpp:105:29 inf is outside the range of representable values of type 'int'`, and an inf page in a real window also gave `pagelayout.cpp:31:26` and several `qrect.h` signed-integer overflows (so the UB spreads past `page.cpp`). The three effects share one root cause -- a page's size is taken from the file with only `> 0` -- and a single `Page::validSize()` bound closes all three (the dotted abort too: the whole-page draw passes no clip region, so clipping does not help a genuinely huge page; the bound does). Keep as one finding; the `pixelWidth/Height` clamp and a per-page dot/line cap are cheap extra guards, not separate findings. Reachable from File > Open and Import (`mainwindow.cpp:1270`) and from any PDF's MediaBox.

### F-040 · high · Untrusted input · A crafted file's embedded SVG reads a local image by path into what the user saves and sends back

- **Where**: `src/core/model/image.cpp:96-111` (`Image::loadFromData`: `QImageReader` with no fixed format, so an SVG picture is rendered by the `qsvg` plugin), reached from `.qink` entries and inline pictures (`document.cpp:414-440`), `.xopp` pictures and the clipboard; the plugin ships because `QInkApp` links `Qt6::Svg` (`CMakeLists.txt:268`)
- **Status**: proven (test)
- **What is wrong**: a picture in a document is decoded with no format given, so a picture entry named `images/x.png` that is really SVG is handed to QtSvg. An SVG `<image xlink:href="…">` (or the SVG 2 `href`) pointing at an absolute path on the victim's disk makes QtSvg open that local file and draw it into the rendered picture. The picture then holds the file's pixels, and saving writes them into the `.qink` (and an exported `.xopp`'s picture) as PNG. This is the same exfiltration shape as F-004, by a different route: no PDF, no `.xopp` path handling, just a picture in any document QInk reads.
- **How it fails**: an attacker sends `notes.qink` whose one picture is a 300-byte SVG with `href="/home/victim/Pictures/private.png"`, laid somewhere easy to miss. The victim opens it (the private image is read and rendered into the picture, silently), adds to the document, saves and sends it back. The attacker unzips `images/*.png` and has the victim's picture. Only image files render usefully (a text file would not), and the attacker must know or guess the path.
- **Evidence**: `review/evidence/F-040/` (`tst_f040_svg_reads_local_file.cpp`, both rows fail: the local file's pixels are in the opened document and in the saved `.qink`). A `file://` URL href was NOT followed by this Qt's plugin; a bare path and the SVG 2 `href` both were. Whether QtSvg fetches a remote `http(s)://` href (an on-open network callout) was not tested here (no network) and should be checked before 1.0.
- **Why it happens**: `QImageReader reader(&buffer); … const QImage image = reader.read();` picks the decoder by signature, and the `qsvg` image-format plugin (from the linked `qtsvg`) renders the SVG, hrefs and all. QInk needs no SVG picture support in documents at all; it only writes PNG and JPEG.
- **Suggested fix**: F-017's fix closes this: read a document's pictures only as PNG or JPEG by signature, so an SVG is never rendered. If SVG pictures are ever wanted, they must be rendered with external references disabled.
- **Test to add**: the evidence test in `tst_fileformat`, and the same for a `.xopp` picture in `tst_xopp`.
- **Related**: F-017 (same root cause: documents are decoded by any installed plugin; its fix closes this), F-004 (same exfiltration shape, via a PDF path; rated high), F-021 and F-016 (an SVG is also a pixel bomb: 627 bytes decode to a 244 MiB picture here), ADR 0031.
- **Format impact**: yes (part of FZ-2: "PNG or JPEG only").
- **Verification**: found by verifier v02 while checking F-017's untested SVG case; proven by the evidence test on the prebuilt GCC build. Rated medium (below F-004's high) because it exfiltrates only image files and F-017's one-line fix removes it; the main session may align it with F-004 at high, since it is the same "a crafted file takes a private file off the disk into what the user sends back" and needs no save-side trick beyond the victim returning the file. Second check (main session, since the finder was the verifier): the evidence test was built and run again by the main session on the GCC Debug build; both rows fail as the README shows, and `Image::loadFromData` (`src/core/model/image.cpp:96-103`) sets no format on its `QImageReader`. Severity raised to high by the main session to match F-004: the same reach (a file the victim opens, saves and sends back carries a local file out), and the picture can be put where the victim does not see it.

<!-- ===== medium ===== -->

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
- **Verification**: holds for the main case, severity kept (medium); one claim corrected. Re-ran the evidence test: an 8200x8200 picture in a document saves to a 217 KB `.qink` that `loadQInk` then refuses ("Rejecting image as it exceeds the current allocation limit of 256 megabytes"). The refusal path is the container-entry picture (`readPagePart`, `document.cpp:429`: `!newImage.loadFromData(*data)` returns false for the whole file), which is what `saveQInk` writes today (docversion 7). CORRECTION: the "old .moj is refused" claim is wrong -- I tested the inline base64 path (`Image::fromXml`, docversion <= 5) with the limit lowered to 1 MB: the file OPENS and the oversized picture is silently dropped (`fromXml` ignores `loadFromData`'s result, the empty picture is then left out on save), so a `.moj`/old `.qink` with a scan past the limit loses the scan without warning rather than refusing to open. Both are bugs; the fixer should handle both the entry path (refuses the file) and the inline path (silent loss). Reachable via paste/drop of image data (`widget.cpp:2364`, `:2541`) which bypass the reader entirely, as the finding says. Relates to F-040 (SVG is another way past the reader and makes an over-limit picture from a tiny file).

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
- **Verification**: holds, severity kept (medium); the package question is now answered and the SVG case produced a new finding. Re-ran the evidence test: BMP, PPM, XPM and SVG in `images/a.png` all decode and the file opens. Packages (`release.yml`): `QInkApp` links `Qt6::Svg` (`CMakeLists.txt:268`), so `qtsvg` is present and `linuxdeploy-plugin-qt`/`windeployqt`/`macdeployqt` bundle `plugins/imageformats` including `libqsvg`; `install-qt-action` is called with no `modules`, so the `qtimageformats` add-on is NOT installed and `tiff`, `webp`, `tga`, `wbmp`, `icns` plugins do NOT ship, while `svg`, `bmp`, `gif`, `ico`, `xpm`, `pbm/pgm/ppm`, `xbm` (qtbase + qtsvg) DO. So the portability trap is real and concrete: a `.qink` with a WebP or TIFF picture opens on a dev machine (or a KDE desktop) and is "Couldn't open file" in the shipped package, and after the freeze such files must keep their behaviour. The SVG case the reviewer flagged as most important: I tested an SVG that refers to another file and it reads that local file -- see new finding F-040. F-017's fix (read only PNG/JPEG by signature) also closes F-040.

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
- **Verification**: holds, severity kept (medium). Re-ran the evidence test: a 8,925-byte `.qink` with four 7900x7900 single-colour PNGs opens with no question into 952 MiB of pixels; each further picture is ~2 KB in the file and ~238 MiB decoded, and the archive may hold up to 10,000 entries (`container.cpp:149`). ADR 0031 line 107 names "the pixels of many different pictures" as explicitly NOT limited yet, so this is a known gap, not an overlooked guard; the reviewer's suggested `QImageReader::size()` running sum fits ADR 0036's model. Reachable from File > Open.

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
- **Verification**: holds, severity kept (medium). Re-ran the evidence test: a custom dash imported from `.xopp` as `QList(2, 1.5, 0.25, 1)` becomes `QList(1, 0)` (solid) after save-and-open. TWIN: a01's F-013 (`review/areas/01-saving-loading.md`) reports the same silent custom-dash-to-solid loss; noted here, not merged (the main session decides). `toXml`'s `else { patternString = "solid"; }` (`stroke.cpp`) is the cause. The need for a new attribute or value before the freeze (FZ-5) is why this is worth fixing now.

### F-001 · medium · Tests · Running the tests as root replaces the `/dev/full` device with a regular file

- **Where**: `tests/tst_fileformat.cpp:1029-1041` (`TestFileFormat::failedSaveKeepsTheFile`); the save it calls is `src/core/formats/gzip.cpp:141` (`writeFileSafely`)
- **Status**: proven (test)
- **What is wrong**: the test saves a document to `/dev/full` and expects the save to fail. Run as root, the save succeeds: `QSaveFile` creates its temporary file in `/dev` and renames it over the device node, so `/dev/full` becomes a 3 KB `.qink` file until the machine (or container) is rebuilt.
- **How it fails**: build the tests in a container or chroot as root (Docker-based CI, many packaging chroots) and run `ctest`. `failedSaveKeepsTheFile` fails, and from then on `/dev/full` is a regular file: every later program on that system that relies on `/dev/full` to simulate a full disk silently writes into a file instead. It happened on the review machine.
- **Evidence**: `review/evidence/F-001/` (README with the commands and the observed `ls -l /dev/full` before and after).
- **Why it happens**: the test's only precondition is that `/dev/full` exists (`if (!QFileInfo::exists(QStringLiteral("/dev/full"))) QSKIP(...)`), then `QVERIFY(!doc.saveQInk(QStringLiteral("/dev/full")));`. `writeFileSafely` uses `QSaveFile` with `setDirectWriteFallback(true)`: the test only works because an unprivileged user cannot create `/dev/full.XXXXXX` beside the device and Qt falls back to writing the device in place. Root can create it, so the atomic rename replaces the device.
- **Suggested fix**: skip the test when the effective user can write to `/dev` (`geteuid() == 0`, or `QFileInfo("/dev").isWritable()`); better, stop using a system device at all: simulate the failed write with something inside the test's own `QTemporaryDir` (a target that is a directory; a read-only folder for the temporary file together with a read-only target; or a small seam in `writeFileSafely` for tests). Whatever is chosen must never be able to rename over a device node.
- **Test to add**: none new; `failedSaveKeepsTheFile` itself must leave `/dev/full` a character device when run as root (check `QFileInfo` / `stat` at the end of the test as a guard). It belongs in `tst_fileformat`.
- **Related**: F-003 (the same three tests fail as root). CLAUDE.md section 6.3 (build and test gate).
- **Format impact**: no
- **Verification**: observed during the first test run (as root), `/dev/full` restored with `mknod`, cause confirmed by reading `writeFileSafely` and by the same test passing, and the device staying a device, when run as an unprivileged user.

<!-- ===== low ===== -->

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

### F-018 · low · Untrusted input · Numbers in a file are not checked: "nan", "inf" and 1e308 become widths, pressures and coordinates

- **Where**: `src/core/model/stroke.cpp:369-410` (`fromXml`), the matrices of text and pictures (`readPlacement`), `src/core/model/document.cpp:176-181` (`.xoj`), `src/core/model/strokeoutline.cpp:57`; for comparison `src/core/formats/xopp.cpp:52-56` (`number()` drops values that are not finite)
- **Status**: proven (ASan) (UBSan reports on the ASan+UBSan build, and a failing test)
- **What is wrong**: `toDouble()` accepts "nan", "inf" and "-inf", and the `.qink` and `.xoj` readers use every result as it is. The `.xopp` reader filters values that are not finite but accepts any magnitude and sign.
- **How it fails**: no crash or hang was found (Qt's raster engine and the PDF export survive all of the cases tried, including dash lengths that are negative, zero or infinite). What happens: the element's bounding rectangle is `nan` or infinite (tested), and the values stay in the file through a save (a `nan` pressure was written and read back as `nan`); what such bounds do to selecting and erasing was not tried case by case; drawing code converts such values to `int`, which is undefined behaviour (UBSan: `strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'`, and signed overflows inside `qrect.h`; exporting a picture with a matrix of no area to `.xopp` reports the same in `qmath.h:39`). Undefined behaviour that happens to be harmless with today's compilers on x86-64 is not a promise.
- **Evidence**: `review/evidence/F-018/` (`tst_f018_numbers.cpp`: five rows, each with bounds that are not numbers).
- **Why it happens**: no reader has a "usable number" helper; each attribute is `value(...).toDouble()`.
- **Suggested fix**: one helper in `core/formats/numbertext` (finite, and within a range given by the caller) used by all three readers; an element whose numbers fail is left out and counted, so that the user can be told. `addArc` and the other float-to-int casts clamp first.
- **Test to add**: the evidence test in `tst_fileformat`; the same values through `.xoj` and the clipboard.
- **Related**: F-006 (page sizes are the same problem with worse effects), F-005, FZ-1.
- **Format impact**: yes, small (FZ-1).
- **Verification**: holds, severity kept (low). Re-ran plain (5 rows fail: inf/nan/1e308 bounds in strokes, text and picture matrices from `.qink`/`.xoj`) and ASan/UBSan (confirmed `strokeoutline.cpp:57:51 inf is outside the range of representable values of type 'int'` and `qrect.h` signed-integer overflows). Low is right: no crash or hang was produced, only currently-harmless UB and non-finite bounds that persist through a save. NOTE: the `strokeoutline.cpp:57` UB is the same location as F-039 (area 04, model-undo); the two overlap -- cross-referenced for the main session.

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
- **Verification**: holds, severity kept (low). Re-ran the evidence test: with the limit lowered to 1 KiB, 12 KiB of `application/x-qink-*` clipboard XML is still parsed whole on the GUI thread (`fromQInkXml` has no `SizeLimit::Gate`). ADR 0036 line 66-67 states the clipboard "stays within 1 GiB", which is not enforced, so this is a real gap against the ADR; low because it needs a hostile clipboard producer and the pasted content is still bounded by what fits on the clipboard.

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
- **Verification**: holds, severity kept (low). Re-ran the evidence test: dropping a file that is not a picture leaves one "Drop image" undo step and a 10x10 empty selection, with no message; the empty picture is left out on save so nothing wrong reaches the file (confirmed: elements on page 0). `widget.cpp:2547` ignores `loadDropped`'s bool. Low is right (cosmetic/UX plus an unneeded whole-file `readAll()` on the GUI thread).

### F-002 · low · Tests · The tests do not compile without warnings under Clang (6 warnings), which the macOS job uses

- **Where**: `tests/pagesummary.h:24` (3 times, once per including test), `tests/tst_fileformat.cpp:1478` (2), `tests/tst_ruler.cpp:230` (1)
- **Status**: proven (test)
- **What is wrong**: with Clang and the project's own flags (`-Wall -Wextra -Wpedantic`) the tests give six warnings: five `-Wpotentially-evaluated-expression` (`typeid(*element)` and `typeid(*read->elements().at(i))`: the operand is evaluated, with its side effects) and one `-Wunused-lambda-capture` (`[top]` captures a constant that needs no capture). CLAUDE.md asks for zero warnings ("Never complete a task with compiler errors, new warnings, or failing tests"; "Fix all compiler and Qt deprecation warnings at their source"). GCC, which the Linux CI job uses, gives none, so nobody saw them; the macOS job builds with AppleClang and CI does not treat warnings as errors.
- **How it fails**: no wrong behaviour today. The build log of the macOS job carries warnings on every run, which hides new ones.
- **Evidence**: `review/evidence/F-002/clang-18-warnings.log` (Clang 18.1.3; the library and application sources themselves compile without warnings under both compilers).
- **Why it happens**: `QCOMPARE(typeid(*read->elements().at(i)), typeid(*selection.elements().at(i)));` and `.arg(QString::fromLatin1(typeid(*element).name()))` dereference a smart pointer inside `typeid`; `const int top = ...; const auto label = [top](qreal x) {...}` captures a constant-initialised `const int`.
- **Suggested fix**: bind the element to a reference first (`const Element &e = *element; typeid(e)`); drop the capture. Then consider `-Werror` (or `CMAKE_COMPILE_WARNING_AS_ERROR`) in CI on all three compilers so that the zero-warnings rule is checked by a machine.
- **Test to add**: none; a CI setting.
- **Related**: CLAUDE.md sections 4 ("Zero Warning Suppression") and 6.3.
- **Format impact**: no
- **Verification**: both builds were made twice (ASan and TSan configurations) with the same six warnings; the GCC 13 build log has none.

### F-003 · low · Tests · Three tests fail when the suite is run as root

- **Where**: `tests/tst_fileformat.cpp:1037` (`failedSaveKeepsTheFile`), `tests/tst_fileformat.cpp:3105` (`pdfExportFailureLeavesNoFile`), `tests/tst_settings.cpp:404` (`unwritableFolderAddFails`)
- **Status**: proven (test)
- **What is wrong**: three tests make a write fail through file permissions (a folder set read-only, or `/dev/full`). Root ignores permissions, so run as root the writes succeed and the tests fail, although the code under test is fine.
- **How it fails**: `ctest` as root (a container build, a packaging chroot) reports `87% tests passed, 2 tests failed out of 15` (`tst_fileformat`, `tst_settings`). A packager who runs the suite in `check()` as root sees a red suite and either drops the tests or ships anyway.
- **Evidence**: `review/evidence/F-003/` (the failing output as root; as an unprivileged user 15 of 15 pass).
- **Why it happens**: `QVERIFY(QFile::setPermissions(locked, QFileDevice::ReadOwner | QFileDevice::ExeOwner));` followed by `QVERIFY(!QInkDoc::PdfExport::write(doc, locked + "/out.pdf", &error));` (and the same pattern with `SnippetStore::add`). The tests already skip on Windows for the same reason ("folder permissions do not stop writing on Windows") but not for root.
- **Suggested fix**: in each of the three, probe first whether the restriction holds (try to create a file in the locked folder) and `QSKIP` with a clear message when it does not, as is done for Windows; or make the failure independent of permissions (see F-001).
- **Test to add**: none; the three tests gain a skip. A CI job that runs the suite once as root in a container would keep it so.
- **Related**: F-001.
- **Format impact**: no
- **Verification**: the three failures are in the root run's log; the same binaries pass when run through an unprivileged user.

## Format freeze

_Not written yet._

## Design notes

_Not written yet._

## Not covered

_Not written yet._
