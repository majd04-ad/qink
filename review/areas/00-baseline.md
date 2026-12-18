# Area 00: baseline build and test runs (main session)

Status: VERIFIED
Reviewer: main session (observed directly while setting up the builds; re-run after the cause was understood)
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

The review's owner asked: "Write down any warnings and failing tests: both count as findings."
What the three builds and their test runs showed is in `review/tools.md`; the findings are here.

## Findings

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

## Format freeze candidates

None from the baseline.

## Design notes

None.

## Not covered

Nothing of its own; see `review/tools.md` for the builds and runs.
