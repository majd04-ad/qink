# Area 13: Static and dynamic checkers over the whole tree

Status: DRAFT (unverified)
Reviewer: a13
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

> Work in progress: this file is rewritten as the runs finish. Raw tool output is in
> `/opt/qink-review/scratch/a13/` (outside the repo).

## Files read

(being filled in)

## Findings

(none written yet: triage under way)

## Checker results judged false or harmless

(being filled in: one row per check, with the count looked at and why it is not a finding)

## Format freeze candidates

(being filled in)

## Design notes

(being filled in)

## Notes for other areas

(being filled in)

## Not covered

### Tool log (for the main session's tools.md)

| Tool | Version | Command | Run time | Raw reports | Kept |
|---|---|---|---|---|---|
| clang-tidy over `src/` | Ubuntu LLVM 18.1.3 | `run-clang-tidy-18 -j 2 -p build -quiet -extra-arg=-Wno-unknown-warning-option -header-filter='/home/user/qink/src/.*' -checks="$(cat checks-src.txt)" '^/home/user/qink/src/.*'` (check list in `/opt/qink-review/scratch/a13/tidy/checks-src.txt`) | started 14:44 UTC, still running at 15:00 (58 of 77 files) | 1148 so far | triage under way |
| clazy-standalone | 1.11 (built on LLVM 15.0.7) | trial runs only so far | - | - | - |
| cppcheck | 2.13.0 | not started | - | - | - |
| valgrind | 3.22.0 | not started | - | - | - |
| LeakSanitizer (build-asan test binaries) | Clang 18.1.3 | not started | - | - | - |
