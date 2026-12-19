## How to resume (for a session picking this up after a cut-off)

State at 2026-12-19 08:05 UTC (fifth 5-hour window, begun 08:00 UTC; the fourth ended at about 03:37 UTC and stopped v03, v05, v06 and a02fuzz, all resumed at 08:03 UTC; the helpers were stopped by the usage limit at about
14:52, 15:05 and 22:30 UTC on Dec 18 and the machine was restarted twice in between, keeping its disk).
Done and merged: areas 1, 2 (reading half), 3, 4 and 14. Drafted, with their verifiers running: areas 2 (fuzzing), 5 and 6. Resumed 08:20 UTC: a07. Stopped and to be resumed with `SendMessage`: a08a, a08b, a09, a10a,
a10b, a11, a13. Not started: area 12 and the verifiers of areas 7 to 11 and 13. Earlier: the three builds exist and their test runs are done (see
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
| `02-untrusted-input.md` | a640f591c50eeb001 (tag v02) | done, merged |
| `14-format-freeze.md` | a762dd1c517321b31 (tag v14) | done, merged |
| `01-saving-loading.md` | a21d5cb86e68fe08c (tag v01) | done, merged |
| `04-model-undo.md` | a7d2cfdd7be1252de (tag v04) | done, merged |
| `03-threads.md` | a0f4c272b863e6276 (tag v03) | done, merged |
| `05-canvas-drawing.md` | a0b345a8e2f911902 (tag v05) | started 03:30 UTC Dec 19 |
| `06-tools.md` | a428f32fc8abf30cf (tag v06) | started 03:35 UTC Dec 19 |
| `02-untrusted-input-fuzzing.md` | a46721a54173d1f4e (tag v02f) | started 08:10 UTC Dec 19 |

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
