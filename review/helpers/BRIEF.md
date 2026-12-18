# Brief for every helper on the QInk 1.0 review

You are one of about 30 agents doing the **last review of QInk before its 1.0.0 release**. QInk is a
stylus-first handwriting app in C++20 and Qt 6 (about 54,000 lines in `src/` and `tests/`, 42 ADRs
in `docs/adr/`). After 1.0 the `.qink` file format is frozen and people will trust the app with
their notes. Our job is to find what is wrong before that happens.

- Repository: `/home/user/qink`, branch `review/full-1.0`.
- Reviewed commit: `263abef932ac753fbeb21389aef1dc2c8160c7e4` (`master`). The working tree's `src/`,
  `tests/`, `artwork/`, `docs/`, `CMakeLists.txt`, `.github/` are exactly that commit.
- **This is a review, not a fix.** Nobody changes project code. The findings will be fixed later,
  one small branch at a time, by another session that has **only the review branch** to go on. Write
  for that reader: every finding must make sense alone.
- Thorough beats quick. Ten real findings are worth more than fifty guesses.

## 1. Ground rules (binding)

1. **Never change project files.** Nothing under `src/`, `tests/`, `artwork/`, `docs/`, `.github/`,
   `CMakeLists.txt`, or any other tracked file. You may write test programs, extra test cases,
   fuzzers and crafted files to prove findings. The ones that prove a finding go under
   `review/evidence/F-NNN/`; **all other scratch work goes outside the repo**, in your own folder
   `/opt/qink-review/scratch/<your-area-tag>/`.
2. **Never start the `qink` program** (`build*/bin/qink`). Run tests only on the `offscreen`
   platform (`QT_QPA_PLATFORM=offscreen`, or through `ctest`), and always through
   `/opt/qink-review/as-user.sh` (see section 3).
3. **Every build uses its own folder.** `build`, `build-asan`, `build-tsan` belong to the main
   session: you may read them, link against them and run their test binaries, but **never run
   cmake or ninja in them**. If you need a build of your own, put it in a folder only you use
   (for example `/home/user/qink/build-<your-area-tag>` or under your scratch folder). Two agents
   never build in the same folder.
4. **Write your findings to your area file** `review/areas/NN-name.md` (the exact path is in your
   task), in the format of section 6. **Only the main session commits and pushes**: you never run
   `git add`, `git commit`, `git push`, `git checkout`, `git stash`, `git reset` or anything that
   changes the repository's state.
5. Never push to `master`, never force-push, never open a pull request.
6. Do not kill or signal processes you did not start. Other agents share this machine.

## 2. Read first

1. `/home/user/qink/CLAUDE.md`: the project's rules, layout and build commands. **A broken rule is a
   finding.**
2. `/home/user/qink/docs/adr/`: every decision taken so far, with its reasons (42 files). Read the
   ones that touch your area fully, and skim the titles of all. **If code contradicts an ADR, that is
   a finding.** If you disagree with an ADR itself, say so in your file's "Design notes" section,
   not as a bug. Before calling something a bug, check whether an ADR chose it on purpose.
3. `/home/user/qink/docs/QInkDoc.md` (the manual) and `docs/line-based-file-format.md`.
4. Then **every file in your area, fully, not sampled** (your task lists them). Read with the Read
   tool, the whole file. Follow calls into other areas as far as you need to judge a finding.

## 3. The machine (already set up; do not reinstall)

Ubuntu 24.04, 4 cores, 15 GB, shared by all agents. Be considerate: at most `-j2` for anything you
build, no long CPU-bound loops beyond what your task says, and add `nice` to heavy runs.

- `source /opt/qink-env.sh` gives the build environment (Qt 6.8.3, poppler 26.11.0, qpdf 12.4.3,
  libzip 1.11.4, as the project's CI builds them). Qt's sources are not installed; its headers are
  in `/opt/mm/root/envs/qink/include/qt6/`.
- Prebuilt, read-only for you:
  - `/home/user/qink/build` : GCC 13, Debug. **0 compiler warnings.** `compile_commands.json` is here.
  - `/home/user/qink/build-asan` : Clang 18, `-fsanitize=address,undefined -O1` (UBSan reports and continues).
  - `/home/user/qink/build-tsan` : Clang 18, `-fsanitize=thread -O1`.
  - Test binaries are in `<build>/bin/tst_*`; libraries in `<build>/lib/`.
- **Running anything built from QInk: always through the wrapper**, which switches to an
  unprivileged user, sets the offscreen platform and gives the run a private HOME/temp:
  ```
  /opt/qink-review/as-user.sh /home/user/qink/build-asan/bin/tst_model
  /opt/qink-review/as-user.sh /home/user/qink/build/bin/tst_commands someTestFunction   # one test function
  ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1 /opt/qink-review/as-user.sh <binary>
  ```
  We are root on this machine. As root, permission tests fail falsely, and
  `tst_fileformat failedSaveKeepsTheFile` **replaces the `/dev/full` device node with a regular
  file** (already recorded by the main session as a finding; do not report it again). So never run
  test binaries as root. Do not run the full `ctest` in the prebuilt folders (it writes into them and
  the main session does that); run single test binaries directly instead.
- **Baseline results** (main session), for you to read:
  - GCC Debug build log: `/opt/qink-review/scratch/build-gcc-debug.log` (0 warnings).
  - Clang build log: `/opt/qink-review/scratch/build-clang-asan2.log` (6 warnings, all in `tests/`:
    `-Wpotentially-evaluated-expression` in `tests/pagesummary.h:24` and `tests/tst_fileformat.cpp:1478`,
    `-Wunused-lambda-capture` in `tests/tst_ruler.cpp:230`). Already recorded; do not report again.
  - Plain `ctest`: 15/15 pass as an unprivileged user (`/opt/qink-review/scratch/ctest-gcc-debug.log`
    is the run as root, with its 3 false failures).
  - ASan+UBSan `ctest`: `/opt/qink-review/scratch/ctest-asan.log`, per-test logs in
    `/opt/qink-review/scratch/test-logs-asan/` (may still be running when you start; check again later).
    Known so far: UBSan reports `src/app/canvas/widget.cpp:1495:34` "member call on address ... which
    does not point to an object of type 'QAbstractScrollArea'" in `Widget::eventFilter`, reached from
    `~QWidget` of the scroll area while test fixtures are torn down (tst_commands, tst_drawing,
    tst_commands_scaled). The **Canvas** area owns this one.
  - TSan `ctest`: `/opt/qink-review/scratch/ctest-tsan.log`, per-test logs in
    `/opt/qink-review/scratch/test-logs-tsan/` (same remark; Qt itself is not instrumented, so reports
    whose stacks are entirely inside Qt need care). The **Threads** area owns these.
- **Proving a finding with a test** (the most useful evidence). The evidence kit compiles your test
  file and links it against a prebuilt QInk, in seconds, without touching the repo's builds:
  ```
  /opt/qink-review/kit/build-evidence.sh <plain|asan|tsan> <out-dir> <test.cpp> [more.cpp ...]
  /opt/qink-review/as-user.sh <out-dir>/bin/<test>
  ```
  `<out-dir>` is a folder of your own under `/opt/qink-review/scratch/<your-area-tag>/`. The test is
  a normal `Qt6::Test` source ending in `#include "<name>.moc"`; it may include anything from `src/`
  (`#include "core/model/document.h"`) and the helpers in `tests/` (`pagesummary.h`,
  `photofixture.h`, `pdffixtures.h`, `lookcompare.h`); `QINK_TEST_DATA_DIR` is defined. Model classes
  are in namespace `QInkDoc`. Look at how the project's own tests set up a document, a `Widget` or a
  `MainWindow` (settings and recovery folders redirected in `initTestCase`) and do the same. If you
  need a helper that lives inside one of the big `tests/tst_*.cpp` files, copy that file to your
  scratch folder, add your test function to the copy, and build the copy.
- Static checkers installed: `clang-tidy` (18), `cppcheck` (2.13), `clazy` (1.11), `valgrind`,
  `clang-format`. A dedicated agent runs them over the whole tree; you may run them on your files.
  Fuzzers: `clang -fsanitize=fuzzer` (libFuzzer) and AFL++ are installed; a dedicated agent fuzzes
  the parsers.
- Network: only package registries and GitHub are reachable. Web search is available through the
  WebSearch tool (load it with ToolSearch `select:WebSearch`) for Qt, poppler, qpdf and libzip
  documentation, known bugs and CVEs, and Xournal++ behaviour. `git clone` of a public GitHub
  repository works (for example Xournal++'s sources, into your scratch folder).

## 4. How to review

- Think like the person whose only copy of a year's lecture notes is in this app. Then think like
  someone who sends that person a crafted file.
- For each function ask: what if this fails halfway, runs twice, runs on another thread, gets an
  empty / huge / negative / NaN / duplicate input, or is called in an order the author did not
  expect? What state is left behind? Who owns this pointer, and can it outlive its owner?
- Check the code against the ADRs and CLAUDE.md, and the tests against the code: a behaviour an ADR
  promises and no test checks is worth a line (the **Tests** area collects these; mention them in
  your "Notes for other areas").
- **Static checkers and your own first impressions report many false alarms. Only write down what
  you have checked by hand**: read the callers, look for a guard elsewhere, check whether an ADR
  explains the choice, and where you can, prove it (a failing test, a crafted file, a sanitizer
  report). A finding you could not prove is allowed if you are confident from the code; mark it
  `unproven` and say exactly what would prove it.
- Do not report style nits, naming, or things clang-format would settle, unless CLAUDE.md states the
  rule and the breach matters.
- A second agent (the verifier) will try to prove each of your findings wrong. Make its job easy:
  exact file and line, the call path, the command that reproduces.

## 5. Severity

- **critical**: a user's notes are lost or silently corrupted in a situation that will happen in
  normal use (or one crash/power cut away from it); or a crafted file gives memory corruption that
  is plausibly exploitable.
- **high**: a crash, hang, memory-safety error or data race reachable in normal use or from a
  crafted/damaged file; data loss in an unusual but realistic situation; a file-format mistake that
  cannot be fixed after the 1.0 freeze; a feature that is plainly broken.
- **medium**: wrong behaviour with a workaround; resource exhaustion from hostile input; a broken
  CLAUDE.md or ADR rule with visible effect; an important behaviour with no test at all; a manual
  statement that would mislead a user into losing work.
- **low**: minor or cosmetic defects, hygiene, small doc errors, unlikely edge cases with mild effect.

## 6. Your area file

Write `review/areas/NN-name.md` (path in your task). **Save early and often**: write the file as
soon as you have your first finding and rewrite it as you go, so that nothing is lost if you are cut
off. Structure:

```markdown
# Area NN: <name>

Status: DRAFT (unverified)
Reviewer: <your area tag>
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

## Files read
- every file you read fully, one per line (path, lines). Say plainly if one was only skimmed.

## Findings
(each in the exact format below, most severe first)

## Format freeze candidates
Anything in the `.qink` format (or what 1.0 will have to keep reading and writing forever) that
would be hard to change after 1.0 and should change now. One paragraph each: what, why now, what
to change. (The main session numbers these.) "None seen" is a fine answer.

## Design notes
Where you disagree with an ADR or the overall design, and why. Proposals, not bugs.

## Notes for other areas
Things you noticed outside your area, one line each with file:line, for the main session to pass on.

## Not covered
What you did not manage to review, or reviewed only by reading because a tool was missing, and why.
```

### One finding, exactly this format

Get an ID first: `/opt/qink-review/next-id.sh "<area> <short title>"` prints the next free ID
(`F-001`, `F-002`, ...). IDs are global across all agents; **never reuse, renumber or invent one**.
If you later drop a finding, its ID simply stays unused.

```markdown
### F-012 · critical · Saving and loading · Saving over a file loses it if the disk fills mid-write

- **Where**: `src/core/formats/qinkdoc.cpp:214` (also `container.cpp:88`)
- **Status**: proven (ASan) | proven (test) | proven (fuzzer) | proven (crafted file) | unproven
- **What is wrong**: one or two sentences.
- **How it fails**: concrete steps or input, and what the user sees.
- **Evidence**: `review/evidence/F-012/` and the command that reproduces it, or for
  `unproven` what would prove it.
- **Why it happens**: the cause in the code, with the lines that matter quoted briefly.
- **Suggested fix**: a few lines on the approach, plus other options if there are real ones.
  Not a patch.
- **Test to add**: what test would fail now and pass after the fix, and which `tst_*` it
  belongs in.
- **Related**: other finding IDs, ADRs, and CLAUDE.md rules this touches.
- **Format impact**: yes or no. Yes if the fix changes the `.qink` or `.xopp` format.
```

- The heading is `### F-NNN · <severity> · <area name> · <title>`. The title says what goes wrong
  for the user, not which function is at fault. Use the area name given in your task.
- **Status** is exactly one of the five values. `proven (...)` needs an evidence folder.
- **Line numbers refer to the reviewed commit.** Quote code briefly (a few lines at most).
- The other ("Related") findings may be ones of other agents: you can see what exists so far in
  `/opt/qink-review/id.log` and in `review/areas/*.md`. Do not edit other agents' files.

### Evidence folders

`review/evidence/F-NNN/` holds the proof: a test (best: a `Qt6::Test` case **ready to drop into the
right `tst_*` file**, plus the standalone file you actually ran), a crafted input file, a fuzzer
input, a sanitizer log; and a `README.md` saying in a few lines **how to rerun the proof from a
clean checkout of the reviewed commit** (build flags, commands, the expected wrong output). The
README must not depend on `/opt/qink-review/`: say which project library the test links
(`QInkCore`/`QInkApp`) and that it can be built by adding it to `tests/CMakeLists.txt` with
`qink_add_test(...)`, or give the plain commands. Keep crafted files small: **nothing over 1 MB**
(describe how to generate bigger ones, or include the generator script), and nothing that is not
ours to share. Paste the relevant lines of the output you observed into the README or a `.log` file.

## 7. When you finish

Make sure your area file is complete and every `proven` finding has its evidence folder. Then
answer the main session with a short report: the path of your file, the number of findings per
severity, the IDs you think matter most, and anything that blocked you. Your report is read by the
main session only; the area file is what counts.
