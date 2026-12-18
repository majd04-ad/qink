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

_In progress._ The first TSan run used the Qt from conda-forge, which is not built with TSan. Qt's own
locks (`QMutex` is a futex, not a pthread mutex) and its event queue are then invisible to TSan, so every
object handed from one thread to another through a queued call is reported as a race. Grouped by the QInk
frames of the two stacks, the 20,420 reports fall into 916 groups, and the large ones are all of that kind
(for example `Recovery::Writer::post`, `recoverywriter.cpp:35-39`: the job is moved into a queued call and
run on the writer thread). A Qt 6.8.3 built with `-fsanitize=thread` (from the `qt/qtbase` and `qt/qtsvg`
mirrors on GitHub, tag `v6.8.3`) is being built to repeat the run with Qt's locks visible.

