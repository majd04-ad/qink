# QInk full review before 1.0.0

- **Reviewed commit**: `263abef932ac753fbeb21389aef1dc2c8160c7e4` (`master`, "docs: ADR 0042, drawing without waiting")
- **Date**: 2026-12-18
- **Model**: claude-fable-5-2 (main session and every helper)
- **Branch**: `review/full-1.0`
- **Status**: IN PROGRESS. This file is rebuilt as areas are verified and merged. Until an area is
  ticked below, its findings live only in `review/areas/NN-name.md` (unverified drafts are marked so).

## Area checklist

Ticked once the area's findings have been verified by a second reviewer and merged below.

- [ ] 1. Saving, loading and data loss (`review/areas/01-saving-loading.md`)
- [ ] 2. Untrusted input (`review/areas/02-untrusted-input.md`)
- [ ] 3. Threads (`review/areas/03-threads.md`)
- [ ] 4. Document model and undo (`review/areas/04-model-undo.md`)
- [ ] 5. Canvas and drawing (`review/areas/05-canvas-drawing.md`)
- [ ] 6. Tools (`review/areas/06-tools.md`)
- [ ] 7. Input (`review/areas/07-input.md`)
- [ ] 8. UI (`review/areas/08-ui.md`)
- [ ] 9. Build, CI and packaging (`review/areas/09-build-ci-packaging.md`)
- [ ] 10. Tests (`review/areas/10-tests.md`)
- [ ] 11. Manual and docs (`review/areas/11-manual-docs.md`)
- [ ] 12. Across areas (`review/areas/12-across-areas.md`)

## How to resume (for a session picking this up after a cut-off)

State at 2026-12-18 14:55 UTC: the three builds exist and their test runs are done (see
`review/tools.md`); findings F-001 to F-003 are verified (`review/areas/00-baseline.md`). Fifteen
area reviewers were started at about 14:45 UTC and **all were stopped after about seven minutes by
the account's 5-hour usage limit** (HTTP 429, "resets 5:20pm (UTC)"). They had read code but written
almost nothing. Their conversations are saved and can be continued with `SendMessage` once the
limit has reset; resume them a few at a time, not all at once, or the limit is hit again at once.

1. Read this file and everything in `review/areas/`. An area file whose status line says
   `DRAFT (unverified)` was written by its reviewer and not yet checked; `VERIFIED` means a second
   reviewer tried to disprove each finding and the file holds only what survived.
2. Carry on with the first unticked area in the checklist. Do not start over.
3. The review machine is set up as `review/tools.md` says. If the machine is still the same one,
   everything is under `/opt` (`/opt/qink-env.sh`, `/opt/qink-review/`), and the builds are
   `build/`, `build-asan/`, `build-tsan/` in the checkout. If it is a new machine, rebuild the
   environment from `review/tools.md` and copy `review/helpers/` to `/opt/qink-review/`
   (`BRIEF.md`, `VERIFY.md`, `as-user.sh`, `next-id.sh`, `kit/`; `qink-env.sh` and `build-deps.sh`
   go to `/opt/`), and set `/opt/qink-review/id.counter` to the highest ID in `review/helpers/id.log`.
4. `review/helpers/BRIEF.md` is what every reviewer is given (ground rules, machine, severity scale,
   finding format); `review/helpers/VERIFY.md` is the verifiers' brief. Finding IDs come from
   `next-id.sh` and are never reused.

Helpers and the files they write (tag, area file, agent id for `SendMessage`):

| Tag | Area file | Agent id | State at 14:55 UTC |
|---|---|---|---|
| a01 | `01-saving-loading.md` | a4d04c998d50cfa14 | started; no file yet |
| a02 | `02-untrusted-input.md` | aee4c91da8cd9ffa7 | started; no file yet |
| a02fuzz | `02-untrusted-input-fuzzing.md` (build folder `build-fuzz`) | a7501b7dfbe30fe8d | stopped by the limit |
| a03 | `03-threads.md` | ae234e21b21cdd51f | stopped by the limit |
| a04 | `04-model-undo.md` | ab24a4357e19e5d01 | stopped by the limit |
| a05 | `05-canvas-drawing.md` | acc6f0269095ba6bb | stopped by the limit |
| a06 | `06-tools.md` | a41a4bb7fa871110c | stopped by the limit |
| a07 | `07-input.md` | aea55985de6e972bb | stopped by the limit |
| a08a | `08-ui-windows.md` | a9c7563586bd89edc | stopped by the limit |
| a08b | `08-ui-panels.md` | aa53599fd13e26ae2 | stopped by the limit |
| a09 | `09-build-ci-packaging.md` (build folders `build-a09-*`) | a9959da8ff4e17d05 | stopped by the limit |
| a10a | `10-tests-core.md` | ac9cc6df2565cdb4a | stopped by the limit |
| a10b | `10-tests-app.md` | a4848f5379a316f6f | started; no file yet |
| a11 | `11-manual-docs.md` | a093db97b4a31315e | stopped by the limit; stub file only |
| a13 | `13-static-analysis.md` (clang-tidy, clazy, cppcheck, leaks) | a10c192a8f4317245 | stopped by the limit |

Area 12 (across areas) and the verifiers (one per area file) have not been started.

## Summary

_Not written yet._

## Fix order

_Not written yet._

## Findings

_None merged yet._

## Format freeze

_Not written yet._

## Design notes

_Not written yet._

## Not covered

_Not written yet._
