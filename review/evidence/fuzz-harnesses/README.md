# libFuzzer harnesses for QInk's readers of untrusted data

Written for the review of commit `263abef932ac753fbeb21389aef1dc2c8160c7e4` (area 2, helper
a02fuzz). Nothing here changes the project: the harnesses link the project's own `QInkCore`
library, built a second time with coverage and sanitizer instrumentation in its own build folder.
What they found is in `review/areas/02-untrusted-input-fuzzing.md`. No corpus is kept here; the
seed generator makes the starting inputs again.

## Build

Needs Clang with libFuzzer (Clang 18 was used) and the project's usual dependencies (Qt 6.8,
poppler-qt6, qpdf, libzip, zlib) where CMake finds them.

```sh
# 1. QInkCore with coverage, AddressSanitizer and UBSan, in a folder of its own
SAN="-fsanitize=fuzzer-no-link,address,undefined -fno-omit-frame-pointer -O1 -g"
CC=clang CXX=clang++ cmake -S . -B build-fuzz -G Ninja -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=OFF \
  -DCMAKE_C_FLAGS="$SAN" -DCMAKE_CXX_FLAGS="$SAN" -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined"
cmake --build build-fuzz --target QInkCore

# 2. the harnesses and the seed generator, outside the checkout
CC=clang CXX=clang++ cmake -S review/evidence/fuzz-harnesses -B /tmp/qink-fuzz -G Ninja \
  -DCMAKE_BUILD_TYPE=Debug -DQINK_SRC=$PWD -DQINK_FUZZ_BUILD=$PWD/build-fuzz
cmake --build /tmp/qink-fuzz

# 3. seed inputs (offscreen platform; writes about 90 small files in 11 folders)
QT_QPA_PLATFORM=offscreen /tmp/qink-fuzz/bin/make_seeds /tmp/qink-fuzz/seeds
```

`Debug` keeps `Q_ASSERT` active. Qt, poppler, qpdf, libzip and zlib are used as installed, not
instrumented: the fuzzer gets no coverage feedback from inside them and ASan sees only what
crosses into instrumented code.

## Run

One harness, by hand (the options used in the review):

```sh
mkdir -p /tmp/qink-fuzz/corpus/docxml /tmp/qink-fuzz/crashes/docxml
cp /tmp/qink-fuzz/seeds/docxml/* /tmp/qink-fuzz/corpus/docxml/
QT_QPA_PLATFORM=offscreen ASAN_OPTIONS=detect_leaks=0:abort_on_error=1:symbolize=1 \
UBSAN_OPTIONS=print_stacktrace=1:halt_on_error=1 QINK_FUZZ_KNOWN=differs-pattern \
/tmp/qink-fuzz/bin/fuzz_docxml /tmp/qink-fuzz/corpus/docxml -max_total_time=600 -timeout=25 \
  -rss_limit_mb=3072 -malloc_limit_mb=2048 -max_len=65536 -fork=1 -ignore_crashes=1 -ignore_ooms=1 \
  -ignore_timeouts=1 -artifact_prefix=/tmp/qink-fuzz/crashes/docxml/ -print_final_stats=1
```

Several in turn, two at a time: `run-plan.sh` (its head says how). Run fuzzers as an unprivileged
user. One input again: `fuzz_docxml <file>`.

## The harnesses

| Program | Seeds | Entry point in QInk | Checks beyond "no crash, no sanitizer report" |
|---|---|---|---|
| `fuzz_qink_open` | `qink` | `Document::loadQInk` on the raw bytes (ZIP, gzip or plain XML by the first bytes), then `Page::pixelWidth` | none |
| `fuzz_qink_wrapped` | `wrap` | the input is wrapped into a real `.qink` ZIP first (see below), then `Document::loadQInk`; odd input sizes read in pieces of one page on threads | none |
| `fuzz_docxml` | `docxml` | `Document::fromQInkXml`, once on one thread and once in pieces of one page (`ReadThreads::setPieceBytes(1)`) | both ways accept or refuse alike (`threads-accept`), give the same pages (`threads-differ`) and the same "from a newer version" answer (`threads-version`) |
| `fuzz_xopp` | `xopp` | `QInkDoc::loadXopp` (gzip or plain XML), one thread and pieces | the same, plus the same list of what could not be imported (`threads-losses`) |
| `fuzz_xoj` | `xoj` | `Document::loadXOJ` | none |
| `fuzz_xmlpieces` | `docxml` | `XmlPieces::cut` with a piece size from the first byte, `XmlPieces::document` | every piece starts at `<page`, pages are counted right, pieces are at least as large as asked, head + pieces + tail are the input (`piece-*`) |
| `fuzz_gzip` | `gzip` | `gzipDecompress` with a limit, `readXmlCounted` with a `SizeLimit::Gate`, `gzipCompress` | the limit holds (`gzip-limit`); compress then unpack gives the bytes back (`gzip-roundtrip`) |
| `fuzz_clipboard` | `clipboard` | `Clipboard::elements` and `Clipboard::page` on the bytes as mime data, `Selection::updateBuffer`, `Clipboard::elementsXml` | what was pasted can be copied again and pastes to as many elements (`clipboard-*`) |
| `fuzz_image` | `image` | `Image::loadDropped` (decoding, EXIF turn, re-encoding), `Image::loadFromData` | a decoded picture has file data and a name and reads back at the same size (`image-*`) |
| `fuzz_pdf` | `pdf` | `Pdf::open` (qpdf and poppler, a password prompt that answers once), `Pdf::Reader::render` of the first and last page at 96 px | none |
| `fuzz_recovery_json` | `json` | `Recovery::Info::fromJson` / `toJson` | what was read reads back alike (`json-*`) |
| `fuzz_background` | `background` | `PageBackground::fromXournal` (first line the style, the rest the config), `paint`, `lineColor`, `marginColor` | written and read again it is the same paper (`paper-roundtrip`) |
| `fuzz_numbertext` | none | `NumberText::write` and `NumberText::of` for a double from the input's bytes or text, precisions 1 to 17 | same text as `QString::number(value, 'g', precision)`, never longer than `MaxLength` (`number-*`) |
| `fuzz_roundtrip_qink` | `wrap` | wrapped input, `loadQInk`, then `qinkFileData`, `loadQInk` of that, `qinkFileData` again, `saveXopp`, `loadXopp` | the saved file opens (`reopen-fails`) to the same pages, strokes, texts and pictures (`differs-*`), saving again gives the same bytes (`not-stable`), the export opens with as many pages (`xopp-*`) |
| `fuzz_roundtrip_xoj` | `xoj` | the same after `loadXOJ` | the same |
| `fuzz_roundtrip_xopp` | `xopp` | the same after `loadXopp` | the same |
| `fuzz_render` | `wrap` | wrapped input, `loadQInk`, then what the window does with a page: paint paper, strokes, texts and pictures as `PageRenderer::draw` does, a Pages tab thumbnail, `Clipboard::pageData`, `PdfExport::notesOf` | none |

`fuzz_roundtrip_*` are one source, `fuzz_roundtrip.cpp`, built with `KIND_QINK`, `KIND_XOJ` or
`KIND_XOPP`.

### Wrapped input

A mutated ZIP dies at a checksum long before QInk reads what is in it. `fuzz_qink_wrapped`,
`fuzz_roundtrip_qink` and `fuzz_render` therefore take this form and let QInk's own
`Container::build` make the archive (`Fuzz::wrapAsQink` in `fuzz_common.h`):

```
<bytes of document.xml>
--8<--images/0123.png
<bytes of that entry>
--8<--pdfs/abcd.pdf
<bytes of that entry>
```

Each further entry starts with a line feed, `--8<--`, the entry's name and a line feed. At most 40
entries are taken; `mimetype` is always written first.

### Property failures and known kinds

A broken property prints `PROPERTY BROKEN [kind]: what` and aborts, so libFuzzer keeps the input
like a crash. `QINK_FUZZ_KNOWN=kind,kind` makes the named kinds pass silently; the review ran
with `differs-pattern` (a custom dash pattern saved as a solid line: findings F-013 and F-028).
Three more known causes are skipped inside the harnesses, each with a comment where it is done,
because they stopped every run within seconds:

- `fuzz_roundtrip.cpp`: a stroke with a different number of pressures than points (F-005), a
  picture with no pixels (left out when saving, by ADR 0031), and the Xournal++ export of a
  picture whose matrix asks for an enormous or non-finite drawing (F-018, F-048);
- `fuzz_render.cpp`: pages over 20,000 pt and coordinates that are not finite or at least 1e6
  (F-006, F-018, F-039);
- `fuzz_clipboard.cpp`: pictures with no pixels are not counted when the copy is compared.

Take those filters out to see the known failures again.
