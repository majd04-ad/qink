# Area 02: Untrusted input (fuzzing)

- Status: DRAFT (unverified)
- Reviewer: a02fuzz (libFuzzer harnesses over the readers of outside data; the audit by reading is a02's, in `02-untrusted-input.md`)
- Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

The question of this part: does any byte sequence that reaches one of QInk's readers (a `.qink`,
`.xopp` or `.xoj` file, the clipboard, a dropped picture, a PDF, a recovery description) crash
it, corrupt memory, hang it, or break a property the ADRs promise (what is saved opens again and
is the same; reading on threads reads the same as reading on one)?

Short answer: **no memory error was found.** In 124,977,012 executions over 17 harnesses,
AddressSanitizer reported nothing in QInk's own code. Every failing input the fuzzers kept is
explained by a finding that is already written up (F-005, F-013/F-028, F-018, F-039) or by a
decision in ADR 0031; the triage is in "Not covered", with the numbers per harness. Four new
findings came out of the work: one from a sanitizer report followed to its cause (F-048), one
from reading the code for the property harness (F-049), and two from probes written because the
fuzzers' small inputs cannot show slow reading or large memory (F-061, F-065).

## Files read

Fully: `src/core/formats/` (`container`, `qinkdoc`, `gzip`, `sizelimit`, `loadprogress`,
`numbertext`, `xmlpieces`, `readthreads`, `clipboardformat`, `pdfreader`, `xopp`, `pdfexport.h`,
`pdfexport_p.h`, `recovery.h`), `src/core/model/` (`document`, `stroke`, `image`, `text`,
`element.h`, `page`, `pagebackground`, `pagelist.cpp`, `pdfsource`, `selection.h`),
`src/core/geometry`, `src/core/view/pagelayout.cpp`, `tests/pagesummary.h`,
`tests/pdffixtures.h`, `tests/photofixture.h`, `CLAUDE.md`, ADRs 0031, 0036, 0039.

In part: `src/core/formats/recovery.cpp` (161-245: `fromJson`, leftovers),
`src/core/model/selection.cpp` (20-110, 150-329), `src/app/canvas/pagerenderer.cpp` (160-260,
600-700), `src/app/canvas/widget.cpp` (2135-2160, 2240-2275), `src/app/panels/pagelist.cpp`
(280-310), `src/app/canvas/tools/selecttool.cpp` (340-372), `src/app/ui/backgroundopen.h` and
`backgroundopen.cpp` (30-50, 110-167: the dialog, Cancel and quitting), ADR 0034 (1-80).

Not read: `pdfexport.cpp`, `recoverywriter`, `strokeoutline.cpp`, the rest of `recovery.cpp` and
`selection.cpp`, everything else in `src/app/`.

## Findings

### F-061 · high · Untrusted input · A file of a few hundred KB keeps every QInk window dead for minutes; Cancel only hides the dialog, and the windows cannot be closed

- **Where**: `src/core/model/document.cpp:588` (also `document.cpp:145`, `document.cpp:468`, `src/core/formats/xopp.cpp:844`, `xopp.cpp:353`; Cancel is looked at between pages, `document.cpp:124` and `xopp.cpp:852`); what the window does meanwhile: `src/app/ui/backgroundopen.cpp:119-138` (waits for the thread), `src/app/ui/mainwindow.cpp:1373-1413` and `:1431-1432` (no input to any window while a file is read), `mainwindow.cpp:1955-1962` (closing waits for the read)
- **Status**: proven (test)
- **What is wrong**: the time to read one start tag grows with the square of the number of its
  attributes, and the time to read a document with the product of the namespace declarations in
  scope and its elements. No limit stands before the reader, and a Cancel is looked at only
  between pages (ADR 0035: "a flag they check between pages"), never while the reader is inside
  one tag or one page.
- **How it fails**: open (or import) a crafted `.qink` or `.xopp` (both measured; `.xoj` files
  and the clipboard go through the same reader) whose first page element has 80,000 attributes
  QInk does not know: a file of 180 KB. "Opening ..." stays for 13 seconds; with 200,000
  attributes (a file of about 450 KB, 2.2 MB of XML) for 97 seconds; four
  times as long for twice as many, so about 40 minutes for a file of about 2.3 MB (computed, not
  run). The size limits do not bound it: XML is read without a question up to 1 GiB (585 MiB on a
  machine with 8 GiB), which at this growth is years. While the file is read no window of QInk
  takes input (`mainwindow.cpp:1431`, an event filter for the whole application, and the
  application-modal dialog, `backgroundopen.cpp:38`). Pressing Cancel hides the dialog and
  nothing else: measured on a real `MainWindow` with 60,000 attributes, the read went on for
  6 seconds after the click, and in that time the dialog was gone, a key press did not reach
  the window, and `close()` was refused (`closeEvent` sets `m_closeWhenRead` and ignores the
  event until the read is through). So after Cancel the user has windows that look alive, take
  no pen, key or mouse, do not close, and show nothing that says why; Quit waits the same way
  (`backgroundopen.cpp:139-146`). The user has to kill QInk; what was unsaved in other windows is
  left to the recovery copies. A root with 40,000 namespace declarations (a file of 100 KB) shows
  the same growth, 4.5 times the time for twice as many declarations and elements.
- **Evidence**: `review/evidence/F-061/` (`tst_f061_attribute_time.cpp`, `observed.log`; for the
  window, `tst_f061_cancel_in_window.cpp` and `observed-window.log`, added by the verifier). Add
  `qink_add_test(tst_f061_attribute_time QInkCore)` and
  `qink_add_test(tst_f061_cancel_in_window QInkApp)` to `tests/CMakeLists.txt`, copy the files
  into `tests/`, build, run `QT_QPA_PLATFORM=offscreen build/bin/tst_f061_attribute_time` (45 s)
  and `build/bin/tst_f061_cancel_in_window` (8 s).
  Observed (ASan build, Qt 6.8.3): 40,000 attributes 2,324 ms, 80,000 13,429 ms (`.qink`);
  3,631 ms and 15,314 ms (`.xopp`); namespaces 20,000: 318 ms, 40,000: 1,634 ms; Cancel after
  205 ms, back after 8,393 ms; `Totals: 2 passed, 4 failed`. Run again by the verifier with the
  GCC build: 2,794 and 12,911 ms; 2,310 and 12,931 ms (`.xopp`); 280 and 1,249 ms; Cancel after
  200 ms, back after 6,032 ms; the same four fail. In the window (GCC build): `Cancel clicked
  after 540 ms; loadFile came back after 6488 ms (not opened)`, `half a second after Cancel:
  dialog visible 0, key presses reaching the window 0 of 1, window.close() gave 0`. With the GCC
  build and plain XML: 20,000: 0.4 s, 40,000: 2.9 s, 100,000: 27 s, 200,000: 97 s, on one thread
  and in pieces alike (the reviewer's numbers; not run again).
  Found by a timing probe written beside the fuzzers (each shape of document at n and 2n), not by
  a fuzzer: their inputs are at most 64 KiB.
- **Why it happens**: all reading goes through `QXmlStreamReader`. In Qt 6.8.3,
  `QXmlStreamReaderPrivate::resolveTag` (`qtbase/src/corelib/serialization/qxmlstream.cpp:1650-1676`)
  builds the attributes of a start tag and compares each with all earlier ones to refuse a
  repeated name: `for (qsizetype j = 0; j < i; ++j) { if (attributes[j].name() == attribute.name() && ...`
  (`:1667-1675`), n(n-1)/2 comparisons for n attributes, about 4 ns each here. And
  `namespaceForPrefix` (`:1583-1589`) walks every declaration in scope, newest first, for each
  element (`:1646`) and each prefixed attribute (`:1663`); an element without a prefix walks them
  all when no default namespace is declared. Both run inside one `readNext()`. QInk hands the
  reader the bytes as they come:
  `QXmlStreamReader reader(&device); while (!reader.atEnd()) { reader.readNext();` and asks
  `progress->cancelled()` only when a `page` starts. `BackgroundOpen::run` leaves its event loop
  only when the thread has ended (`backgroundopen.cpp:122-138`); Cancel sets the flag
  (`:44-46`, `:159-162`) and `QProgressDialog` hides itself. QInk's own tags have at most about
  ten attributes and one or two namespaces, so no honest file comes near.
- **Suggested fix**: look at the bytes before the reader does. `XmlPieces::cut` already walks
  every tag with `tagEnd`; the same walk can count the attributes of each start tag (quote pairs
  outside values) and the namespace declarations of the whole document, and the document can be
  refused as not readable above a bound: a few hundred attributes on one tag, and far fewer
  namespace declarations in the whole document (they cost time for every element after them, and
  empty elements compress a thousand to one: 1,000 declarations still make reading many times
  slower; QInk writes none, so a bound like 16 loses nothing). The walk is linear and runs
  before any thread starts. It has to run for documents that are read on one thread too (small
  ones, and those with comments or CDATA, where the cut gives up today), and for `.xopp`, `.xoj`
  and the clipboard. Other options: a watchdog that abandons the reading thread on Cancel (the
  thread cannot be stopped inside Qt, so it would run on in the background until done, and the
  window would have to be given back to the user while it does); or report the quadratic check
  to Qt and wait. Whatever is chosen, write the bound into the format description (F-027) before
  1.0, so that a later version does not write tags 1.0 refuses. Apart from the bound: while a
  cancelled read is still running, say so (keep the dialog with "Stopping ..."), so that a slow
  stop of any cause does not look like a dead program.
- **Test to add**: `tst_fileformat`: a document whose page has 100,000 attributes is refused (or
  opened) within a second; `tst_xopp`: the same for an import. Both take half a minute now.
  `tst_commands`: the window test of the evidence folder (Cancel clicked, `loadFile` back within
  a second).
- **Related**: ADR 0035 (Cancel is checked between pages; every window waits; closing waits for
  the read), ADR 0036 (size limits count bytes, not this), ADR 0039, F-006, F-019 (the clipboard
  is read by the same reader, on the main thread), F-021, F-027. A separate defect from the
  merged findings of `02-untrusted-input.md`: F-006 and F-021 are about memory (page sizes and
  pixels), F-018 about numbers; none is about reading time.
- **Format impact**: no (a bound on attributes per tag would be a rule of the format, to be
  written down; no file QInk writes is affected)
- **Verification**: re-ran the evidence with the GCC build at two sizes each (factors 4.6, 5.6
  and 4.5 for twice the input: the square law holds), read the cause in Qt 6.8.3
  (`qxmlstream.cpp:1667-1675` and `:1583-1589`) and QInk's cancel checks (between pages only,
  as ADR 0035 states), and wrote `tst_f061_cancel_in_window.cpp`: on a real `MainWindow`, Cancel
  hides the dialog while the windows stay without input and cannot be closed until the tag is
  through. Corrected "Cancel does nothing" accordingly. Severity raised from medium to high: by
  the scale a hang reachable from a crafted file is high, and this one is the same on every
  machine, has no way out but killing the program (as F-006's ending has), and is not bounded by
  ADR 0036's limits; F-021, which is medium, depends on the machine's memory and opens normally
  on a large one.

### F-065 · medium · Untrusted input · A file of about 1 MB takes tens of gigabytes without a question: the memory estimate is several times too low for empty elements

- **Where**: `src/core/formats/sizelimit.h:24` (`XmlFactor`, used at `sizelimit.h:40`); the elements are made at `src/core/model/document.cpp:440-443` (pictures), `document.cpp:445-453` (texts) and by `pageOf` (pages, `document.cpp:605`)
- **Status**: proven (test)
- **What is wrong**: ADR 0036 decides whether to ask ("very large, open anyway?") or to stop by
  an estimate of the memory a document needs: 7 times its page XML. The factor was measured on
  honest documents. A document of empty elements takes 33 to 48 bytes for each byte of XML,
  because an 8-byte tag becomes an object of several hundred bytes. The estimate is an average
  taken for a bound.
- **How it fails**: a `.qink` whose XML is `<image/>` repeated (a picture with no data, kept as
  an element nobody sees), `<text/>` or `<page/>`. With 10 MB of XML (a file of 15 KB) QInk
  estimates 70 MB and takes 480 MB, 330 MB and 365 MB. Nothing is asked. On a machine with 8 GiB,
  XML up to 613 MB counts as "needs 4 GiB" and is opened without a question; as `<image/>`
  repeated it takes 29 GB, from a file of 0.9 MB. On 16 GiB and more, 1 GiB of XML opens without
  a question and takes about 50 GB, from a file of 1.6 MB (both computed from the measured
  factor, not run). The system then kills QInk or swaps until it is unusable; unsaved work in
  other windows is left to the recovery copies. "Opening ..." shows meanwhile, but its Cancel is
  looked at between pages only (F-061), so for the shapes that sit inside one page it does not
  stop the reading (from the code; not run at that size).
- **Evidence**: `review/evidence/F-065/` (`tst_f065_memory_estimate.cpp`, `observed.log`). Add
  `qink_add_test(tst_f065_memory_estimate QInkCore)` to `tests/CMakeLists.txt`, copy the file
  into `tests/`, build without sanitizers, run
  `QT_QPA_PLATFORM=offscreen build/bin/tst_f065_memory_estimate` (20 s, 500 MB). Observed (GCC
  build): `<image/>` estimated 70 MB, taken 480 MB (48.1 bytes for each byte of XML), `<text/>`
  330 MB (33.0), `<page/>` 365 MB (36.6), asked 0 times each; strokes of one point 30 MB (3.0,
  passes); `Totals: 3 passed, 3 failed`.
- **Why it happens**: `inline constexpr qint64 XmlFactor = 7;` and
  `return XmlFactor * xml + other;` count bytes of XML only. The reader makes an element for
  every tag, also for one that holds nothing: `newImage.fromXml(reader); ...
  loaded.back().appendElement(newImage.clone());` for an `<image>` without `src` and without
  data, the same for a `<text>` with no text, and a `Page` for every `<page/>`.
- **Suggested fix**: count what is made, not only what is read. While reading, add a fixed cost
  for each page and each element to the size the `SizeLimit::Gate` decides by (the measured
  sizes: about 250 bytes a page, 230 a text, 390 a picture), so that the question and the stop
  come when the real need passes them; the gate is already asked as sizes become known. And do
  not keep elements that hold nothing: a picture with no pixels and a text with no characters
  should not become elements at all (see "Design notes" and F-020, F-052). Pages cannot be
  dropped, so the count is needed in any case. Other option: a larger factor for everybody (50)
  would ask honest users about documents of 150 MB of XML, which is too early.
- **Test to add**: `tst_fileformat`: for a document of 10 MB of `<image/>`, of `<text/>` and of
  `<page/>`, `progress.measured->needed()` is at least what the document takes (the evidence
  test, with `mallinfo2` where there is glibc); and with the machine set to 1 GiB the open is
  stopped for size.
- **Related**: ADR 0036, F-006 (a page of any size), F-021 (pixels are not counted), F-019,
  F-020, F-052, F-061 (Cancel between pages only), ADR 0031 (pictures with no pixels are kept
  until the next save). A separate defect from F-021 and F-006, of the same class: memory that
  ADR 0036's estimate does not count. There it is pixels (pictures, page buffers), here the
  model's own objects, and the fix is in another place (a cost for each element and page in the
  gate, where F-021 needs the pictures' pixel sizes and F-006 a bound on page sizes). The three
  should be fixed with one idea of what the gate counts.
- **Format impact**: no
- **Verification**: re-ran the evidence with the GCC build, no sanitizer: the same numbers
  (`<image/>` 480 MB taken for 70 MB estimated, 48.1 bytes for each byte of XML; `<text/>` 330 MB;
  `<page/>` 365 MB; asked 0 times; strokes of one point 30 MB), `3 passed, 3 failed`. Read
  `sizelimit.h`/`.cpp` (the stop is `7 * xml + other > memory / 2`, the question `xml + other >
  1 GiB`), the reader (an element is made for every `<image>` and `<text>` tag, whatever it
  holds) and ADR 0036 (the estimate is given as what the document needs, and the stop as what
  holds a zip bomb back). The gigabyte figures follow from the measured factor and were not run.
  Severity kept: resource exhaustion from hostile input, as F-021.

### F-066 · medium · Untrusted input · An older file's picture that this build cannot decode is dropped without a word, and Save writes the file without it

- **Where**: `src/core/model/image.cpp:54` (`Image::fromXml` does not look at what `loadFromData` returns), `src/core/model/document.cpp:440-443` (the picture is kept as an element with no pixels), `document.cpp:765-770` (left out when saving, with a log line only), `src/app/ui/mainwindow.cpp:1162-1178` (Save writes `<name>.qink`: over an older `.qink`, beside a `.moj`)
- **Status**: proven (test)
- **What is wrong**: files written before docversion 6 (every `.moj`, and every `.qink` from
  before the ZIP container of ADR 0031, December 2026) hold their pictures inline as base64. If such a
  picture does not decode in this build, the document opens all the same, the picture is not
  there, nothing tells the user, and the next Save writes the file without the picture's bytes.
  For a picture in a ZIP entry the same situation refuses the file, and ADR 0031 gives the
  reason: "Opening a file without a picture it lacks: the next save would lose it for good."
- **How it fails**: an older `.qink` with a sound PNG of 8200 x 8200 pixels inline (an A3 sheet
  scanned at 600 dpi is larger): Qt 6's reader refuses any picture that needs more than 256 MB
  (F-016), Qt 5, which MrWriter was built with, had no such limit, and `QT_IMAGEIO_MAXALLOC`
  moves it. File > Open shows the page with its ink and without the picture; no message, an
  empty status bar. File > Save writes the file again: 493
  bytes where the picture's 216 KB were. The picture is gone for good. The same happens to a
  picture whose data is damaged (a PNG cut to 70%: a JPEG cut short in a ZIP entry is shown as
  far as it decodes and its bytes are written back; this one is dropped whole), and would
  happen to an inline picture in a format this build has no plugin for. Opened from a `.moj`,
  Save writes `<name>.qink` beside it, so the `.moj` keeps the picture; but nothing tells the
  user that the new file lacks it, and the `.moj` is what one deletes after converting.
- **Evidence**: `review/evidence/F-066/` (`tst_f066_inline_picture_lost.cpp`, links `QInkCore`;
  `tst_f066_window_says_nothing.cpp`, links `QInkApp`; `observed.log`). Add
  `qink_add_test(tst_f066_inline_picture_lost QInkCore)` and
  `qink_add_test(tst_f066_window_says_nothing QInkApp)` to `tests/CMakeLists.txt`, copy the files
  into `tests/`, build, run both on the offscreen platform (a few seconds; 270 MB for a moment).
  Observed (GCC build): `picture of 216428 bytes in a file of 288840: opened with 1 stroke(s),
  1 picture(s), 0 with pixels; saved over the file: 493 bytes, 0 of them picture; opened again:
  0 picture(s)`, the same for the cut PNG, `Totals: 5 passed, 2 failed`; in the window: `message
  boxes shown: 0; status bar after opening: ""; file after Save: 493 bytes, 0 of them picture`,
  `Totals: 2 passed, 1 failed`. The controls pass: a ZIP entry that does not decode is refused
  and the file unchanged; a JPEG entry cut short is opened and written back byte for byte.
- **Why it happens**: `Image::fromXml` is
  `loadFromData(QByteArray::fromBase64(elementText.toUtf8())); readPlacement(attributes);` and
  `readPagePart` appends the element whatever came of it (`newImage.fromXml(reader); ...
  appendElement(newImage.clone());`). The bytes that did not decode are not kept (`m_data` is set
  only after a successful decode), so `entryName()` is empty and `toQInkXml` does
  `qCWarning(lcDocument) << "A picture with no pixels is left out"; continue;`. `loadQInk` has no
  way to report a loss, as `loadXopp` has (`XoppLosses`).
  ADR 0031 states this behaviour for one case: "A picture with no pixels, as an
  older file with broken base64 opens with, is left out when saving." What it weighed is data
  that was never a picture. It did not weigh a picture that is sound, or mostly sound, and that
  only this build cannot decode (the size limit of F-016, a missing plugin, a damaged tail); for
  those the ADR's own reason for refusing a named picture applies word for word. And also for
  broken data the user is told nothing, though the picture was on the page when the file was
  written.
- **Suggested fix**: at the least, tell the user when a document opens with pictures that could
  not be read (how many, on which pages), before anything can be saved over the file; `loadQInk`
  needs a list of losses for that, as the Xournal++ import has. To lose nothing: keep the bytes
  that did not decode with the element, show a placeholder in the picture's place, and write the
  bytes back on Save; the reader then has to accept an entry it cannot decode as such a
  placeholder instead of refusing the file (the merged design note "Refusing a whole file for
  one bad element" asks for the same, and F-016's fix needs it). The plain option, refusing the
  older file as a named picture is refused, loses nothing either but locks the whole notebook for
  one picture. An `<image>` with no data at all can be dropped as today (F-065 asks for that).
- **Test to add**: the evidence tests: `tst_fileformat` (an older document whose inline picture
  does not decode either reports the loss or still holds the picture's bytes after `saveQInk`),
  `tst_commands` (the window says so when it opens such a file).
- **Related**: (found by verifier) ADR 0031; F-016 (its verification already noted that an
  inline picture past the size limit "is silently dropped", without an ID, a test or the Save
  step; F-016 itself is the refusal of a file QInk wrote); F-017 (which decoders a build has);
  F-020 (a dropped file that is not a picture adds an empty picture); F-065 (empty pictures as
  elements); CLAUDE.md section 6 rule 4 (older `.qink` and `.moj` keep opening). The main session
  may prefer to merge this into F-016's fix group; it is a separate failure (silent loss, not a
  refusal) on a separate path (inline, not entries).
- **Format impact**: no for telling the user or refusing; yes, small, if bytes that do not decode
  are written back as entries (1.0's reader must then accept such an entry, which it refuses
  today).
- **Verification**: found and proven by the verifier (v02f); nobody else has checked it. The
  fuzzers' "element count 3 -> 2" inputs led here: the reviewer explained them by ADR 0031 and
  proposed a design note.

### F-048 · low · Untrusted input · Export Xournal++ draws a squeezed, turned picture with hundreds of times its own pixels, up to gigabytes

- **Where**: `src/core/formats/xopp.cpp:686` (`drawingOf`), used at `xopp.cpp:737` (`writeImage`)
- **Status**: proven (test)
- **What is wrong**: for a picture that is not upright, the export draws it into a new image
  whose pixel count is `area of its box on the page / |determinant of its matrix|`. For a picture
  that is squeezed in one direction and turned, that is far more than the picture has, without
  any bound. The size is also converted to `int` unchecked.
- **How it fails**: put a picture on a page, pull one handle of its selection until it is a
  narrow strip (the select tool scales width and height separately, `selecttool.cpp:346-370`),
  turn it, and choose Export Xournal++. A 100 x 100 pixel picture as a 1600:1 strip turned 45
  degrees is written as 2831 x 2831 pixels (801 times its pixels). A phone photo of 4000 x 3000
  pixels shown as a strip of 400 x 10 points at 45 degrees asks for 15,880 x 15,880 pixels: 1.0 GB
  for the image before PNG and base64, on the thread that exports. From a crafted `.qink` the
  `matrix` is free: a 100 x 100 picture with stretch 300 asks for 21,214 x 21,214 pixels (1.8 GB),
  with stretch 1000 for 20 GB, which `QImage` refuses: the picture is then written with no data
  and is missing from the export without a word, or the program is killed for memory. With a
  matrix whose determinant is 0, `nan` or `inf` (F-018) the size is `inf` or `nan` and `qCeil`
  converts it to `int`, which is undefined behaviour (UBSan: `xopp.cpp:691 ... -nan is outside the
  range of representable values of type 'int'`; this is how the fuzzer found the place).
- **Evidence**: `review/evidence/F-048/` (`tst_f048_xopp_export_pixels.cpp`, `observed.log`; for
  the conversion `tst_f048_flat_matrix.cpp`, `flat_matrix.qink` of 231 bytes and
  `observed-flat.log`: UBSan `inf is outside the range of representable values of type 'int'`,
  then `QPainter::begin: Paint device returned engine == 0`, and the picture is not in the
  export, which reports no loss).
  Add `qink_add_test(tst_f048_xopp_export_pixels QInkCore)` to `tests/CMakeLists.txt`, copy the
  file into `tests/`, build, run `QT_QPA_PLATFORM=offscreen build/bin/tst_f048_xopp_export_pixels`.
  Observed (ASan build): upright-turned 142 x 142 (2 times) and 4:1 strip 177 x 177 (3 times)
  pass; 100:1 strip 715 x 715 (51 times), 1600:1 strip 2831 x 2831 (801 times, 248 ms) and 1600:1
  strip turned 5 degrees 3985 x 352 (140 times) fail; `Totals: 4 passed, 3 failed`. The gigabyte
  cases are computed from the same formula, not run.
- **Why it happens**: `drawingOf` wants "at least as many pixels per point as it has" and takes
  one number for both directions:
  `const qreal pixelsPerPoint = 1.0 / std::sqrt(std::abs(transform.determinant()));`
  `const QSize size(qCeil(box.width() * pixelsPerPoint), qCeil(box.height() * pixelsPerPoint));`
  The determinant of a squeezed picture stays the same while its turned box grows with the long
  side in both directions, so the drawing grows with the square of the stretch. `writeImage` then
  does `picture = QImage(drawing.size, QImage::Format_ARGB32_Premultiplied)` and paints into it
  without asking whether the image exists.
- **Suggested fix**: bound the drawing: never more pixels than a small multiple of the picture's
  own (the box of a turned square needs 2 times), and never more than an absolute number in step
  with F-021's limit; scale both directions down together when the bound is reached. Check
  `QImage::isNull()` after the allocation and report the picture as not exported (the import side
  already has a list of losses). Reject or clamp non-finite sizes before `qCeil`. Other option:
  take the scale per direction from the matrix (the lengths of its two column vectors) instead of
  from the determinant; that fixes the squeezed case exactly but still needs the bound for files.
- **Test to add**: `tst_xopp`: export a 100 x 100 picture as a 100:1 strip turned 45 degrees and
  check the written picture has at most 4 times 10,000 pixels (fails now with 511,225); export one
  with `matrix` determinant 0 and check the export succeeds and UBSan stays quiet.
- **Related**: F-018 (numbers not checked), F-021 (no limit counts pixels), F-006, ADR 0036
  (size limits), ADR 0031. What is F-018's and what is this finding's: the conversion of `inf`
  or `nan` to `int` at `xopp.cpp:691` for a matrix that is not finite or has determinant 0 is
  F-018's defect at one more line, and F-018 as merged already names it ("exporting a picture
  with a matrix of no area to `.xopp` reports the same in `qmath.h:39`"); it is fixed there, by
  not letting such numbers in. This finding is the rest and stands with correct, finite
  numbers, also ones the select tool makes: the pixel count taken from the determinant, no
  bound on it, and no check that the image exists, so that the picture can go missing from the
  export with no loss reported. Not merged.
- **Format impact**: no
- **Verification**: re-ran both tests in the ASan+UBSan build: the same sizes (715 x 715 for
  the 100:1 strip, 2831 x 2831 and 3985 x 352 for 1600:1), `4 passed, 3 failed`; the flat matrix
  gives `qmath.h:39:16: runtime error: inf is outside the range of representable values of type
  'int'`, `QPainter::begin: Paint device returned engine == 0`, no picture in the export and no
  loss reported. Read `drawingOf` and `writeImage` (no bound, no `isNull()` check) and
  `selecttool.cpp:356-366`: one drag may scale a direction down to just above 0.01 and drags add
  up, so a 100:1 strip is one gesture; for a 12-megapixel photo turned 45 degrees that is 51
  times its pixels, 2.4 GB (computed). Severity kept at low: it takes a picture squeezed on
  purpose and turned, or a crafted file followed by Export Xournal++. The gigabyte cases were
  not run.

### F-049 · low · Untrusted input · The same document is read differently on threads than on one thread: other text size, or refused

- **Where**: `src/core/model/document.cpp:592` (also `document.cpp:500`, `document.cpp:482`, `document.cpp:518-525`)
- **Status**: proven (test)
- **What is wrong**: ADR 0039 promises that reading in pieces on threads changes nothing: "every
  file QInk opened before opens to the same pages, and one it refused is refused". Two inputs
  break that. Which way a file is read depends on its size and on the machine (pieces only above
  the piece size and with threads on), so the same content can open differently as the document
  grows, or on another machine.
- **How it fails**: (1) A document whose page holds an element named `QInk` or `MrWriter` (as a
  future version or another program might write, or a crafted file) with a text after it: read on
  one thread, the inner element sets the document version again (to 0 if it has no `docversion`),
  and the text after it is scaled by 96/72 as a pre-version-3 text: 16 pt. Read in pieces, the
  version comes from the root only: 12 pt. The proof needs no test hook: the same XML with a
  4.5 MB stroke before the text gives 12 pt, without it 16 pt. The same root cause makes "this
  file is from a newer version" differ. (2) A document with an element `<x:pdf ...>` (a `pdf`
  element with a namespace prefix): read on one thread it opens; read in pieces it is refused.
- **Evidence**: `review/evidence/F-049/` (`tst_f049_threads_read_differently.cpp`,
  `nested_root.xml`, `prefixed_pdf.xml`, `observed.log`). Add
  `qink_add_test(tst_f049_threads_read_differently QInkCore)` to `tests/CMakeLists.txt`, copy the
  file into `tests/`, build, run on the offscreen platform. Observed (ASan build):
  `anElementNamedAsTheRootInsideAPage` fails (16 on one thread, 12 in pieces),
  `theSameDocumentSmallAndLarge` fails with no test hook (16 small, 12 large),
  `aPrefixedPdfElement` fails (one thread true, pieces false); `Totals: 2 passed, 3 failed`. The
  harness says the same: `fuzz_docxml nested_root.xml` prints `PROPERTY BROKEN [threads-differ]`,
  `fuzz_docxml prefixed_pdf.xml` prints `PROPERTY BROKEN [threads-accept]: one thread 1, pieces 0`.
  Both inputs were written by hand after reading the two readers; twenty minutes of `fuzz_docxml`
  (3.8 million executions) did not find them.
- **Why it happens**: the one-thread reader looks for the root at any depth:
  `if (isStart(reader, u"QInk") || isStart(reader, u"MrWriter")) { ... reading.docVersion = attributes.value("docversion").toInt();`
  (`document.cpp:592`), while `readOnThreads` takes `docversion` from the first element of the
  head (`document.cpp:518-525`) and a piece's reader skips such elements. For the PDF,
  `readOnThreads` decides by a byte search, `xml.contains("<pdf")` (`document.cpp:500`), but a
  piece's reader refuses by parsed local name, `isStart(reader, u"pdf")` (`document.cpp:482`),
  which also matches `<x:pdf`. The byte search misses the prefixed form, the pieces are started
  and one of them refuses the document; the one-thread reader (`document.cpp:608`) reads the same
  element as a PDF written in the XML and goes on.
- **Suggested fix**: one definition for both paths. Take the root's attributes only from the
  document element (depth 1) in the one-thread reader, as the head reader does. Decide "has a PDF
  in the XML" by the same test in both readers: either let a piece that meets a `pdf` element
  fall back to one thread for the whole document instead of refusing it, or compare qualified
  names in both. Keep the differential check (`fuzz_docxml`) as a test.
- **Test to add**: `tst_fileformat`: the two crafted documents read with
  `ReadThreads::setPieceBytes(1)` and with `ReadThreads::setEnabled(false)` must give the same
  result and the same `PageSummary` (fails now for both).
- **Related**: ADR 0039, F-026 (`docversion` missing or not a number is taken for 0), F-024
  (the reader acts on elements by local name, at any depth and in any namespace: the same
  root cause seen from another side. Reading a tree, as F-024 asks, removes both differences in
  the one-thread reader; this finding adds that the two readers must then decide by the same
  test, and should be fixed with F-024). A separate finding: F-024 is about what 1.0 does with
  a later version's elements, this one about ADR 0039's promise.
- **Format impact**: no
- **Verification**: re-ran the evidence (GCC build): 16 against 12 points on one thread and in
  pieces, 16 against 12 for the same content small and large with no test hook, the prefixed
  `pdf` read on one thread and refused in pieces; `2 passed, 3 failed`. Read both readers at the
  lines named and ADR 0039 ("What is read must not change: every file QInk opened before opens
  to the same pages, and one it refused is refused"). No file QInk writes can meet either
  difference: it writes no element named `QInk` or `MrWriter` below the root and no prefixed
  element at all, and neither did MrWriter; only a hand-made file or one from another program
  can. Severity kept at low for that reason.


## Format freeze candidates

None new from fuzzing. Two observations for area 14, both already touched by its findings:

- An `<image>` without a `src` attribute in a version 6 file is read as a picture written inline
  (the pre-ZIP form). A mutated attribute name (`srC=`) therefore does not refuse the file as a
  missing named picture does; it becomes a picture with no pixels (see "Design notes"). After 1.0
  a stricter reading of version 6 files can no longer be introduced without refusing files 1.0
  accepted.
- Numbers are written with 6 significant digits (`NumberText::write(..., 6)`, as
  `QString::number` did). On a very large page (F-006 allows any size) positions beyond 10,000 pt
  are kept to 0.1 pt only, beyond 100,000 pt to 1 pt. That the fast writer gives exactly the text
  `QString::number(value, 'g', precision)` gives was checked on 93 million values, with no
  difference (`fuzz_numbertext` and a sweep, see "Not covered").

## Design notes

- **A picture that does not decode is dropped at the next save, silently (ADR 0031).** The
  round-trip harnesses kept reporting "3 elements opened, 2 after saving" until the case was
  filtered. Each such input had one `<image>` whose data did not decode (inline base64 that is
  not a picture, reached through an `<image>` without `src`). The picture is kept in the page
  with no pixels, shows nothing, and `toQInkXml` leaves it out: "A picture with no pixels ... is
  left out when saving". The same ADR refuses a file whose *named* picture is missing, with the
  reason "the next save would lose it for good". The two cases lose the same thing; only one is
  refused. Proposal: treat an inline picture that does not decode like a missing named one
  (refuse, or keep its bytes and write them back unchanged), and at least tell the user. Not
  filed as a finding because the ADR states the behaviour. Related: F-020 (a dropped file that is
  not a picture adds an empty picture).
- **Property checks belong in the test suite.** The differential check "one thread and pieces
  read alike" and the round trip "what is saved opens to the same pages and saves to the same
  bytes" are cheap to state and found F-005, F-013/F-028 and the ADR 0031 case within seconds
  each. A `tst_fileformat` case that runs them over `tests/data/` and the seed documents would
  have caught all three before a release.

## Notes for other areas

- Area 1 / 14: `fuzz_roundtrip_xoj` reproduces F-005 within a second from the plain seeds (98
  failing inputs in under five minutes, all the same cause): any `.xoj` stroke with a `width`
  list shorter or longer than its points. After F-005 is fixed, running the three round-trip
  harnesses again without the filter in `fuzz_roundtrip.cpp` is a quick regression check.
- Area 4 (F-039): `fuzz_render` reaches `strokeoutline.cpp:57` (`addArc`, `inf` to `int`) from a
  `.qink` with a huge stroke width through `PdfExport::notesOf` and the page painter, not only
  from the model. Three inputs, all the same place.
- Area 14 (F-024): entries of the archive that `document.xml` does not name are not written
  back. A `.qink` with 4,800 entries nothing uses (1.5 MB) is saved again as 841 bytes. What a
  later version stores in an entry of its own is lost by a 1.0 save, without a word.
- Area 3: the harnesses run `ReadThreads` with pieces of one page in a process that also runs
  libFuzzer's fork server; no data race check was done here (no TSan build of the harnesses).

## Not covered

### Fuzzing statistics (for `tools.md`)

Tools: Clang 18.1 with libFuzzer, AddressSanitizer and UndefinedBehaviorSanitizer; `QInkCore`
built a second time in `build-fuzz` with
`-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer -O1 -g`, `Debug` (so
`Q_ASSERT` is on); Qt 6.8.3, poppler 26.11.0, qpdf 12.4.3 and libzip 1.11.4 as installed, not
instrumented. Harness sources, the seed generator, the build file and the run script:
`review/evidence/fuzz-harnesses/` (its `README.md` says how to build and run from a clean
checkout, and what each harness checks beyond crashes).

Every run used this command line, as an unprivileged user on the offscreen platform, two
harnesses at a time, `nice -n 19`:

```
QINK_FUZZ_KNOWN=differs-pattern ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:symbolize=1 \
UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 \
fuzz_<name> <corpus folder> -max_total_time=<seconds> -timeout=25 -rss_limit_mb=3072 -malloc_limit_mb=2048 \
  -max_len=65536 -fork=1 -ignore_crashes=1 -ignore_ooms=1 -ignore_timeouts=1 \
  -artifact_prefix=<crash folder>/ -print_final_stats=1
```

with `-max_len=262144` for `pdf`, `131072` for `image`, `16384` for `recovery_json`, `4096` for
`background` and `64` for `numbertext`. The first runs (started by the main session, 600 s each)
had no `QINK_FUZZ_KNOWN` and no filters in the harnesses, which is why they kept the known
failures; the later runs had both. Corpora started from the seeds `make_seeds` writes (documents
with every kind of element, the project's `tests/data`, PDFs from `tests/pdffixtures`, photos
with EXIF turns).

<!-- statistics table: written by the run script -->
| Harness | Reaches | Runs | Time | Executions | Coverage at the end (`cov:` / `ft:`) | Corpus | Failing inputs kept: what they were |
|---|---|---|---|---|---|---|---|
| `fuzz_qink_open` | `Document::loadQInk`, raw bytes | 1 | 603 s | 952,494 | 6772 / 8183 | 248 | 0 |
| `fuzz_qink_wrapped` | `Document::loadQInk`, wrapped into a real ZIP | 2 | 1209 s | 916,938 | 14361 / 12840 | 517 | 0 |
| `fuzz_docxml` | `Document::fromQInkXml`, one thread against pieces | 2 | 1207 s | 3,821,172 | 13360 / 14381 | 608 | 0 |
| `fuzz_xopp` | `QInkDoc::loadXopp`, one thread against pieces | 2 | 1213 s | 1,673,303 | 13729 / 11801 | 549 | 0 |
| `fuzz_xoj` | `Document::loadXOJ` | 2 | 868 s | 3,047,238 | 4869 / 4282 | 195 | 0 |
| `fuzz_xmlpieces` | `XmlPieces::cut`, `XmlPieces::document` | 1 | 408 s | 6,435,836 | 631 / 1251 | 141 | 0 |
| `fuzz_gzip` | `gzipDecompress`, `readXmlCounted`, `gzipCompress` | 2 | 1039 s | 3,385,445 | 358 / 263 | 23 | 0 |
| `fuzz_clipboard` | `Clipboard::elements`, `Clipboard::page`, copy again | 2 | 1202 s | 4,379,427 | 15082 / 15202 | 650 | 1. 1: an inline picture that does not decode is not copied again (ADR 0031, see "Design notes") |
| `fuzz_image` | `Image::loadDropped`, `Image::loadFromData` | 1 | 643 s | 8,886,218 | 574 / 382 | 36 | 0 |
| `fuzz_pdf` | `Pdf::open`, `Pdf::Reader::render` | 1 | 604 s | 165,976 | 674 / 509 | 63 | 0 |
| `fuzz_recovery_json` | `Recovery::Info::fromJson` / `toJson` | 1 | 301 s | 39,958,271 | 375 / 275 | 14 | 0 |
| `fuzz_background` | `PageBackground::fromXournal`, `paint` | 1 | 503 s | 1,676,468 | 2239 / 2800 | 167 | 0 |
| `fuzz_numbertext` | `NumberText::write` against `QString::number` | 1 | 301 s | 42,508,315 | 133 / 259 | 44 | 0 |
| `fuzz_roundtrip_qink` | open `.qink`, save, open, save, export `.xopp`, import | 2 | 1516 s | 1,430,850 | 28177 / 24678 | 640 | 14. 7: UBSan at `xopp.cpp:691`, `nan`/`inf` to `int` (F-018; followed up as F-048). 7: `differs-count`, a picture that does not decode is left out when saving (ADR 0031) |
| `fuzz_roundtrip_xoj` | the same after `loadXOJ` | 2 | 917 s | 2,583,883 | 12951 / 11621 | 376 | 98. 98: `reopen-fails`, a stroke with other pressures than points (F-005) |
| `fuzz_roundtrip_xopp` | the same after `loadXopp` | 2 | 1329 s | 2,352,222 | 25101 / 22284 | 574 | 47. 47: `differs-pattern`, a custom dash saved as a solid line (F-013, F-028) |
| `fuzz_render` | open `.qink`, paint the page, thumbnail, `Clipboard::pageData`, `PdfExport::notesOf` | 2 | 1553 s | 802,956 | 24026 / 20271 | 1148 | 3. 3: UBSan at `strokeoutline.cpp:57`, `inf` to `int` (F-018, F-039) |

Together: 124,977,012 executions in 257 minutes of fuzzing time (two harnesses at a time).
<!-- end of the statistics table -->

No run ended in an out-of-memory or a timeout (`oom/timeout/crash` shows 0/0 in every log). The
`cov:` and `ft:` numbers are what libFuzzer printed at the end of each harness's last run (edges
and features of the instrumented code, `QInkCore` and the harness); they show that every harness
went well past its seeds, they are not line coverage, and the numbers of two harnesses cannot be
compared. The second runs (03:23 to 04:33 UTC on 2026-12-19, with the known causes skipped) kept
no failing input in any harness. The first run of `fuzz_roundtrip_xoj` ended with its driver
after 283 s (780,080 executions; counted in the table).

### What the failing inputs were

Every kept input was run again against harnesses that skip the causes already written up; none
fails any more (161 of 161 from the first runs: 98 `roundtrip_xoj`, 47 `roundtrip_xopp`, 14
`roundtrip_qink`, 1 `clipboard`, and the 3 of `render`). By group:

- `roundtrip_xoj`, 98 inputs, `PROPERTY BROKEN [reopen-fails]`: a `.xoj` stroke whose `width`
  list gives other pressures than it has points is imported, saved, and the saved `.qink` is
  refused. This is **F-005**.
- `roundtrip_xopp`, 47 inputs, `[differs-pattern]`: a stroke with a custom dash pattern is saved
  as a solid line. This is **F-013 / F-028**.
- `roundtrip_qink`, 7 inputs, UBSan `-nan (or inf) is outside the range of representable values
  of type 'int'` at `src/core/formats/xopp.cpp:691` (`drawingOf`, through `qCeil`): a picture
  whose `matrix` is not finite or has determinant 0, exported to `.xopp`. The unchecked numbers
  are **F-018**; the place is a new one for that finding, and what the same lines do with finite
  numbers is **F-048**.
- `roundtrip_qink`, 7 inputs, `[differs-count]` (3 elements become 2, 2 become 1, 1 becomes 0),
  and `clipboard`, 1 input, `[clipboard-roundtrip]`: each input has one `<image>` whose
  attribute `src` was mutated away (`srC=`, `{rc=`), so that it is read as a picture written
  inline, with no data. A picture that does not decode is kept with no pixels and left out when
  saving or copying. ADR 0031 states this for one case ("A picture with no pixels, as an older
  file with broken base64 opens with, is left out when saving"), and for these inputs, where
  there was never a picture, nothing is lost. The same path loses a real picture of an older
  file without a word: that is **F-066**, found by the verifier from these inputs.
- `render`, 3 inputs, UBSan `inf is outside the range of representable values of type 'int'` at
  `src/core/model/strokeoutline.cpp:57` (`addArc`): a stroke with a huge width. This is
  **F-039**, reached from a file (F-018).

**Checked again by the verifier (v02f).** All 162 kept inputs of the four round-trip and render
folders were replayed in the ASan+UBSan build through a driver with no filter and no stop at a
broken property (load, draw the first pages as `fuzz_render` does, `PdfExport::notesOf`, save,
open again, Export Xournal++, import again; only F-048's drawings past 16 megapixels and pages
past 20,000 points were left out, for memory). The groups are as stated: `roundtrip_xoj` 98 of 98
are refused when opened again and all 98 hold a stroke with other pressures than points (5 also
a stroke with no points); `roundtrip_xopp` 47 of 47 differ in a line pattern only;
`roundtrip_qink` 7 lose a picture with no pixels and 7 reach the conversion of `drawingOf`;
`render` 3 reach `strokeoutline.cpp:57`. **No AddressSanitizer report in any of them**, also not
after the first failure of each input, and none in the reviewer's run logs; the folders of the
second runs are empty. The `clipboard` input was read, not replayed: three inline pictures, one
of which does not decode.

One correction to "none fails any more": the filters in `fuzz_roundtrip.cpp` leave an input at
once (`return 0`) when its document holds a stroke with other pressures than points or a picture
with no pixels. In the second runs such documents were therefore never saved, exported or opened
again, and `fuzz_render` reads `.qink` only, whose reader refuses such strokes. So a document as
the `.xoj` import lets it in (F-005) was never drawn or exported by a fuzzer; the replay above
did that for the 98 kept inputs and found nothing, which is a sample, not a search (see "What
fuzzing here cannot show").

Beside the fuzzers, four checks by program (sources in the scratch folder, not kept, each a few
dozen lines):

- `NumberText::write` against `QString::number(value, 'g', precision)` on 50.7 million chosen
  values (around half-way cases, whole digit strings and powers of ten for every precision 1 to
  10 and every decade from 1e-7 to 1e16, coordinates k/8, k/10, k/3 up to 100,000, and 12
  million doubles spread evenly over the exponents): 0 differences. With the 42.5 million of
  `fuzz_numbertext`, the fast writer of coordinates is the best checked code of this part.
- 29 hand-written documents with the things `XmlPieces::cut` must not be fooled by (comments
  and CDATA holding page tags, entities, processing instructions, other encodings, a byte order
  mark, prefixed pages, content between and after pages, unclosed and doubled roots, odd
  `docversion` values) through `fuzz_docxml`: all read alike on one thread and in pieces. Most of
  them are sent to one thread by the cut itself, which gives up on any comment, CDATA, DOCTYPE or
  processing instruction. The two inputs of F-049 are the ones that do differ.
- Opening time at n and 2n for nine shapes of document (empty pages, strokes on a page, points
  of a stroke, texts on a page, lines of a text, character references, nested unknown elements,
  attributes of an element, namespaces of the root), on one thread and in pieces: all double with
  the size (factor 1.9 to 2.8; 400,000 strokes in 2.6 s, 4 million points in 1.5 s) but the last
  two, which are **F-061**. Archives with 4,800 picture entries, with one picture used 100,000
  times and with 4,800 entries nothing uses open in 86 ms, 497 ms and 21 ms, all in step with
  their size (`Container::MaxEntries` is 10,000).
- Memory taken for each byte of XML, for seven dense shapes (10 MB of XML each): strokes of one
  point 3.0, the points of one long stroke 4.0, `<page width height/>` 9.2, and three shapes far
  above ADR 0036's 7, which are **F-065**.

### What fuzzing here cannot show

- **poppler, qpdf, libzip, zlib and Qt are not instrumented** (the installed libraries were
  used). The fuzzer gets no coverage feedback inside them, so it cannot learn their formats:
  `fuzz_pdf` and `fuzz_image` in particular stayed at the surface (`fuzz_image`: 574 edges, all in
  `Image`; 8.9 million executions that mostly die in Qt's format detection). A memory error
  inside poppler, qpdf, Qt's image plugins, `QXmlStreamReader` or Qt's raster engine would be
  seen only if it crossed into instrumented code or tripped ASan's interceptors. Fuzzing those
  libraries is their projects' work (poppler and qpdf are on OSS-Fuzz); what matters for QInk is
  which of them a file can reach, which is F-017's and F-040's subject.
- **`QInkApp` was not fuzzed**: no canvas, no page buffers, no main window. `fuzz_render` copies
  what `PageRenderer::draw` and the Pages tab do with a page, with whole-page buffers only up to
  4 megapixels and with the known huge-number cases filtered out, so the allocation failures of
  F-006 and F-021 are out of its sight by design.
- **Export PDF was fuzzed only as far as `PdfExport::notesOf`.** `PdfExport::write` over a fuzzed
  PDF (qpdf rewriting a hostile file) was not run. `pdfexport.cpp` was not read by me (a02 read
  it).
- **Recovery**: only the description (`Recovery::Info::fromJson`). Locks, leftovers and
  `recoverywriter` were not fuzzed or read.
- **Leaks**: `detect_leaks=0` in every run (fork mode with a `QGuiApplication` kept for the
  process reports Qt's own globals). A leak per opened file would not have been seen.
- **Documents the `.qink` reader refuses but the `.xoj` import lets in** (strokes with other
  pressures than points, or with no points: F-005) were not drawn, saved twice or exported under
  a fuzzer: `fuzz_xoj` only imports, `fuzz_render` reads `.qink` only, and the round-trip
  harnesses leave such a document at once in the filtered runs. The verifier replayed the 98
  kept inputs through drawing, PDF notes and export with ASan and UBSan quiet; a `fuzz_render`
  that also takes `.xoj` and `.xopp` input would search it. Likewise pictures with no pixels.
- **No dictionary and no custom mutator** were used: the XML harnesses rely on the seeds for
  element and attribute names. A dictionary of QInk's and Xournal++'s names would reach rare
  attributes faster.
- **Time**: each harness ran for 5 to 26 minutes in total on at most two cores (the machine was
  shared, and the work was cut off three times by a usage limit). That is enough to say "no shallow
  crash"; it is not a soak. The harnesses are kept in `review/evidence/fuzz-harnesses/` so that a
  longer run (hours per harness, with a dictionary) can be made before the release.
- **Timeouts and out-of-memory**: the limits were 25 s per input, 3 GB resident and 2 GB per
  allocation, with inputs of at most 64 KiB (PDF 256 KiB). The fuzzers therefore cannot find a
  file that is slow or large only when it is megabytes long. The probes above looked at nine
  shapes for time and seven for memory and found F-061 and F-065; that is a sample chosen by
  hand, not a search. The `.xopp` and `.xoj` readers make the same objects as the `.qink` reader;
  their memory for each byte of XML was not measured.
- The fuzzers' inputs for the known failures are not kept as evidence: each is a duplicate of a
  finding that has its own proof. For F-048 the smallest input of the fuzzer's case is kept
  (`review/evidence/F-048/flat_matrix.qink`, 231 bytes, written by hand; the fuzzer's own were 2
  to 3 KB). The corpora (about 6,000 files) stay in the scratch folder and are not part of the
  review branch; `make_seeds` makes the starting inputs again.
