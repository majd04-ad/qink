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
