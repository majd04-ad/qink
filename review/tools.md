# Tools used in the review

Reviewed commit: `263abef932ac753fbeb21389aef1dc2c8160c7e4`. Machine: Ubuntu 24.04.5 (x86-64, 4 cores, 15 GB).

_In progress; filled in as tools are run._

## Build environment

- The distribution's Qt is 6.4.2, older than the 6.8 QInk needs. `aqtinstall` could not be used:
  this machine's network does not allow `download.qt.io`. Qt **6.8.3** was installed from
  conda-forge instead (`qt6-main=6.8.3`, with micromamba 2.10.0), together with the image and font
  libraries poppler needs (freetype, fontconfig, libjpeg-turbo, libpng, openjpeg, lcms2, boost headers, zlib).
- **libzip 1.11.4** and **qpdf 12.4.3** were built by the project's own CI scripts
  (`.github/scripts/build-libzip.sh`, `build-qpdf.sh`), unchanged.
- **poppler 26.11.0** was built with the flags of `.github/scripts/build-poppler.sh` from the same
  release tarball (SHA-256 `41c32680…7828fb`, as the script checks). `poppler.freedesktop.org` is not
  reachable from here, so the tarball came from `tarballs.nixos.org` (addressed by that SHA-256).
- Compilers: GCC 13.3.0 (plain Debug build, as CI's Linux job uses), Clang 18.1.3 (sanitizer and fuzzer builds).
- Other tools (Ubuntu 24.04 packages): CMake 3.28.3, Ninja 1.11.1, clang-format 18.1.3, clang-tidy 18.1.3,
  Cppcheck 2.13.0, clazy 1.11, Valgrind 3.22.0, llvm-symbolizer 18.
- Every test run was made as an unprivileged user (`ubuntu`) with a fresh, private `HOME`, `XDG_*` and
  `TMPDIR` per run, on the `offscreen` platform (`review/helpers/as-user.sh`). The first run was made as
  root by mistake; what that did is findings F-001 and F-003. The `qink` program itself was never started.

## Builds and test runs of the unchanged tree

| Build folder | Compiler and flags | Build result | Tests (`ctest`, 15 tests) | Time for the tests |
|---|---|---|---|---|
| `build` | GCC 13.3.0, `-DCMAKE_BUILD_TYPE=Debug` (the commands of CLAUDE.md section 2) | 0 warnings | 15 of 15 pass as an unprivileged user. As root 13 of 15: `tst_fileformat` (2 cases) and `tst_settings` (1 case) fail (F-003), and `/dev/full` is replaced by a regular file (F-001) | 186 s |
| `build-asan` | Clang 18.1.3, Debug, `-fsanitize=address,undefined -fno-omit-frame-pointer -O1` | 6 warnings, all in `tests/` (F-002) | 15 of 15 pass; no AddressSanitizer report; UBSan reports at `src/app/canvas/widget.cpp:1495`, `:1499` and `:1552` in `tst_commands`, `tst_drawing` and `tst_commands_scaled` (see the canvas area) | 526 s |
| `build-tsan` | Clang 18.1.3, Debug, `-fsanitize=thread -fno-omit-frame-pointer -O1` | the same 6 warnings | 4 of 15 exit cleanly (`tst_editor`, `tst_settings`, `tst_shapes`, `tst_pdf`); the other 11 end with ThreadSanitizer reports (20,420 in all). See "ThreadSanitizer" below: nearly all are false alarms of a Qt that is not instrumented | 1,394 s |

Commands (after `source review/helpers/qink-env.sh`):

```bash
# plain
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
cmake --build build
review/helpers/as-user.sh ctest --test-dir build --output-on-failure

# ASan + UBSan (UBSan reports and goes on; leak checking off, Qt and fontconfig leak by design)
cmake -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18 \
  -DCMAKE_CXX_FLAGS="-fsanitize=address,undefined -fno-omit-frame-pointer -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address,undefined $LDFLAGS"
cmake --build build-asan
ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 review/helpers/as-user.sh ctest --test-dir build-asan -V

# TSan
cmake -B build-tsan -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18 \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread $LDFLAGS"
cmake --build build-tsan
TSAN_OPTIONS="halt_on_error=0:second_deadlock_stack=1:history_size=4" review/helpers/as-user.sh ctest --test-dir build-tsan --output-on-failure --timeout 6000
```

## ThreadSanitizer

Two runs. **Only the second one counts.**

1. **With the Qt from conda-forge (not instrumented)**, build folder `build-tsan`: 20,420 reports. Qt's own
   locks (`QMutex` is a futex, not a pthread mutex) and its event queue are invisible to TSan in such a Qt,
   so every object handed from one thread to another through a queued call is reported as a race. Grouped
   by the QInk frames of the two stacks (`review/helpers/tsan_groups.py`) they fall into 916 groups, the
   large ones all of that kind (for example `Recovery::Writer::post`, `recoverywriter.cpp:35-39`: the job
   is moved into a queued call and run on the writer thread). This run is noise.
2. **With a Qt 6.8.3 built with `-fsanitize=thread`**, build folder `build-tsan-qt`. Qt base and Qt SVG
   were built from the `qt/qtbase` and `qt/qtsvg` mirrors on GitHub (tag `v6.8.3`; `download.qt.io` is not
   reachable) with Clang 18.1.3 and installed to `/opt/qt-tsan`; 1,154 build steps, about 50 minutes on
   this machine while it was busy. poppler, qpdf, libzip, zlib, freetype and fontconfig stay uninstrumented.
   Result: **17 reports in 4 groups** (all in `tst_commands` and `tst_commands_scaled`), which the threads
   area triaged by hand; `tst_recovery`, which had given hundreds of reports in run 1, gives none.

   | Test | Result under TSan with the instrumented Qt |
   |---|---|
   | `tst_fileformat`, `tst_model`, `tst_xopp`, `tst_editor`, `tst_recovery`, `tst_settings`, `tst_icons`, `tst_shapes`, `tst_ruler`, `tst_pdf` | pass, no report |
   | `tst_commands`, `tst_commands_scaled` | every test function passes; TSan reports (the 17) |
   | `tst_drawing` | no TSan report; 3 test functions fail on timing under TSan's slowdown (`closingWhileAPageIsDrawnIsQuick`: `timer.elapsed() < 200`, got 297; `penIsNotHeldByAThumbnail`; `erasingRightAfterAZoomTurnsThePageSharp`: 5,000 ms timeout, 5,350 needed) |
   | `tst_input`, `tst_input_scaled` | no TSan report as far as they ran; `emptyOverlayIsQuickToMake` fails on timing (`overlay < filled / 4`); the first run of `tst_input` was killed by the container's memory limit at 10.8 GB (TSan's overhead: the plain binary peaks at 281 MB), and was run again alone with a memory cap |

   Total time for the 15 tests: 1,262 s.

   `tst_input` run again alone (`TSAN_OPTIONS="halt_on_error=0:history_size=1:flush_memory_ms=2000:memory_limit_mb=7000"`,
   peak 8.9 GB): 339 test functions pass, `emptyOverlayIsQuickToMake` fails on timing as before, 5 more
   TSan reports, all of the first group. So **22 reports in 4 groups** in all. Each group was read by the
   threads reviewer and again by its verifier; the verdicts are in `review/areas/03-threads.md` under
   "TSan triage". The four timing-dependent test functions are passed on to the tests area.

```bash
# Qt with TSan (qtbase; qtsvg is configured the same way against the result)
git clone --depth 1 --branch v6.8.3 https://github.com/qt/qtbase.git
cmake -S qtbase -B build-qtbase -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18 -DCMAKE_INSTALL_PREFIX=/opt/qt-tsan \
  -DCMAKE_PREFIX_PATH=$QINK_ENV -DFEATURE_sanitize_thread=ON -DQT_BUILD_EXAMPLES=OFF -DQT_BUILD_TESTS=OFF \
  -DFEATURE_sql=OFF -DFEATURE_dbus=OFF -DFEATURE_opengl=OFF -DFEATURE_vulkan=OFF -DFEATURE_xcb=OFF \
  -DFEATURE_printsupport=OFF -DFEATURE_network=OFF -DFEATURE_glib=OFF -DFEATURE_icu=OFF \
  -DFEATURE_system_pcre2=OFF -DFEATURE_system_harfbuzz=OFF -DFEATURE_system_doubleconversion=OFF
ninja -C build-qtbase && cmake --install build-qtbase

# QInk against it
cmake -S . -B build-tsan-qt -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER=clang-18 -DCMAKE_CXX_COMPILER=clang++-18 \
  -DCMAKE_PREFIX_PATH="/opt/qt-tsan;/opt/deps/libzip;/opt/deps/qpdf;/opt/deps/poppler;$QINK_ENV" \
  -DCMAKE_CXX_FLAGS="-fsanitize=thread -fno-omit-frame-pointer -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=thread -Wl,-rpath,/opt/qt-tsan/lib $LDFLAGS"
cmake --build build-tsan-qt
TSAN_OPTIONS="halt_on_error=0:second_deadlock_stack=1:history_size=4" review/helpers/as-user.sh ctest --test-dir build-tsan-qt -V --timeout 9000
```

## Fuzzing

Seventeen libFuzzer harnesses (Clang 18.1.3, `-fsanitize=fuzzer-no-link,address,undefined -O1 -g`, `QInkCore`
built that way in `build-fuzz`; Qt, poppler, qpdf, libzip and zlib are **not** instrumented, so the fuzzers get
no coverage feedback from inside them). Sources, seed generator, CMake file and a README on building and
rerunning them: `review/evidence/fuzz-harnesses/`. Corpora (about 6,000 files) stayed on the review machine.

Each harness ran in fork mode, two harnesses at a time, in two sessions (Dec 18 21:58 to 22:45 UTC and
Dec 19 03:03 to 04:33 UTC; in the second the inputs of causes already known were skipped by the harness):

```bash
fuzz_<name> <corpus> -max_total_time=600 -timeout=25 -rss_limit_mb=3072 -malloc_limit_mb=2048 -max_len=65536 \
  -fork=1 -ignore_crashes=1 -ignore_ooms=1 -ignore_timeouts=1 -artifact_prefix=<crashes>/ -print_final_stats=1
```

| Harness | What it feeds | Runs | Seconds | Executions | Corpus | Failing inputs kept, and what they are |
|---|---|---|---|---|---|---|
| `fuzz_qink_open` | raw bytes to `Document::loadQInk` (ZIP, gzip or plain XML) | 1 | 603 | 952,494 | 248 | 0 |
| `fuzz_qink_wrapped` | the input wrapped into a real `.qink` archive first, then `loadQInk` | 2 | 1,209 | 916,938 | 517 | 0 |
| `fuzz_docxml` | `Document::fromQInkXml`, on one thread and in pieces on threads; both must agree | 2 | 1,207 | 3,821,172 | 608 | 0 |
| `fuzz_xopp` | `loadXopp` (gzip or plain XML), one thread and pieces | 2 | 1,213 | 1,673,303 | 549 | 0 |
| `fuzz_xoj` | `Document::loadXOJ` | 2 | 868 | 3,047,238 | 195 | 0 |
| `fuzz_xmlpieces` | `XmlPieces::cut` and `XmlPieces::document` (cutting the XML into pages for the threads, ADR 0039) | 1 | 408 | 6,435,836 | 141 | 0 |
| `fuzz_gzip` | `gzipDecompress` with a limit, `readXmlCounted`, `gzipCompress` | 2 | 1,039 | 3,385,445 | 23 | 0 |
| `fuzz_clipboard` | `Clipboard::elements` and `Clipboard::page`, then copy again and compare | 2 | 1,202 | 4,379,427 | 650 | 1 (a picture without pixels is left out on copy: ADR 0031) |
| `fuzz_image` | `Image::loadDropped` and `Image::loadFromData` | 1 | 643 | 8,886,218 | 36 | 0 |
| `fuzz_pdf` | `Pdf::open` (qpdf and poppler) and drawing the first and last page | 1 | 604 | 165,976 | 63 | 0 |
| `fuzz_recovery_json` | `Recovery::Info::fromJson` / `toJson` | 1 | 301 | 39,958,271 | 14 | 0 |
| `fuzz_background` | `PageBackground::fromXournal`, `paint` | 1 | 503 | 1,676,468 | 167 | 0 |
| `fuzz_numbertext` | `NumberText::write` and `NumberText::of` against `QString::number` | 1 | 301 | 42,508,315 | 44 | 0 |
| `fuzz_roundtrip_qink` | load, save `.qink`, load, save, export `.xopp`, import; compare | 2 | 1,516 | 1,430,850 | 640 | 14 (7: F-018 / F-048; 7: ADR 0031 as above) |
| `fuzz_roundtrip_xoj` | the same after `loadXOJ` | 2 | 917 | 2,583,883 | 376 | 98 (all F-005) |
| `fuzz_roundtrip_xopp` | the same after `loadXopp` | 2 | 1,329 | 2,352,222 | 574 | 47 (all F-013) |
| `fuzz_render` | load, then what the window does with a page: paint, thumbnail, clipboard, PDF export | 2 | 1,553 | 802,956 | 1,148 | 3 (F-018) |

Total: 124,977,012 executions in 257 minutes of fuzzing time. **AddressSanitizer reported nothing in QInk's
own code**; every failing input is a property the harness checks (a file that does not survive save and load)
or a UBSan float-to-int report. Five to 26 minutes per harness is enough to say "no shallow crash"; it is not a
soak, and inputs were capped at 64 KiB (128 KiB for pictures), which is why slow reading and large memory were
looked for with separate timing and memory probes (F-061, F-065). What each failing group turned out to be is
in `review/areas/02-untrusted-input-fuzzing.md`.

Beside the fuzzers, by program: `NumberText::write` against `QString::number` on 50.7 million boundary values
(no difference); 29 hand-written XML edge cases read on threads and on one thread; opening time at n and 2n
for nine document shapes and three archive shapes; memory per XML byte for seven shapes.
