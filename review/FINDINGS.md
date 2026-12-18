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
| high | 0 |
| medium | 1 |
| low | 2 |
| **all** | **3** |

_Not written yet._

## Fix order

_Not written yet._

## Findings

<!-- ===== medium ===== -->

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
