# QInk full review before 1.0.0

- **Reviewed commit**: `263abef932ac753fbeb21389aef1dc2c8160c7e4` (`master`, "docs: ADR 0042, drawing without waiting")
- **Date**: 2026-12-18
- **Model**: claude-fable-5-2 (main session and every helper)
- **Branch**: `review/full-1.0`
- **Status**: IN PROGRESS. This file is generated (see "How to resume") as areas are verified and merged. Until an area is
  ticked below, its findings live only in `review/areas/NN-name.md` (unverified drafts are marked so).

## Area checklist

Ticked once the area's findings have been verified by a second reviewer and merged below.

- [x] 1. Saving, loading and data loss (`review/areas/01-saving-loading.md`, `14-format-freeze.md`)
- [ ] 2. Untrusted input (`review/areas/02-untrusted-input.md`, `02-untrusted-input-fuzzing.md`)
- [x] 3. Threads (`review/areas/03-threads.md`)
- [x] 4. Document model and undo (`review/areas/04-model-undo.md`)
- [x] 5. Canvas and drawing (`review/areas/05-canvas-drawing.md`)
- [x] 6. Tools (`review/areas/06-tools.md`)
- [ ] 7. Input (`review/areas/07-input.md`)
- [ ] 8. UI (`review/areas/08-ui-windows.md`, `08-ui-panels.md`)
- [ ] 9. Build, CI and packaging (`review/areas/09-build-ci-packaging.md`)
- [ ] 10. Tests (`review/areas/10-tests-core.md`, `10-tests-app.md`, `00-baseline.md`, `13-static-analysis.md`)
- [ ] 11. Manual and docs (`review/areas/11-manual-docs.md`)
- [ ] 12. Across areas (`review/areas/12-across-areas.md`)

## How to resume (for a session picking this up after a cut-off)

State at 2026-12-19 08:05 UTC (fifth 5-hour window, begun 08:00 UTC; the fourth ended at about 03:37 UTC and stopped v03, v05, v06 and a02fuzz, all resumed at 08:03 UTC; the helpers were stopped by the usage limit at about
14:52, 15:05 and 22:30 UTC on Dec 18 and the machine was restarted twice in between, keeping its disk).
Done and merged: areas 1, 2 (reading half), 3, 4, 5, 6 and 14. Drafted, with its verifier running: area 2 (fuzzing). Resumed 08:20 UTC: a07; 08:30 UTC: a08a; 08:42 UTC: a08b. Stopped and to be resumed with `SendMessage`: a09, a10a,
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
| `05-canvas-drawing.md` | a0b345a8e2f911902 (tag v05) | done, merged |
| `06-tools.md` | a428f32fc8abf30cf (tag v06) | done, merged |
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

## Summary

| Severity | Findings |
|---|---|
| critical | 2 |
| high | 10 |
| medium | 15 |
| low | 31 |
| **all** | **58** |

_Not written yet._

## Fix order

_Draft: groups are added as areas are verified; the order and the text are settled at the end._

Fix one group on one small branch at a time, in this order. Inside a group, fix in the order given.
"after" names what must be merged first.

| Group | What | Findings, in order | After |
|---|---|---|---|
| G-01 | Characters a text may hold: a pasted control character must never make a document impossible to save | F-008, F-042 | |
| G-02 | Which file Save writes, and what it may overwrite | F-009, F-010, F-012, F-011 | F-012 after G-05's F-024 |
| G-03 | What a document may pull in: local files by path, picture formats and sizes | F-004, F-017, F-040, F-016, F-021, F-020 | |
| G-04 | Bounds on numbers and sizes read from files and the clipboard | F-006, F-018, F-005, F-007, F-019 | |
| G-05 | The format step before the freeze (`docversion` 8): strict reader and rule for newer files, font attributes, line patterns, entry limit, description and golden files | F-024, F-026, F-023, F-013, F-025, F-027 | G-01, G-03 and G-04 decide rules the description states |
| G-06 | Recovery copies: gaps and silent failures | F-014, F-015, F-030, F-033 | |
| G-07 | Xournal++ export fidelity | F-031, F-032 | |
| G-08 | Undo steps and the model's traps | F-034, F-035, F-036, F-037, F-038 | |
| G-09 | Threads and the life of a window: writing a file must not change shared pages; a closed window is deleted | F-041, F-043 | |
| G-10 | What is painted while the pen is down: page pictures on whole device pixels at fractional scales, repaint rects large enough | F-053, F-055 | |
| G-11 | Cost of the pen path in long documents and long strokes; the canvas height limit | F-054, F-056, F-062, F-057 | |
| G-12 | Pixel budgets on the canvas (page pictures and the selection picture at high zoom); the canvas half of F-006's cure | F-059, F-058, F-063 | best together with G-04's F-006 |
| G-13 | An action that meets a gesture under way (Select All, Paste, a drop, a zoom): end the gesture first; one selection, one page | F-044, F-064, F-045 | |
| G-14 | Taps: pen dots that leave ghosts, shapes of no size | F-047, F-046 | |
| G-15 | Ending a text: the word being composed, texts of only white space | F-051, F-052 | |
| G-16 | The size the user is shown is the size that acts: eraser reach at any zoom, the grid step | F-050, F-067 | |
| G-20 | The tests themselves | F-001, F-003, F-002, F-060 | |

## Findings

<!-- ===== critical ===== -->

### F-008 · critical · Saving and loading · One pasted control character in a text box makes the whole document impossible to save, and its recovery copies fail too

- **Where**: `src/core/model/document.cpp:786` (also `src/core/model/text.cpp:69`,
  `src/app/canvas/tools/texttool.cpp:33` and `:140`, `src/app/canvas/widget.cpp:2368-2374`
  (`pasteText`), `src/core/formats/xopp.cpp:661` and `:987`, `src/app/ui/mainwindow.cpp:252-257`)
- **Status**: proven (test)
- **What is wrong**: a text element may hold any character the text box accepts, but
  `QXmlStreamWriter` refuses characters XML 1.0 cannot hold (U+0000-U+0008, U+000B vertical tab,
  U+000C form feed, U+000E-U+001F, U+FFFE, U+FFFF, a lone surrogate). One such character anywhere
  makes `toQInkXml()` return nothing, so Save, Save As, every recovery copy, Export to Xournal++,
  the clipboard XML and saved drawings all fail for the whole document, from then on.
- **How it fails**: copy text from a slide (PowerPoint keeps a Shift+Enter line break as U+000B
  and copies it so, see pptfaq.com FAQ00992 and python-pptx's change log; Word is said to do the
  same, neither was run here) or from a PDF whose fonts lack a Unicode table (old TeX fonts have
  the ligatures ff, fi, fl at 0x0B-0x0F), then Ctrl+V in a text box or Edit > Paste Text, and
  go on writing. Ctrl+S answers "Couldn't save <file>." with no reason; the file on disk keeps
  its old contents. The recovery copy fails as well: the only sign is one status bar line
  ("Could not keep a copy of unsaved changes in ..."), and no copy exists. Everything written
  after the paste exists only in memory; a crash, a power cut or giving up and closing loses it.
  Nothing tells the user that the text is the cause. Ways out, for a user who guesses it: delete
  that text or undo back past it (the writer keeps no state, the next save works), or Export
  PDF, which does not go through XML.
- **Routes in** (checked by the verifier): paste or drop into the text box (`QPlainTextEdit`
  keeps the character; `toPlainText()` returns it) and Edit > Paste Text
  (`Widget::pasteText` makes a text of `QMimeData::text()` as it is). Not by typing (Qt's text
  control inserts only printable characters and tab) and not through a file: Qt's reader refuses
  a `.qink`, `.xopp` or `.xoj` that holds such a character, raw or as `&#xb;`
  (`tst_v01_f008_routes.cpp`). U+007F-U+009F are harmless.
- **Evidence**: `review/evidence/F-008/` (`tst_f008_control_character.cpp`). Core rows: each of
  `\f`, `\v`, U+0001, ESC, NUL, U+FFFE, U+FFFF and a lone surrogate makes `toQInkXml()` empty and
  `saveQInk` and `saveXopp` false. Window test: paste "first line\vsecond line" into the text
  tool's editor, draw two more strokes, Save: warning box, file still has 1 of 4 elements,
  `Autosave::failed` emitted, no recovery copy.
- **Why it happens**: `Text::toXml` does `writer.writeCharacters(m_text)`; Qt's writer sets its
  error flag for a character it cannot encode; `Document::toQInkXml` ends with
  `if (writer.hasError() || ...) return QByteArray();` and `saveQInk`/`Copy::write` report plain
  failure. Nothing between the text box (`m_text.m_text = m_edit->toPlainText()`) and the writer
  removes such characters, and nothing names the cause.
- **Suggested fix**: never let one text fail the document. (1) Clean the text where it enters the
  model (the text tool when it takes the editor's text, and `Editor::textSelection` for Paste
  Text): drop or replace what XML 1.0 cannot hold, turning U+000B/U+000C into a line break.
  (2) Clean again in `Text::toXml` and `writeText` of `xopp.cpp` as the last line of defence, so
  that a document that somehow holds one still saves. (3) When writing does fail, say why. Other
  option: keep the characters by escaping them in a QInk-specific way, which changes the format.
- **Test to add**: `tst_fileformat`: a data-driven test, one row per character class, that a
  document with such a text saves and reads back (with the character replaced). `tst_commands`:
  paste into the text box, Save succeeds, a recovery copy is written. Today the only text
  round trip tested is `Hello <MrWriter> & "friends"`.
- **Related**: F-022 (an ID taken for the same defect by another reviewer and left unused; not
  in any area file), F-015, F-033, ADR 0032, ADR 0031. Reader side: `\r` and `\r\n` in a text
  are written and come back as `\n` (XML line-end rule); harmless, but a text is not
  byte-stable. Import side (not this finding, see "Notes for other areas"): a `.xopp` in which
  Xournal++ wrote such a character cannot be opened at all.
- **Format impact**: no (cleaning); yes only if the characters were to be kept by escaping.
- **Verification**: confirmed, severity kept. Read Qt 6.8.3's
  `QXmlStreamWriterPrivate::writeEscaped` (`qxmlstream.cpp:3031-3041`): `\v`, `\f`, every other
  character up to U+001F but tab, LF and CR, U+FFFE, U+FFFF and a lone surrogate (decoded as 0)
  set `hasEncodingError`, nothing else does, and `toQInkXml` (`document.cpp:786`) and `saveXopp`
  (`xopp.cpp:987`) return nothing for the whole document on `hasError()`. Rebuilt and re-ran both
  evidence tests (GCC Debug build: 9 of 12 fail as the README shows; the window test pastes with
  `QPlainTextEdit::paste()`, the real route). Added a probe for the routes in. Critical is kept
  on this reasoning: the trigger is one paste of ordinary-looking text, and from then on no
  route to disk works (Save, Save As, recovery copy, `.xopp`), with a message that names no
  cause; it is not silent, which is the argument for high.
- **Fix group**: G-01

### F-009 · critical · Saving and loading · Save writes `<name up to the last dot>.qink`, not the file that was chosen or opened: notes named "Math 1.1" and "Math 1.2" overwrite each other, and `X.moj` overwrites `X.qink`

- **Where**: `src/app/ui/mainwindow.cpp:1162-1181` (`saveFile`), `:1096-1112` (`saveAs`),
  `:1082-1094` (`askForFileName`), `src/core/model/document.cpp:805-816` (`setFileName`)
- **Status**: proven (test)
- **What is wrong**: a document remembers only a folder and `completeBaseName()` of its file, and
  Save always writes `<folder>/<that name>.qink`. Whenever the file chosen or opened is not
  exactly `<name>.qink`, the first save goes to one file and every later Ctrl+S to another, and
  an existing file of that other name is replaced without a question.
- **How it fails**: (a) Where the Save dialog returns the name without `.qink` (see "Which
  dialogs" below): the user names the notes of the first lecture "Math 1.1". The file
  `Math 1.1` is written, the document is now called "Math 1" and every Ctrl+S writes
  `Math 1.qink`. Next lecture, a new document named "Math 1.2": the file `Math 1.2` is written
  at naming time, and the first Ctrl+S replaces `Math 1.qink`, the whole first lecture, without
  a word. What is left of lecture one is the file `Math 1.1` as it was at the moment it was
  named (in the proof: 1 of 5 strokes), which QInk cannot even open (`loadFile` goes by the
  suffix). "notes v1.1"/"notes v1.2" and "Kapitel 2.1"/"Kapitel 2.2" collide the same way. A
  name without a dot does not collide, but is split too: "Math" writes the file `Math` once and
  `Math.qink` from then on, and an existing `Math.qink` is replaced without a question.
  (b) A folder holds `notes.moj` (an old MrWriter file, still read per CLAUDE.md 6.4) and a
  different `notes.qink`: the state every MrWriter user is in after the first save of a `.moj`,
  since that save makes `notes.qink` beside it and the Open dialog lists both. Open `notes.moj`
  again, draw, Ctrl+S: `notes.qink` is replaced by the `.moj`'s contents plus the new stroke; no
  question, the title says "notes". (`NOTES.QINK` is opened as a QInk file and saved as
  `NOTES.qink`, another file where names are case sensitive.)
- **Which dialogs, and when a question is asked** (verifier; from Qt 6.8.3's sources for what
  Qt does, from memory of GTK, KDE, Windows and macOS for what their dialogs do with a name;
  only Qt's own dialog was run): the dialog's own overwrite question is about the name it returns, so it never
  covers the file Ctrl+S writes later. `askForFileName` proposes
  `<home>/<date>-Note-<time>.qink` and sets no default suffix.
  - Qt's own dialog: opens with the whole proposed name selected, `.qink` included
    (`QFileDialogPrivate::init`: `lineEdit()->selectAll()`), and adds nothing
    (`addDefaultSuffixToFiles` needs a default suffix). Typing a name removes the suffix: (a)
    happens in the ordinary flow (proven). This is the dialog of the released Linux AppImage on
    every desktop: linuxdeploy-plugin-qt bundles only `libqxdgdesktopportal.so` of the platform
    themes unless `DEPLOY_PLATFORM_THEMES` is set (`release.yml` does not set it), Qt uses that
    one only inside Flatpak or Snap, and Qt's built-in KDE and GNOME themes have no file dialog.
  - GTK 3 dialog (distribution packages on GNOME, Xfce, Cinnamon ...) and the GTK portal: add
    nothing either, but select the proposed name only up to the last dot, so `.qink` stays
    unless the user clears the field.
  - Windows: Qt gives the dialog `qink` as default extension from the filter
    (`QWindowsNativeSaveFileDialog::setNameFilters`); Windows adds it unless the name ends in an
    extension it knows as a file type ("Math 1.1" becomes `Math 1.1.qink`; "notes.txt" stays and
    Save then writes `notes.qink`). macOS: the panel is given `qink` as allowed type and adds
    it. KDE's own dialog adds it (its "automatically select filename extension" is on by
    default). On these three (a) is an edge case; (b) is the same everywhere.
- **Evidence**: `review/evidence/F-009/` (`tst_f009_save_other_file.cpp`, three tests; the third
  types the names into the real Save dialog with key clicks). Output: `Save dialog proposes
  2026-12-18-Note-22-21.qink | selected: 2026-12-18-Note-22-21.qink`, then `file "Math 1.1": 1
  elements`, `file "Math 1.2": 1 elements`, `file "Math 1.qink": 2 elements`, nothing asked.
- **Why it happens**: `Document::setFileName` keeps `absolutePath()` and `completeBaseName()`;
  `MainWindow::saveFile` builds `path + '/' + docName + ".qink"`; `saveAs` writes the name as
  given and then calls `setFileName`, which drops what follows the last dot.
  `QFileDialog::getSaveFileName` is called without a default suffix.
- **Suggested fix**: keep the full file name (in the document or the window) and write that
  file. Give the Save dialog `.qink` as default suffix (a `QFileDialog` object with
  `setDefaultSuffix`), and append `.qink` in `saveAs` when the name lacks it, before the
  overwrite question. A document opened from anything but a `.qink` (`.moj`, no suffix) should
  get Save As on its first save.
- **Test to add**: `tst_commands`: the three evidence tests. `tst_fileformat`'s
  `setFileNameSetsPathAndName` has to follow the new rule.
- **Related**: F-010 (the same overwrite through a restored copy), CLAUDE.md 6.4, ADR 0012 (the
  AppImage and what it bundles).
- **Format impact**: no.
- **Verification**: confirmed, severity kept; (a) alone is critical where Qt's own dialog shows
  (the released AppImage), (b) alone would be high. Read `askForFileName`, `saveAs`, `saveFile`
  and `Document::setFileName`: no suffix is added and none is checked anywhere, and no ADR or
  manual text chooses "the file is `<name>.qink`". Re-ran the three tests (GCC Debug build): the
  first two fail as described; the third passed in my first run because its `selectFile()`
  "typing" depended on timing, so I changed it to key clicks in the name field (three runs,
  same failure each time; see the README). The dialog analysis above is from Qt's and
  linuxdeploy-plugin-qt's sources; GTK, KDE, Windows and macOS dialogs were not run.
- **Fix group**: G-02

<!-- ===== high ===== -->

### F-010 · high · Saving and loading · After a crash, the restored copy of an imported `X.xopp` is named `X`, and Save silently overwrites an existing `X.qink`

- **Where**: `src/app/ui/mainwindow.cpp:2158-2223` (`loadFile` passes the `.xopp`/`.xoj` name to
  `showDocument`), `src/app/ui/autosave.cpp:60-61` (`begin` records it as the original),
  `src/app/ui/mainwindow.cpp:2225-2245` (`restore`), `:1162-1181` (`saveFile`)
- **Status**: proven (test)
- **What is wrong**: a `.xopp` or `.xoj` opened from the command line or "Open with" becomes an
  untitled document, so that the first Save asks for a name. Its recovery copy however records
  the `.xopp` as the original file, and restoring that copy names the document after it. Save
  then writes `<folder>/X.qink` without asking.
- **How it fails**: `maths.qink` holds the user's notes (typically an earlier import of
  `maths.xopp`, worked on since). The user opens `maths.xopp` again, writes, QInk crashes. At
  the next start the copy is offered and restored; the title is "maths". Ctrl+S replaces
  `maths.qink` (9 elements became 2 in the proof), no question, no message.
- **Evidence**: `review/evidence/F-010/` (`tst_f010_restored_import.cpp`). The description of
  the copy shows `"original": ".../maths.xopp"` although the document was untitled.
- **Why it happens**: the name given to `showDocument` is meant for the leftover check, but
  `Autosave::begin` stores it as `original`, and `restore` binds the document to the original
  when its fingerprint still matches. The `.xopp` has not changed, so it matches.
- **Suggested fix**: record no original for an imported document (or a separate "imported
  from" field), so that a restored import is untitled like the import was. The fix of F-009
  (write the file that was opened, Save As for anything not opened as `.qink`) covers it too.
- **Test to add**: `tst_commands`: the evidence test: import beside a `.qink` of the same name,
  restore the copy in a new window, the document is untitled and Save asks.
- **Related**: F-009, ADR 0032 (binding a restored copy to its file).
- **Format impact**: no (the recovery description may gain a field).
- **Verification**: confirmed, severity kept. Read `loadFile` (`mainwindow.cpp:2221`, passes the
  `.xopp` name to `showDocument`), `Autosave::documentShown` (`autosave.cpp:61`, records it as
  the original), `restore` (`:2236-2238`, names the document after it) and `saveFile`; File >
  Import (`:1274`) passes no name and is not affected, so the routes are the ones that reach
  `loadFile`: the command line, "Open with" (the `.desktop` file claims the `.xopp`/`.xoj`
  types) and `openFromSystem`. ADR 0032 binds a restored copy to its file "so that Save never
  overwrites a newer file"; here the file checked is the `.xopp` and the file written is
  another one. Re-ran the test (GCC Debug build): `maths.qink` 9 elements, then 2, nothing
  asked. High, not more: it needs a crash, and a `.qink` of the same name beside the `.xopp`.
- **Fix group**: G-02 (after F-009)

### F-011 · high · Saving and loading · With one file open in two windows (or changed on disk by another program), the later Save silently throws away what the other saved

- **Where**: `src/app/ui/mainwindow.cpp:1162-1181` (`saveFile`), `:2158-2223` (`loadFile`),
  `src/main.cpp` (no check for a running instance), `src/core/formats/recoverywriter.cpp:159-188`
- **Status**: proven (test)
- **What is wrong**: nothing notices that the file on disk is no longer the one that was opened.
  QInk has several windows, every start from the file manager is a new process, and a note file
  in a synced folder changes under the app; in each case Save replaces the newer file.
- **How it fails**: open `shared.qink` in window A and again in window B (double-click twice, or
  File > Open in a second window). Draw three strokes in A, save: the file has 4 elements. Draw
  one in B, save: the file has 2. No question in B; A still shows "Saved" for work that is no
  longer on disk, and closing A does not ask. The same when Syncthing or Nextcloud brings a
  newer version of the file while it is open (a tablet that keeps the document open for days
  and a laptop; ADR 0032 itself counts on "folders that sync tools watch"): the sync tool sees
  an ordinary local change and uploads it, so no conflict copy is made either.
- **Evidence**: `review/evidence/F-011/` (`tst_f011_two_windows.cpp`).
- **Why it happens**: the writer already keeps a fingerprint of the original (size, time,
  SHA-256; `Recovery::fingerprint`), used only to decide whether a restored copy may be bound to
  its file. `saveFile` never compares it with the file before replacing it, and opening a file
  that another window shows neither raises that window nor warns.
- **Suggested fix**: before replacing an existing file compare its size and time (then its
  hash) with what was read or last written; if they differ ask "The file has changed since it
  was opened: overwrite, save as, cancel". Refresh the fingerprint after each save. Separately,
  opening a file that a window of this process shows should raise that window; across processes
  the recovery lock (or a lock beside the file) can tell that it is open elsewhere.
- **Test to add**: `tst_commands`: the evidence test, and one that rewrites the file behind the
  window and expects the question.
- **Related**: ADR 0032 (fingerprint), ADR 0033 (saving on the writer thread).
- **Format impact**: no.
- **Verification**: confirmed, severity kept. Searched `src/` for any guard: `QLockFile` is used
  for recovery copies only (`recovery.cpp`), the only `QFileSystemWatcher` watches the saved
  drawings, `fingerprint()` is called by the writer (`recoverywriter.cpp:61`, `:70`) and by
  `restore` and never before a save, and `main.cpp` and `openFromSystem` open a new window for
  the same file without looking. Neither the manual nor an ADR promises anything about one file
  in two windows, so this is a missing protection and not a broken promise; many editors lack
  it too. High is kept because the loss is silent and the situation is ordinary for a notes
  app: a forgotten window and a second double-click, or a synced folder. Re-ran the test (GCC
  Debug build): 4 elements after A saved, 2 after B, nothing asked, A shows "Saved".
- **Fix group**: G-02

### F-023 · high · Saving and loading · Text written by a QInk built with Qt 6.11 or newer loses its font and size in the release packages (Qt 6.8), without a word, and saving there makes it permanent

- **Where**: `src/core/model/text.cpp:68` (writes `m_font.toString()`), `:85` (reads with
  `m_font.fromString(...)`, result not looked at)
- **Status**: proven (test)
- **What is wrong**: the `font` attribute of `<text>` is whatever `QFont::toString()` of the Qt in
  use returns: a comma-separated list that belongs to Qt, not to QInk. Qt 6.11.0 made it longer
  (the style name always, then the number of font features and of variable axes: 19 fields or
  more instead of 16 or 17; Qt's release notes for 6.11.0 list it as QTBUG-141412).
  `QFont::fromString()` of Qt 6.8 to 6.10 refuses more than 17 fields: it returns false before it
  sets anything (read in the first and last patch release of each line: 6.8.3 and 6.8.6, 6.9.0
  and 6.9.3, 6.10.0 and 6.10.3).
  So two builds of the same QInk, both writing `docversion` 7, do not read each other's text.
- **How it fails**: the release packages carry Qt 6.8 (`.github/workflows/release.yml:94`, `:234`,
  `:384`: `version: '6.8.*'` for the AppImage, Windows and macOS; ADR 0012, ADR 0017); a QInk built
  on a current distribution uses that distribution's Qt (ADR 0017 line 17: "its one user builds with a
  current Arch Linux Qt"; Qt 6.11.0 to 6.12.1 are released, so that build very likely writes the
  long form already: inferred from the ADR and Qt's tags, its files were not seen). Write a 24 point bold serif title in the Arch build and open the file
  in the AppImage, the Windows zip or the macOS app: no warning (the version is the same), and
  the title shows in the application's default font, `Sans Serif` 9 point in the run here (box
  182 x 28 units becomes 57 x 10). Every text of the document is affected. Save, and the file
  says `font="Sans Serif,9,..."`: family, size, weight and slant are gone for the Arch build too.
  The words of the text are kept. The other direction works (Qt 6.11.0, run: it reads 10, 11, 16
  and 19 fields). The clipboard (`application/x-qink-elements`) and saved drawings carry the same
  attribute, so a paste from the one build into the other loses the font the same way.
- **Evidence**: `review/evidence/F-023/` (`tst_f023_font_string.cpp`, its log, and
  `qt-qfont-excerpts.txt`: the two Qt functions with their URLs). Built with Qt 6.8.3:
  `QWARN QFont::fromString: Invalid description 'DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0'`,
  then `Actual (qt611->m_font.family()): "Sans Serif"`, `Expected: "DejaVu Serif"`. The 19-field
  string is what Qt 6.11.0 returns: `qt611_fontstring.py` and its log, run by the verifier on
  Qt 6.11.0 (PySide6-Essentials 6.11.0), print
  `toString: DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0 | fields: 19`.
  **Proven by running**: Qt 6.11.0 writes that string; Qt 6.8.3 refuses it and `Text::fromXml`
  keeps a default font. **Read in Qt's sources, not run**: 6.9, 6.10 and 6.8.4 to 6.8.6 refuse it
  too; 6.11.3 and 6.12.1 write it too. **Not run**: a QInk built with Qt 6.11 (nothing in QInk
  touches the string between `QFont` and the file, `text.cpp:68` and `:85`).
- **Why it happens**: `writer.writeAttribute(QXmlStreamAttribute("font", m_font.toString()));` and
  `m_font.fromString(font.toString());`. The string also carries Qt's enum numbers (style hint
  `5`, style, capitalisation, spacing type, style strategy `1`) and, in MrWriter's files, Qt 5's
  10 fields with weights from 0 to 99, which only Qt's own reader knows how to convert.
- **Suggested fix**: give a text attributes of QInk's own, such as `family`, `size` (page points),
  `weight` (100 to 900), `italic`, `underline`, `strikeout`, and whatever else the font dialog can
  set that QInk means to keep; `docversion` 8. Keep reading `font` for files up to 7, but with a
  reader of QInk's own that takes the fields it knows by position and ignores any after them,
  so that no Qt can refuse a file; that reader must take the 10 and 11 field form of MrWriter
  (weights 0 to 99), the 16 and 17 field form, and the 19 or more fields that builds with Qt 6.11
  and 6.12 have already written. If the attribute is to stay as it is for 1.0, the least is:
  cut the string to its first 17 fields before `fromString` (the 17th is the style name, which may
  be empty), and write a string QInk builds itself from the font's values, never `toString()`.
- **Test to add**: `tst_fileformat`: the two tests of the evidence (a text with the Qt 6.11 form
  keeps family, size and weight; what is written for a known font equals a literal string, so that
  a Qt upgrade cannot change the format unnoticed).
- **Related**: area 01's freeze candidate FF-3 names the same attribute as a risk for the future;
  this shows it has happened with Qt 6.11. ADR 0010 (text sizes), ADR 0017, CLAUDE.md 6.4 and 7.
  No ADR chose the attribute's form (searched `docs/adr/` for `QFont`, `toString`, "font").
- **Format impact**: yes.
- **Verification**: read `QFont::toString`/`fromString` in qtbase at v6.8.3 (local clone), v6.8.6-lts-lgpl,
  v6.9.0, v6.9.3, v6.10.0, v6.10.3, v6.11.0, v6.11.3 and v6.12.1 and the 6.11.0 release notes;
  rebuilt and re-ran the test on Qt 6.8.3 (same two failures); ran `QFont::toString()` on a real
  Qt 6.11.0 and got the test's 19-field string; `text.cpp:85` and its only caller
  (`document.cpp:445-453`) do not look at the result. Severity high holds: silent loss of every
  text's font and size between builds that both exist today, and the attribute is about to be frozen.
- **Fix group**: G-05

### F-024 · high · Saving and loading · What a later version puts inside an element 1.0 does not know (deleted strokes, a page inside a template, the text of an embedded drawing) is shown and saved by 1.0 as the page's own ink

- **Where**: `src/core/model/document.cpp:61-64` (`isStart`: the local name only), `:328-341`
  (`readPagePart`: no parent, no depth), `:589-621` (every start tag of the document is offered
  to it), `:470-485` (`readPiece`, the same on threads)
- **Status**: proven (test)
- **What is wrong**: the reader does not read a tree. It walks every start tag and acts on each
  `page`, `background`, `stroke`, `image`, `text` and `pdf` it meets, at any depth and in any XML
  namespace. An element it does not know is passed over, but what is inside it is read as if the
  wrapper were not there. There is no way for a later version to add something that 1.0 leaves
  alone, and nothing written says which names are taken.
- **How it fails**: five `docversion="8"` pages, each with one stroke of its own and one addition
  a 1.x could make. 1.0 reads: `<deleted>` with two strokes: three strokes on the page;
  `<template>` holding a `<page>`: a second page in the document; an `<svg>` (SVG's namespace)
  with `<text>` and `<image>`: a text and a picture; `<x:stroke>` of another namespace: a second
  stroke; `<comment><text>`: a text. A `<background>` anywhere inside a page also sets that
  page's colour and paper (`<theme><background color="#000000ff" style="graph"/></theme>` made
  the page black graph paper), and a second `<layer hidden="true">` is shown. The user sees one
  box when the file opens (F-012), then ink that was deleted or hidden in 1.x, and Ctrl+S writes
  it as ordinary ink. The other face of the same reader: a `text` or `stroke` element that has a
  child element, at any depth and in any namespace (`<text>a<span>b</span></text>`, SVG's
  `<text><tspan>`, `<stroke>1 1 2 2<time>5</time></stroke>`), or one of the four names inside
  `<title>` before the first page, makes 1.0 refuse the whole file ("could not be opened").
- **Evidence**: `review/evidence/F-024/` (`tst_f024_unknown_elements.cpp`, 5 of 5 rows fail; the
  log shows what each page holds; `tst_f024_more_probes.cpp` and its log, added by the verifier,
  show the nested background, the hidden layer and the three refusals).
- **Why it happens**: `readPagePart` is called for every start element (`document.cpp:618`) and
  asks only `reader.name() == name`; `QXmlStreamReader::name()` is the name without its prefix.
  The refusals: `readElementText()` (`text.cpp:76`, `stroke.cpp:397`) is called with its default,
  `ErrorOnUnexpectedElement`, and `document.cpp:339-341` refuses a known name before any page.
- **Why it cannot wait**: it is the 1.0 reader's behaviour toward files that do not exist yet. Once
  1.0 is out, every later version must avoid these six names everywhere in `document.xml`, also
  inside foreign markup (SVG has `text` and `image`), can never hide or set aside content by
  wrapping it, and can never give a `text` or `stroke` a child element. Layers that can be
  hidden, a bin, groups, alternative content: possible only with a second set of element names
  for strokes, texts and pictures that 1.0 must not show (or in another ZIP entry, which 1.0
  drops on save). That is the price, paid in every later version; it is not a wall.
- **Suggested fix**: read as a tree, in the reader 1.0 ships. Root `QInk` or `MrWriter`; in it
  `title`, `pdf`, `page`; in a page `background` and `layer`; in a layer `stroke`, `image`,
  `text`; anything else, and any element of a namespace other than the root's (see candidate 12:
the root may get one), is skipped with all it holds
  (`skipCurrentElement()`), and the document remembers that something was skipped. What QInk
  writes today and `tests/data/MrWriter.moj` have exactly this nesting; whether an older QInk or
  MrWriter ever wrote elements straight under `page` needs one look at their sources before the
  rule is made strict (if so, the three element names are taken under `page` too); the project's
  own tests hold strokes straight under `page` (`tests/tst_fileformat.cpp:913`, `:916`), so the
  simplest rule accepts the three names under `page` and under `layer`. Decide also what a child
  element inside `text` and `stroke` means to 1.0 and call `readElementText` accordingly
  (`IncludeChildElements` keeps the words of a later rich text, `SkipChildElements` fits a
  stroke). `XmlPieces::cut` already cuts pages only as children of the root. Then write the rule
  down (freeze candidate 1): ODF had `office:process-content` for the same question, whether a
  reader looks inside a foreign element.
- **Test to add**: `tst_fileformat`: the rows of the evidence test; plus one that the files in
  `tests/data` read as before.
- **Related**: F-012 (area 01: the newer file is saved over, unknown content stripped; area 01
  calls F-024 "the same finding", but the two have different causes and fixes: F-012 is the Save
  path and what the model keeps, F-024 is the grammar the reader accepts; fixing either leaves the
  other), F-026, freeze candidate 1, area 01's FF-1, CLAUDE.md 6.4. No ADR chose the flat reading.
- **Format impact**: yes (no change to what is written; the grammar readers accept is part of
  what is frozen).
- **Verification**: read `document.cpp:61-64`, `:328-456`, `:459-492`, `:565-643` and the two
  `fromXml`; rebuilt and re-ran the test (5 of 5 rows fail as described); added probes for the
  nested `<background>`, a hidden second layer and child elements inside `text` and `stroke`
  (the last refuse the whole file). It is a defect of its own beside F-012. Severity high kept
  under the clause "a file-format mistake that cannot be fixed after the 1.0 freeze": no file
  that exists today is harmed, and a later version can route around it with new element names,
  so by harm to today's user alone it would be medium (a judgement the main session may revisit).
- **Fix group**: G-05

### F-004 · high · Untrusted input · A crafted .xopp makes QInk read any PDF on the disk and put it into what the user saves and sends back

- **Where**: `src/core/formats/xopp.cpp:447` (`pdfCandidates`), `:466` (`placePdf`); the notice that never mentions it: `src/app/ui/mainwindow.cpp:1553` (`xoppLossMessage`)
- **Status**: proven (test)
- **What is wrong**: the `filename` of a `.xopp`'s `<background type="pdf">` is followed wherever it points: an absolute path, or a relative one with `../`. The PDF found there is read whole and becomes part of the document, with no question and no notice. From then on its bytes are in every `.qink` saved (`pdfs/<sha256>.pdf`) and in the `.bg.pdf` written beside an exported `.xopp` (both tested); by the code, Export PDF also writes the pages of it that the document shows (not tested).
- **How it fails**: an attacker sends `homework.xopp` whose page 1 has `filename="/home/victim/Documents/payroll.pdf"` (or `../Documents/payroll.pdf`) and makes the page easy to miss: a late page of a long document, or a picture laid over it (elements are drawn over the background). The victim imports it, writes the answers, saves as `.qink` (the only format QInk saves) and sends the file back. The attacker unzips `pdfs/*.pdf` and has the victim's PDF, all of its pages. The victim saw nothing: the import reports zero losses when the PDF is found. Only PDFs are taken (anything poppler opens), and the attacker must know or guess the path.
- **Evidence**: `review/evidence/F-004/` (`tst_f004_xopp_reads_local_pdf.cpp`, both rows fail: "Documents/payroll.pdf is inside the saved .qink, byte for byte, and the user was told nothing"). **Reasoned only, never run (it needs Windows; nothing in this review ran there):** on Windows `filename="\\host\share\x.pdf"` (or `//host/share/x.pdf`) is an absolute UNC path, so `pdfCandidates` passes it on as it is and `QFileInfo(candidate).isFile()` at `xopp.cpp:480` asks the system for the file's attributes, which makes Windows open an SMB connection to `host` and offer the user's NTLM credentials. If that holds, importing the file is enough: no save, no sending back. Somebody with a Windows machine should confirm it before it is relied on or dismissed.
- **Why it happens**: `candidates.append(QFileInfo(named).isRelative() ? folder + '/' + named : named);` then `opened = Pdf::openFile(candidate, prompt, progress);` and `setPdf(opened.source, pdfPage)`. ADR 0034 decided that the PDF is looked for "where the .xopp names it or beside it", as Xournal++ does. But Xournal++ only *shows* such a PDF and writes its path back; QInk *copies* it into the document (ADR 0034: PDFs are kept inside the `.qink`). The two decisions together turn a display path into a file-copy primitive, and neither ADR weighs that. `tst_xopp` (`importFindsThePdfWhereNamed`) tests the absolute path as wanted behaviour.
- **Suggested fix**: decide by where the PDF lies. Beside the `.xopp` or below its folder (and `domain="attach"`): take it as now. Anywhere else (absolute path outside that folder, any path with `..`, and on Windows any UNC path, which must not even be probed): ask on the main thread before reading it, naming the full path and saying that the PDF will be copied into the document ("This Xournal++ document is drawn on /home/…/payroll.pdf. Use it? It becomes part of the document."), the way the password prompt is already passed down (ADR 0035). Declined: the pages come in blank, as when the PDF is missing. Other option, weaker: keep following the path but always say after the import which PDF was copied in.
- **Test to add**: the evidence test, in `tst_xopp`: a PDF outside the `.xopp`'s folder, named absolutely and by `../`, is not in the imported document unless the prompt said yes; plus a row that a PDF below the folder still comes in without a question.
- **Related**: ADR 0034, ADR 0009, F-007, manual line 153 ("opens with its PDF if the PDF is where the document says" does not say the PDF is copied in).
- **Format impact**: no.
- **Verification**: holds, severity kept. Read `xopp.cpp:447-497` and the import path (`mainwindow.cpp:1259-1279`: no question, no notice when the PDF is found); rebuilt and re-ran the evidence test: both rows fail as described (the PDF's bytes are in `pdfs/<sha256>.pdf` of the saved `.qink` and in `<name>.xopp.bg.pdf` of the export, zero notices). ADR 0034 line 67 and the manual do choose "where the `.xopp` names it", so following the path is decided behaviour; what no ADR weighs is that QInk then copies the whole PDF into the document. Compared with Xournal++'s source (xournalpp master `3d18ea0`, `LoadHandler::getAbsoluteFilepath` and `SaveHandler.cpp:313-352`): it resolves absolute and relative names exactly as QInk does, but on saving writes the path back and copies the PDF only for `domain="attach"`; so honest files name PDFs anywhere on the disk as a matter of course, and the question in the suggested fix will be an ordinary step of many imports, not a rare warning: word it so. High is kept because a crafted file that takes a private document out of the machine is no milder than the crafted-file crash the scale puts at high, but it needs a known path, a PDF without a password, a page the victim overlooks and a file sent back: the main session may reasonably settle on medium. The Windows UNC variant is reasoning only (see Evidence); Export PDF was not tested either.
- **Fix group**: G-03

### F-005 · high · Untrusted input · An imported .xoj can be saved as a .qink that QInk then refuses to open

- **Where**: `src/core/model/document.cpp:176-190` (`loadXOJ` builds the stroke), `:405` (the reader refuses it); `src/core/model/stroke.cpp:369` (`fromXml`) and `toXml` write and read both lists as they are
- **Status**: proven (test)
- **What is wrong**: the `.xoj` importer accepts strokes whose number of widths differs from the number of points (it only pads when there are too few) and strokes with no points at all. Saving writes them as they are. The `.qink` reader refuses a whole file as soon as one stroke has `pressures.size() != points.size()`.
- **How it fails**: the user imports a `.xoj` with one such stroke (`width="1.41 1.00 2.00"` with two points is enough; an empty `<stroke>` too), works on it, saves: saving succeeds. The next time, "Couldn't open file". Every recovery copy of that work is read by the same reader, so they do not open either. The notes are in the file but QInk cannot get at them; the user would have to repair the XML by hand. Xournal itself writes one width per point, so its own files are safe; the risk is files from other programs that write `.xoj`, damaged files, and files made on purpose.
- **Evidence**: `review/evidence/F-005/` (`tst_f005_xoj_unopenable.cpp`, both rows fail: "QInk refuses to open the .qink file it has just saved").
- **Why it happens**: `loadXOJ` appends one pressure per entry of the `width` list, then `while (newStroke.points.size() > newStroke.pressures.size()) pressures.append(1.0);`: nothing cuts a list that is too long, and nothing drops a stroke without points. `readPagePart` then has `if (newStroke.pressures.size() != newStroke.points.size()) { return false; }`. There is no rule that what `saveQInk` writes, `loadQInk` reads. (A `<stroke>` without `width` gives `penWidth` 0 and a first pressure of `0/0 = NaN`, which is saved and read back as `nan`.)
- **Suggested fix**: three places, all small. (1) The importer normalises: cut or pad the pressures to the points, drop strokes with no points, a width that is not a positive finite number falls back to a default. (2) The `.qink` reader repairs instead of refusing: a stroke with a wrong pressure count is read with its pressures cut or padded (or dropped), and the user is told once that the file was repaired, as for `.xopp` losses. One bad stroke should never cost the whole notebook. (3) `Stroke::toXml` or `Page::appendElement` asserts the invariant, so that a stroke of this kind made anywhere in the program is caught where it is made.
- **Test to add**: the evidence test in `tst_fileformat`; and a general one there: for every importer (`.xoj`, `.xopp`, PDF, clipboard), what is imported, saved and opened again is equal to what was imported.
- **Related**: F-016 and F-025 (the same pattern: saving writes what opening refuses), F-006, CLAUDE.md section 6 rule 4 (file format stability).
- **Format impact**: no (the format already says one pressure per point; the readers and writers must hold to it).
- **Verification**: holds, severity kept. Read `document.cpp:167-190` and `:402-407`: the importer only pads, nothing between import and save repairs the stroke, and the reader refuses the file at line 405; File > Import reaches it directly (`mainwindow.cpp:1270`). Rebuilt and re-ran the evidence test: both rows fail as described. Honest files are safe by the arithmetic (a nominal width plus one width for each further point gives exactly one pressure a point), but Xournal++'s own reader carries code for "wrong count of points/pressures", so such files do exist; with one of them the user's work after the import is in a file QInk will not open, which is data loss in an unusual but realistic situation.
- **Fix group**: G-04

### F-006 · high · Untrusted input · A file of 200 bytes can ask for a page of any size: gigabytes of memory, or the program ends

- **Where**: `src/core/model/page.cpp:103-126` (`pixelWidth`, `pixelHeight`, `setWidth`, `setHeight`), `src/core/model/document.cpp:71` (`.qink`, `.xoj`, clipboard), `src/core/formats/xopp.cpp:296` (`.xopp`), `src/core/formats/pdfreader.cpp:64` and `src/app/ui/mainwindow.cpp:1298` (PDF page sizes), `src/core/model/pagebackground.cpp:59` (`indexBounds`) and its dotted paper, `src/app/canvas/pagerenderer.cpp:179` and `:645` (whole-page buffers)
- **Status**: proven (test); the undefined behaviour proven (ASan build, UBSan report)
- **What is wrong**: a page's width and height are taken from the file with one check, `> 0`. So `300000`, `1e300` and `inf` are all page sizes (QInk's number reader accepts "inf" and "nan"). Everything after that trusts the size: the canvas draws each visible page whole into buffers of page size x zoom, the patterned papers loop over or list every line and dot of the page, and `pixelWidth()` converts the product to `int` without a range check.
- **How it fails**: (a) a 188-byte `.qink` or a 677-byte PDF with one page of 595 x 60000 points: the window takes 1.1 GB (measured); with 300000 points, 5.4 GB and 3 s of frozen window (measured). (b) a 200-byte `.qink` with a page of 60000 x 60000 points of dotted paper, spacing 1 point: the paper code lists 3.6e9 dots before drawing, and the program ends with `std::bad_alloc` (SIGABRT, measured under a 5 GB cap) or is killed by the system, taking every open QInk window's unsaved work with it. (c) `width="inf"` or `1e300`: `static_cast<int>(std::ceil(inf))`, undefined behaviour (UBSan: `page.cpp:105:29: runtime error: inf is outside the range of representable values of type 'int'`); on x86-64 the result is INT_MIN, the canvas gets size 0 x 0 and the document shows nothing. The same page arrives through `.xoj`, `.xopp` (finite values only), a PDF's MediaBox, the clipboard formats and the Saved tab's files.
- **Evidence**: `review/evidence/F-006/` (`tst_f006_page_size_core.cpp`: 10 rows fail; `tst_f006_page_size_app.cpp`: 2 rows fail, a third row ends the program and runs only on request under `ulimit -v`).
- **Why it happens**: `void Page::setWidth(qreal width) { if (width > 0) { m_width = width; …` and `return static_cast<int>(std::ceil(m_width * zoom * devicePixelRatio));`. In `pagerenderer.cpp`, `QPixmap pixmap(page.pixelWidth(…), page.pixelHeight(…))` and `QImage image(size, …)` are the whole page; the 256 MB budget only covers pages kept beyond the visible ones. ADR 0036's estimate counts bytes of XML and attachments, so a page size never enters it. In `xopp.cpp:298`, `if (!(page.width() > 0 && page.height() > 0)) return false;` can never be true, because `setWidth` has already ignored the bad value and kept A4: the comment above it ("false if it has no usable size") describes a check that does not exist.
- **Suggested fix**: one bound, in one place. `Page::setWidth/setHeight` (or a `Page::validSize()` the readers call) accept only finite sizes between a minimum (say 1 point) and a maximum, and every reader refuses or clamps outside it. 14400 points (200 inches) is the PDF specification's own limit for a page without `UserUnit` and far above any paper; if long "scroll" pages are wanted, the bound can be higher only once the canvas stops drawing whole pages (tiles, or buffers clipped to the viewport). Independently: `pixelWidth/pixelHeight` clamp before the cast; `PageBackground` clips its lists to the painter's clip rectangle and refuses a spacing that would give more than some thousands of lines a page; the page-settings dialog gets the same bound.
- **Test to add**: the two evidence tests (core half in `tst_fileformat`, window half in `tst_commands`), plus rows for the clipboard formats in `tst_fileformat` and for a PDF with a 300000-point MediaBox in `tst_pdf`.
- **Related**: ADR 0036 (the estimate does not see page sizes), ADR 0031, F-005; Canvas area (whole-page buffers: an ordinary A4 page at zoom 10 on a 2x display is already about 800 MB a buffer).
- **Format impact**: yes, small: the format notes should state the allowed range of `width` and `height` (and that numbers are finite decimals) before 1.0 freezes them. See FZ-1 below.
- **Verification**: holds, severity kept (high), one finding is the right shape. Re-ran every part. Core test: all 10 rows fail; `.qink`, `.xoj` and `.xopp` all take `inf`/`1e300`/`300000` as a page height. Window test under a memory cap: a 188-byte `.qink` and a 677-byte PDF each made the window reach ~1.1-1.3 GiB (the memory grows with the height; the reviewer's 5.4 GB at 300000 is consistent). Dotted-paper row under `ulimit -v 1500000`: `terminate called after throwing an instance of 'std::bad_alloc'`, SIGABRT (exit 134) in ~4 s. UBSan: `page.cpp:105:29 inf is outside the range of representable values of type 'int'`, and an inf page in a real window also gave `pagelayout.cpp:31:26` and several `qrect.h` signed-integer overflows (so the UB spreads past `page.cpp`). The three effects share one root cause -- a page's size is taken from the file with only `> 0` -- and a single `Page::validSize()` bound closes all three (the dotted abort too: the whole-page draw passes no clip region, so clipping does not help a genuinely huge page; the bound does). Keep as one finding; the `pixelWidth/Height` clamp and a per-page dot/line cap are cheap extra guards, not separate findings. Reachable from File > Open and Import (`mainwindow.cpp:1270`) and from any PDF's MediaBox.
- **Fix group**: G-04

### F-040 · high · Untrusted input · A crafted file's embedded SVG reads a local image by path into what the user saves and sends back

- **Where**: `src/core/model/image.cpp:96-111` (`Image::loadFromData`: `QImageReader` with no fixed format, so an SVG picture is rendered by the `qsvg` plugin), reached from `.qink` entries and inline pictures (`document.cpp:414-440`), `.xopp` pictures and the clipboard; the plugin ships because `QInkApp` links `Qt6::Svg` (`CMakeLists.txt:268`)
- **Status**: proven (test)
- **What is wrong**: a picture in a document is decoded with no format given, so a picture entry named `images/x.png` that is really SVG is handed to QtSvg. An SVG `<image xlink:href="…">` (or the SVG 2 `href`) pointing at an absolute path on the victim's disk makes QtSvg open that local file and draw it into the rendered picture. The picture then holds the file's pixels, and saving writes them into the `.qink` (and an exported `.xopp`'s picture) as PNG. This is the same exfiltration shape as F-004, by a different route: no PDF, no `.xopp` path handling, just a picture in any document QInk reads.
- **How it fails**: an attacker sends `notes.qink` whose one picture is a 300-byte SVG with `href="/home/victim/Pictures/private.png"`, laid somewhere easy to miss. The victim opens it (the private image is read and rendered into the picture, silently), adds to the document, saves and sends it back. The attacker unzips `images/*.png` and has the victim's picture. Only image files render usefully (a text file would not), and the attacker must know or guess the path.
- **Evidence**: `review/evidence/F-040/` (`tst_f040_svg_reads_local_file.cpp`, both rows fail: the local file's pixels are in the opened document and in the saved `.qink`). A `file://` URL href was NOT followed by this Qt's plugin; a bare path and the SVG 2 `href` both were. Whether QtSvg fetches a remote `http(s)://` href (an on-open network callout) was not tested here (no network) and should be checked before 1.0.
- **Why it happens**: `QImageReader reader(&buffer); … const QImage image = reader.read();` picks the decoder by signature, and the `qsvg` image-format plugin (from the linked `qtsvg`) renders the SVG, hrefs and all. QInk needs no SVG picture support in documents at all; it only writes PNG and JPEG.
- **Suggested fix**: F-017's fix closes this: read a document's pictures only as PNG or JPEG by signature, so an SVG is never rendered. If SVG pictures are ever wanted, they must be rendered with external references disabled.
- **Test to add**: the evidence test in `tst_fileformat`, and the same for a `.xopp` picture in `tst_xopp`.
- **Related**: F-017 (same root cause: documents are decoded by any installed plugin; its fix closes this), F-004 (same exfiltration shape, via a PDF path; rated high), F-021 and F-016 (an SVG is also a pixel bomb: 627 bytes decode to a 244 MiB picture here), ADR 0031.
- **Format impact**: yes (part of FZ-2: "PNG or JPEG only").
- **Verification**: found by verifier v02 while checking F-017's untested SVG case; proven by the evidence test on the prebuilt GCC build. Rated medium (below F-004's high) because it exfiltrates only image files and F-017's one-line fix removes it; the main session may align it with F-004 at high, since it is the same "a crafted file takes a private file off the disk into what the user sends back" and needs no save-side trick beyond the victim returning the file. Second check (main session, since the finder was the verifier): the evidence test was built and run again by the main session on the GCC Debug build; both rows fail as the README shows, and `Image::loadFromData` (`src/core/model/image.cpp:96-103`) sets no format on its `QImageReader`. Severity raised to high by the main session to match F-004: the same reach (a file the victim opens, saves and sends back carries a local file out), and the picture can be put where the victim does not see it.
- **Fix group**: G-03 (after F-017)

### F-041 · high · Threads · Writing a save or a recovery copy changes the strokes the window is still using: a stroke can end up pointing into freed memory, and two windows of one document writing at once crash

- **Where**: `src/core/model/stroke.cpp:329`, `:347`, `:349` (`Stroke::toXml`), called at
  `src/core/model/document.cpp:777` (`Document::toQInkXml`), on the writer's thread from
  `src/core/formats/recovery.cpp:304` (`Copy::write`) and
  `src/core/formats/recoverywriter.cpp:170` (`Writer::save`); the gap that lets it through:
  `src/core/model/element.h:25` (`toXml` is not `const`) and `src/core/model/page.h:81`
  (`elements()` of a `const Page` hands out elements that are not `const`); the other side:
  `src/core/model/pagelist.cpp:36` (`PageList::edit` copies the page, `page.cpp:37`), `Stroke::paint`
  (`stroke.cpp:61`, `:80`) on the window's thread and on the draw workers; two windows sharing
  pages: `src/app/canvas/widget.cpp:238` (`Widget::cloneFrom`)
- **Status**: proven (ASan)
- **What is wrong**: `Stroke::toXml` reads its points and pressures with QList's non-const
  `operator[]`, which detaches the list (allocates a copy and swaps the stroke's pointers to it)
  whenever the list is shared. The writer thread calls it on the pages of a snapshot, and those are
  the very `Page` and `Stroke` objects the window's document, the draw workers and (after Clone
  Window) another window's writer thread are reading. ADR 0040's rule "a shared page is never
  changed" is broken by the code that the rule was made for.
- **How it fails**: (1) One window. The user writes; a recovery copy starts (3 s after the last
  change, or every 45 s while writing without a pause: `autosave.h:112`), or the user saves. While
  the writer thread turns the snapshot into XML, the next pen lift runs `pages.edit(n)`, which
  finds the page shared and copies it, stroke by stroke. Every stroke drawn since the last write
  shares its lists with the copy its undo command keeps (`commands.cpp:67` appends a clone), so the
  writer is detaching exactly those. If the copy of a stroke's list falls between the two pointer
  writes of the detach, the window's new page gets a stroke with the header of one buffer and the
  data pointer of another. What the user then sees depends on which way it tore (both seen in
  the evidence): (a) header of the undo command's buffer, data in the buffer the writer just
  made for the snapshot's stroke. The stroke looks right until the snapshot is freed after the
  write; from then on it points into freed memory, and painting it draws whatever the allocator
  put there. At the next recovery copy or save the writer detaches it again, and Qt works out
  the new buffer's size from the distance between the two unrelated blocks: the allocation
  fails or has a negative size, and QInk **crashes while writing** (a copy to a null pointer; in
  a build with assertions Qt's `this->isMutable() || b == e`, seen in the evidence). The file is
  not touched by that crash (the data is made before the file is replaced), so what is lost is
  the work since the last recovery copy. If the two blocks happen to lie close together, the
  allocation succeeds instead and the freed memory's content is copied into the stroke and
  **written into the recovery copy and the saved file** as its coordinates; the reader takes
  any numbers (`Stroke::fromXml` checks nothing, F-018), so the stroke the user drew is replaced
  by garbage for good. (b) header of the writer's new buffer, data in the undo command's
  buffer: nothing shows while the undo command lives (the undo stack has no limit and is
  cleared only with the document), but the stroke stays torn through every later page copy, and
  the first write that finds it shared crashes as in (a). The odds: the window for the tear is
  a few nanoseconds per stroke, and the pen must lift while the writer is on the page being
  written on. Measured with one write and one edit per round, the edit falling into the write
  of a page of 200 shared strokes: one round in about 1,400 to 6,000 is lost
  (`tst_one_write_one_edit`). In the application the pen lift must also fall into the
  milliseconds the writer spends on that page, so one write in something like a million; over
  months of daily use by many users it will happen to some of them, with nothing they can do to
  avoid it, and it cannot be reproduced afterwards. The reviewer's stress test, where both
  sides do nothing else, loses the race within 59 to 50,719 page copies (under 1 ms to 406 ms).
  (2) Two windows of one document (File > Clone Window,
  Ctrl+Shift+C): both documents hold the same pages, and each window has its own writer thread.
  When both write the same not-yet-detached strokes at once, two threads detach one list: the
  evidence program ends with a heap-use-after-free under ASan and with SIGABRT or SIGSEGV
  without a sanitizer, in its first round, every run. In the application the two writes must
  reach the same stroke at the same moment, which the windows' separate idle timers make rare.
  (3) Draw workers, the window's own painting and the PDF and Xournal++ exports read these
  strokes while the writer swaps their pointers (TSan reports `Stroke::paint` against
  `Stroke::toXml`); no pen lift is needed for this one, only a page being drawn while it is
  written. Where `paint` reads the pointer once per point (`points.at(i)`) it gets the old or
  the new buffer, both alive, and nothing shows. Where it takes begin and end separately
  (`stroke.cpp:42` `pressures.cbegin(), pressures.cend()`, and the range-for loops over `points`
  at `:104`, `:149`, `:284`: see-through, flat-ended and filled strokes) a build that loads the
  pointer twice can pair the begin of one buffer with the end of the other and run through
  foreign memory. By reading only; not seen in a run.
  (4) Without any
  thread: every write gives each stroke drawn since the last one a second copy of its points
  (the sharing with the undo stack is lost), so memory for the session's ink doubles.
- **Evidence**: `review/evidence/F-041/`. `tst_save_races_with_editing.cpp`: a test without
  threads that fails today (`toQInkXml()` on a `const` snapshot changes the strokes' buffers), and
  two that TSan reports on, one through the real `Recovery::Writer` (`tsan-report.txt`: 25 TSan
  reports, Qt itself built with TSan; first pair: write in `Stroke::toXml stroke.cpp:347` under
  `Document::toQInkXml` on the writing thread, read in `Stroke::clone` under `Page::Page(const
  Page &)` under `PageList::edit pagelist.cpp:36` on the main thread).
  `tst_torn_stroke_copy.cpp`: the stress test; `asan-report.txt` is its heap-use-after-free.
  `tst_two_windows_write.cpp` with `asan-report-two-writers.txt` and
  `plain-run-two-writers.txt`. `tst_one_write_one_edit.cpp` with `one-write-one-edit-runs.txt`
  (added by the verifier): one write and one edit per round, as the application does them, then
  the next write; torn strokes in about one round of a few thousand, and the crash in the write
  that follows. Commands in the README.
- **Why it happens**: `at = QInkDoc::NumberText::write(at, this->pressures[k], 6);` and
  `this->points[k].x()` in a member function that is not `const`: `QList::operator[](qsizetype)`
  calls `detach()`. `Document::toQInkXml() const` reaches it with
  `for (auto &element : pages[i].elements()) { ... element->toXml(writer); }`: the vector of
  `std::unique_ptr<Element>` is `const`, the elements it points to are not, so the compiler says
  nothing. `Text::toXml` and `Image::toXml` are also not `const` but only read.
- **Suggested fix**: make `Element::toXml` `const` (in `Stroke`, read with `at()` or
  `constData()`); this one change removes all four effects. To make the rule hold by itself, as
  ADR 0040 claims ("the compiler makes every change go through `edit`"), let a `const Page` give
  out only `const Element` (an accessor returning `const Element &` per index or a range of
  `const Element *`, with the non-const one kept for `Page`'s own editing functions), and make
  `Element::containedInPolygon` `const` too (it only reads). Other option, weaker: have the writer
  work on a deep copy; it costs the memory and time ADR 0040 was written to save. Checked by the
  verifier: `toXml` is called only from `Document::toQInkXml` (`document.cpp:773`, `:777`), and
  `Text::toXml` and `Image::toXml` compile as `const` unchanged (they call only `const`
  functions; `Image::fileData()` is `const` and locks its cache). No second detaching read was
  found: every other `[]`, `first()`, `last()` on a stroke's `points` and `pressures` in `src/`
  is in a `const` function (`stroke.cpp:27`, `:43`, `:118`), through a `const Stroke`
  (`erasertool.cpp:92`, `pagerenderer.cpp:717`, `xopp.cpp:572`) or on a tool's own or a local
  stroke, and the only non-const casts of a shared page's elements are `document.cpp:765` (an
  `Image`, read only) and `texttool.cpp:73` (a type test).
- **Test to add**: `writingADocumentLeavesItsStrokesAlone` from the evidence in `tst_model` (or
  `tst_fileformat`): after `toQInkXml()` on a copy of a document whose strokes share their lists,
  each stroke's `points.constData()` and `pressures.constData()` are what they were. It fails now
  and passes after the fix, with no thread and no sanitizer needed. The two TSan tests belong in
  `tst_recovery` for the sanitizer job.
- **Related**: ADR 0040 (its two guarantees: "nothing but the dirty rect is written through a
  shared page" and "the compiler makes every change go through `edit`"), ADR 0032 and 0033 (the
  snapshot is "the cost of a copy of the page list"), CLAUDE.md section 4 (value semantics for
  model objects). F-018 (the reader accepts any number, so a torn stroke's garbage is read back
  as it was written). No duplicate in the other area files.
- **Format impact**: no
- **Verification**: holds, severity kept (high: a data race and use-after-free in normal use,
  with small odds per write). Read `stroke.cpp`, `element.h`, `page.h`, `pagelist.cpp`,
  `document.cpp:763-778`, `recoverywriter.cpp`, `recovery.cpp:288-310`, `widget.cpp:238` and Qt's
  `QArrayDataPointer` (copy, `swap`, `allocateGrow`): the detach is on the `Stroke` the window's
  page holds, not on a private copy, because the snapshot shares the `Page` object. Rebuilt and
  re-ran all three evidence programs (no-thread test fails at line 84; torn copy after 59 page
  copies without a sanitizer and heap-use-after-free under ASan; two writers:
  heap-use-after-free freed in `Stroke::toXml`; 25 TSan reports with the instrumented Qt). The
  stress tests call only what the application calls but repeat it and, for the two writers,
  start both in the same instant; so I added `tst_one_write_one_edit` (one write, one edit per
  round), which also loses the race and showed the crash in the following write. Corrected:
  what a tear leads to (mostly a crash at the next write, a garbage stroke in the file only when
  the blocks lie close), the odds, and effect (3). Not shown in a run: garbage actually written
  to a file, and effect (3)'s torn begin/end.
- **Fix group**: G-09

### F-044 · high · Tools · Select All or Paste pressed while the pen is down makes the page's ink vanish, and the next lasso (or Select All) throws it away

- **Where**: `src/app/canvas/widget.cpp:2211` (`selectAll`), `:2276` (`pasteSelection`), `:2330` (`pasteSelectionAt`),
  `:2525` (`dropEvent`), `:1796` (`letGoSelection`), `:814` (`snapshot`); `src/app/canvas/tools/pentool.cpp:175`;
  `src/app/canvas/tools/selecttool.cpp:33` and `:95`; `src/core/editing/commands.cpp:141`
- **Status**: proven (test)
- **What is wrong**: Select All, Paste, Paste Image and Paste Text act at once whatever the canvas is doing. When one
  arrives while a gesture is under way (pen or mouse button down), the gesture's end overwrites the canvas state, and
  the canvas and the editor disagree about whether a selection exists. Elements held by a selection the canvas does
  not know of are not painted, cannot be grabbed, and are dropped from the document by the next press of a select
  tool or the next Select All.
- **How it fails**: All through the real shortcuts on a real main window, pen held down:
  1. Two strokes on a page. Start a third and press Ctrl+A before lifting the pen. At pen-up the two earlier strokes
     disappear (canvas IDLE, the editor's selection holds them). Save at this moment still writes all three, so the
     ink is hidden, not yet lost. Now use Select (a lasso, a tap or a rectangle anywhere) or press Ctrl+A again: the
     two strokes leave the document, and Save writes 1 element instead of 3. Only Undo brings them back (twice; four
     times after the second Ctrl+A), and nothing tells the user so; once the file is saved and the window closed
     they are gone.
  2. With the Select tool, start a lasso and press Ctrl+A before lifting the pen (a natural change of mind): at pen-up
     the page is empty on the screen; lasso again where the ink was, and Save writes 0 elements. One Undo brings them back.
  3. Drag a selection and press Ctrl+A while dragging, with other ink on the page: the elements being dragged are
     dropped at once (the new selection is assigned over them); Save writes the page without them.
  4. Ctrl+V, or a tap on the toolbar's Paste button, while the pen draws: the pasted copy ends in the unseen selection.
  5. With the unseen selection on the last page, delete that page: the next Save or recovery copy throws
     `std::out_of_range` out of `Widget::snapshot()` (`PageList::edit` uses `at()`); nothing catches it, so the
     application ends, with the work since the last save or recovery copy.
  The shortcut reaches the action because Select All is always enabled and Paste is enabled whenever the clipboard
  has something; Qt delivers key shortcuts while a pointer button is held. Delete and Cut do **not** arrive this way:
  `MainWindow::updateEditActions` (`mainwindow.cpp:2100`) disables them whenever the canvas is not SELECTED, so
  `Widget::deleteSlot()` and `cut()`, which check nothing themselves, are only a latent hole.
- **Evidence**: `review/evidence/F-044/`. `tst_f044_mainwindow.cpp` (`observed-mainwindow.log`) drives a `MainWindow`
  with tablet events and key events and shows cases 1 to 5 (10 of its 15 functions fail; the Delete case passes).
  `tst_f044.cpp` (`observed.log`) is the reviewer's first proof, calling the `Widget` slots directly.
- **Why it happens**: `Widget::selectAll()` only refuses while TEXTING, `pasteSelection()` likewise; `MainWindow`
  connects the actions straight to them (`mainwindow.cpp:423`, `:435`). The command lifts the elements and
  `selectionShown(true)` sets SELECTED, but the gesture is still the pen's, whose `release()` ends with
  `m_host.setCurrentState(CanvasState::IDLE)` (the select tool's `release()` does the same when its lasso finds
  nothing, which is always the case once Select All has lifted everything). `letGoSelection()` and `paintEvent()` go
  by the canvas state, `snapshot()` by `m_editor.isSelectionShown()`. `SelectTool::press()` then does
  `m_host.editor().selection() = newSelection;`, and `CreateSelectionCommand::redo()` does
  `m_editor->selection() = m_selection;`, over the selection that still holds the elements.
  `Widget::undo()`/`redo()` already refuse outside IDLE and SELECTED; these actions have no such guard (and the
  erasers and the hand keep the state IDLE during their gestures, so a state check alone is not enough).
- **Suggested fix**: End the gesture before the action, as `setCurrentTool()` and `finishEditing()` already do
  (`endGesture()`; its comment: "a shortcut pressed while drawing, or a pen release the system never delivered"):
  in `selectAll()`, `pasteSelection()`, `pasteSelectionAt()`, `dropEvent()`, and for safety `cut()` and
  `deleteSlot()`. Ending is better than refusing: when a pen release was lost (the case the code already plans for
  on Wayland) a refused Ctrl+A would do nothing until the next press. For the erasers this also closes their undo
  macro before the selection command is pushed into it. Independently, close the hole from the other side: make
  `SelectTool::press()` and `CreateSelectionCommand::redo()` never assign over a shown selection (let it go first,
  `editor.releaseSelection()`), let `letGoSelection()` go by `m_editor.isSelectionShown()`, and let `snapshot()`
  check the selection's page number, so that the two states can never disagree silently or throw.
  Actions checked for the same hole and found closed: Undo and Redo (refused outside IDLE and SELECTED; during an
  eraser gesture `QUndoStack` refuses while the eraser's macro is open); adding, removing, moving and duplicating
  pages, page settings, opening a file and saving (`finishEditing()` first); choosing a tool (`endGesture()`); pen
  buttons (ignored during a gesture, `widget.cpp:1121`); Copy, To the Back, Rotate and the pen colour, width and font
  of a selection (need SELECTED). Zoom during a gesture is F-064.
- **Test to add**: `tst_input` (it has the `MainWindow` fixture): the functions of `tst_f044_mainwindow.cpp`: after
  each sequence Save writes every element drawn, and `currentState() == SELECTED` exactly when
  `editor().isSelectionShown()`.
- **Related**: ADR 0011 (editing model), ADR 0014 (canvas tools); F-045, F-064.
- **Format impact**: no
- **Verification**: Code read at every line named; reviewer's test rebuilt and re-run on the plain build (fails as
  described). Because it called `Widget` slots directly, the verifier wrote `tst_f044_mainwindow.cpp`: the real
  Ctrl+A / Ctrl+V key events and a toolbar click on a real `MainWindow` with the tablet pen down reproduce it, and
  showed three things the draft did not have (Ctrl+A during a lasso or a drag; the uncaught exception once the page
  is removed) and two it had wrong (Delete and Cut are disabled during a drag, so that part is unreachable; Save
  straight after pen-up still writes the ink, the loss comes with the next select press or Select All). Kept at
  high: silent loss that Save makes permanent, in a sequence that needs a shortcut pressed while a button is held,
  which is unusual but realistic (most of all the change of mind during a lasso); Undo restores it while the window is open.
- **Fix group**: G-13

<!-- ===== medium ===== -->

### F-012 · medium · Saving and loading · A file from a newer QInk is saved over without a question at save time, what this version does not know is stripped, and the format has no rule for it

- **Where**: `src/app/ui/mainwindow.cpp:2313-2319` (`warnAboutNewerVersion`), `:1162-1181`
  (`saveFile`), `src/core/model/document.cpp:328-456` (`readPagePart`), `:565-643`
- **Status**: proven (test)
- **What is wrong**: the only protection for a file written by a later version is one message at
  open ("... saving it with this version may remove them"). After it Ctrl+S (a reflex) replaces
  the file; unknown elements, unknown attributes, further layers, strokes whose `tool` is not
  `pen`, and unknown ZIP entries are gone, and the file is stamped with this version's
  `docversion`, so nothing tells later that something was removed.
- **How it fails**: a `docversion="8"` file with an `<audio>` element, a second `<layer>` and a
  `tool="marker"` stroke: one box at open, then Save rewrites it; read again it has 2 elements
  and `isFromNewerVersion()` is false. Once 1.1 exists, anyone with 1.0 on a second machine does
  this to their own notes.
- **Evidence**: `review/evidence/F-012/` (`tst_f012_newer_version.cpp`).
- **Why it happens**: `readPagePart` skips what it does not know (and drops `stroke` elements
  with another `tool` without a word), the model keeps nothing of it, and `saveFile` does not
  look at `isFromNewerVersion()`.
- **Suggested fix**: (1) make Save on such a document a Save As (or ask each time), so that the
  original stays. (2) Decide the rule before the freeze, see FF-1: keep unknown elements and
  ZIP entries and write them back, or give the format a "needs at least version N to write"
  mark that 1.0 obeys.
- **Test to add**: `tst_commands`: open a `docversion` 8 file, Save does not replace it without
  a question. `tst_fileformat`: unknown elements survive load and save, if that rule is chosen.
- **Related**: F-024 in `review/areas/14-format-freeze.md` (its twin on the format side, rated
  high there: what is inside an unknown element is read as the page's own ink; not merged
  here), CLAUDE.md 6.4, ADR 0031, ADR 0034 (which counts on the warning at open for
  `docversion` 7 read by older versions), FF-1.
- **Format impact**: yes (if the forward-compatibility rule is added).
- **Verification**: confirmed, severity kept. Read `saveFile`/`saveAs` (no look at
  `isFromNewerVersion()`; its only reader is `showDocument`, `mainwindow.cpp:2302`),
  `readPagePart` and the writer (`document.cpp:720` stamps this version's `docversion`). The
  warning at open is the designed protection and does say that saving may remove things, so
  this is a protection that is too weak, not one that is missing: medium, with Save As as the
  workaround. Re-ran the test (GCC Debug build): one box at open, none at Save, the file
  replaced, 2 elements left, no longer marked as newer.
- **Fix group**: G-02 (after F-024)

### F-013 · medium · Saving and loading · Custom dash patterns are saved as solid lines in `.qink`

- **Where**: `src/core/model/stroke.cpp:306-318` (`toXml`), `src/core/formats/xopp.cpp:115-136`
  (`linePattern` builds them on import)
- **Status**: proven (test)
- **What is wrong**: a stroke's pattern is a free list of dash lengths in the model (the
  Xournal++ import fills it from `style="cust: ..."`), but `.qink` can name only `solid`, `dash`,
  `dashdot` and `dot`; any other pattern is written as `solid`.
- **How it fails**: import a `.xopp` with a custom dash style; it shows dashed. Save as `.qink`
  and open again: the line is solid. Nothing is said, and the import reports no loss.
- **Evidence**: `review/evidence/F-013/` (`tst_f013_custom_dash.cpp`): `{3, 1.5}` comes back as
  `{1, 0}`, directly and through a `.xopp` with `cust: 6 3`.
- **Why it happens**: `Stroke::toXml` compares the pattern with the four known ones and falls
  back to `"solid"`.
- **Suggested fix**: write an unknown pattern as its numbers (for example `style="custom"` with
  `dashes="3 1.5"`) and read it; raise `docversion`. Now is the time, see FF-2.
- **Test to add**: `tst_fileformat`: a stroke with a custom pattern survives save and load;
  `tst_xopp`: a `cust:` style survives `.xopp` → `.qink` → `.xopp`.
- **Related**: F-028 in `review/areas/02-untrusted-input.md` (the same defect, found from the
  import side and verified there as medium; not merged here), F-031, FF-2, ADR 0009.
- **Format impact**: yes.
- **Verification**: confirmed, severity kept (the same as its twin F-028). Read
  `Stroke::toXml` (`stroke.cpp:306-318`: any pattern but the four named ones is written
  `solid`) and `linePattern` (`xopp.cpp:125-133`). QInk's own menus offer only the four named
  patterns (`penpresets.cpp:56-59`), so today a custom pattern comes from a `.xopp` with
  `style="cust: ..."` only, which Xournal++'s menus do not make either; the fix of F-031 would
  make such patterns common. Re-ran both tests (GCC Debug build): `{3, 1.5}` comes back as
  `{1, 0}`.
- **Fix group**: G-05
- **Merged here**: F-028 (the same defect found by another area; see `review/areas/`)

### F-025 · medium · Saving and loading · A document with more than 9,998 different pictures is saved without a word and can never be opened again

- **Where**: `src/core/formats/container.cpp:149-152` and `container.h:31` (the reader's
  `MaxEntries = 10000`); nothing in `Container::build` (`container.cpp:47-114`) or
  `Document::qinkFileData` (`document.cpp:645-694`)
- **Status**: proven (test)
- **What is wrong**: the reader refuses an archive of more than 10,000 entries; the writer writes
  any number. Each different picture and each PDF is one entry, beside `mimetype` and
  `document.xml`.
- **How it fails**: a document grown past 9,998 different pictures: Save works. Opening says only
  that the file could not be opened; the log has "A ZIP archive with more than 10000 entries is
  not read". The work is in the file but QInk will not read it. In the test, 100 pages with 9,999
  pictures of 2 x 2 pixels (3.7 MB) do this; with 9,998 the file opens.
  How an honest user gets there: QInk takes pictures one at a time (a paste,
  `widget.cpp:2363`, or one dropped file, `:2497`; several files dropped together are not taken),
  the same picture used twice is one entry, and a PDF is one entry however many pages it has. So
  it takes 9,999 separate pastes or drops into one document (a notebook of pasted screenshots or
  phone scans kept for years in one file), or one imported `.xopp` that holds as many. Rare. But
  nothing warns on the way, there is no way back once it is saved except a later QInk with a
  higher limit, and (from the code) copies of unsaved work are read by the same reader
  (`document.cpp:234` is its only caller), so they cannot be restored either.
- **Evidence**: `review/evidence/F-025/` (`tst_f025_entry_limit.cpp` and its log).
- **Why it happens**: the limit was set against crafted files (ADR 0031 lines 54-55, "Against
  crafted files ...: at most 10,000 entries", with no reason given for the number; kept by
  ADR 0036 line 86) and only on the reading side. Neither ADR says that QInk may write what it
  will not read: the limit is a decision, the missing check on the writing side is not. For bytes the writer does measure "as opening will measure it"
  (`document.cpp:666-682`); the entry count was left out.
- **Why it matters for the freeze**: the limit is part of the format. A later version that keeps
  one entry per page (ADR 0031 lines 12-13 name "a thumbnail, recordings, attachments" as content
  to come) must stay under what 1.0 accepts, or 1.0 cannot open the file at all; ADR 0034 line 59
  already speaks of a PDF of 17,150 pages (one entry today, more than 10,000 with anything kept
  per page).
- **Suggested fix**: one rule for both sides. Raise the reader's limit to a number no honest
  document reaches (libzip keeps the archive's directory in memory, so the cost grows with the
  number of entries, not with what they hold; not measured here), or count while saving and refuse with a reason, as the size check does. State the number in the
  format's description.
- **Test to add**: `tst_fileformat`: whatever `saveQInk` returns true for, `loadQInk` opens, at the
  entry limit and one past it.
- **Related**: ADR 0031 ("at most 10,000 entries"), ADR 0036, F-016 (area 02, the same shape of
  defect for the picture size limit).
- **Format impact**: yes (the number of entries a reader accepts).
- **Verification**: read `container.cpp:47-114` and `:135-175`, `container.h:31`,
  `document.cpp:645-694`, ADR 0031 and ADR 0036 line 86; rebuilt and re-ran the test (9,998
  pictures open, 9,999 are saved and refused). Medium kept: the way there is long (pictures come
  in one at a time, checked in `widget.cpp`), the effect is the whole document, and the fix is a
  few lines; the freeze side is candidate 5.
- **Fix group**: G-05

### F-016 · medium · Untrusted input · A picture of more than 64 megapixels is saved into a .qink that cannot be opened again

- **Where**: `src/core/model/image.cpp:63-80` (`fileData`: PNG of whatever the picture is), `:96-111` (`loadFromData`: `QImageReader` with its default limit), `src/core/model/document.cpp:429` (one picture that cannot be decoded refuses the file); the ways in without the reader: `src/core/editing/editor.cpp:137` (`imageSelection`), `src/app/canvas/widget.cpp:2540` (dropped image data)
- **Status**: proven (test) for "the document holds such a picture, saving succeeds, the saved file does not open"; how such a picture gets in on each platform is reasoned, not tested (below)
- **What is wrong**: `QImageReader` refuses any picture whose pixels need more than 256 MB (64 megapixels at 4 bytes; an A3 sheet scanned at 600 dpi is 69.6). QInk never sets or checks this limit. A picture that is already a `QImage` (pasted or dropped as image data) enters the document without passing the reader, saving writes it as PNG without complaint, and opening then fails on that PNG, and with it on the whole file.
- **How it fails**: the document holds one 8200 x 8200 picture. Save: a 217 KB `.qink`, no warning. Open: Qt logs "Rejecting image as it exceeds the current allocation limit of 256 megabytes", `loadQInk` returns false, the window says "Couldn't open file". Everything else in the notebook is locked in with it; recovery copies are read the same way. Ways in: (1) image data from the clipboard or a drag, where the platform hands Qt a ready image; on X11, Wayland and Windows Qt itself decodes clipboard pictures with the same reader, so the limit probably stops them there, on macOS probably not (not tested on any real platform; offscreen passes the `QImage` through). (2) A `.moj` or `.qink` written where the limit was different: Qt 5 had none, and `QT_IMAGEIO_MAXALLOC` changes it, so an old MrWriter notebook with a large scan, or a file from a machine with the variable set, is refused. CLAUDE.md promises to keep opening `.moj`.
- **Evidence**: `review/evidence/F-016/` (`tst_f016_big_picture.cpp`: "QInk refuses to open the .qink file it has just saved").
- **Why it happens**: `QImageReader reader(&buffer); … const QImage image = reader.read(); if (image.isNull()) return false;` and in `readPagePart`, `if (!data || !newImage.loadFromData(*data)) { … return false; }`. Nothing on the way in (`element.m_image = image;`) or on the way out (`m_image.save(&buffer, "PNG")`) knows about the limit.
- **Suggested fix**: make the limit QInk's own and the same in both directions. Choose the largest picture QInk supports, set it on every reader (`QImageReader::setAllocationLimit`, a process-wide setting, once at start) and check it where a picture enters (paste, drop, import): a larger one is scaled down or refused with a message. Independently, a picture that cannot be decoded should cost that picture, not the file: open the document with a placeholder and say so (see Design notes).
- **Test to add**: the evidence test in `tst_fileformat`; in `tst_commands`, pasting an image past the limit either scales it or tells the user, and what is saved opens.
- **Related**: F-005, F-025 (saving writes what opening refuses), F-020, F-021, ADR 0031.
- **Format impact**: yes, small: the format notes should say how large a picture may be.
- **Verification**: holds for the main case, severity kept (medium); one claim corrected. Re-ran the evidence test: an 8200x8200 picture in a document saves to a 217 KB `.qink` that `loadQInk` then refuses ("Rejecting image as it exceeds the current allocation limit of 256 megabytes"). The refusal path is the container-entry picture (`readPagePart`, `document.cpp:429`: `!newImage.loadFromData(*data)` returns false for the whole file), which is what `saveQInk` writes today (docversion 7). CORRECTION: the "old .moj is refused" claim is wrong -- I tested the inline base64 path (`Image::fromXml`, docversion <= 5) with the limit lowered to 1 MB: the file OPENS and the oversized picture is silently dropped (`fromXml` ignores `loadFromData`'s result, the empty picture is then left out on save), so a `.moj`/old `.qink` with a scan past the limit loses the scan without warning rather than refusing to open. Both are bugs; the fixer should handle both the entry path (refuses the file) and the inline path (silent loss). Reachable via paste/drop of image data (`widget.cpp:2364`, `:2541`) which bypass the reader entirely, as the finding says. Relates to F-040 (SVG is another way past the reader and makes an over-limit picture from a tiny file).
- **Fix group**: G-03 (after F-017)

### F-017 · medium · Untrusted input · Pictures in a file are decoded by every image plugin Qt has, not only PNG and JPEG

- **Where**: `src/core/model/image.cpp:96-111` (`Image::loadFromData`), reached from `.qink` entries and inline pictures (`document.cpp:414-440`), `.xopp` pictures (`xopp.cpp`, `readImage`), the clipboard formats and the Saved tab's files
- **Status**: proven (test)
- **What is wrong**: QInk writes PNG and JPEG only, and the entry is always named `.png` or `.jpg`. But it reads a picture by giving the bytes to `QImageReader` with no format, so Qt picks any decoder it has by the bytes' own signature. In the review environment that is bmp, cur, gif, icns, ico, pbm, pgm, ppm, svg, svgz, tga, tiff, wbmp, webp, xbm, xpm; on a KDE desktop the kimageformats plugins add about twenty more (PSD, XCF, EXR, RAW, AVIF, HEIF, JXL, …).
- **How it fails**: two ways. (1) Attack surface: a `.qink`, `.xopp` or clipboard from somebody else reaches every one of those decoders, and the whole SVG renderer, through an entry called `images/x.png`. A memory-safety bug in any plugin on the user's system becomes reachable by opening a notes file; QInk needs none of them. (2) Portability, which the format freeze makes permanent: a file with a WebP or TIFF picture opens on a machine that has the plugin and is "Couldn't open file" on one that does not (which plugins a release package carries depends on how it was packaged; I did not check the three packages). After 1.0 such files must keep opening wherever they opened before.
- **Evidence**: `review/evidence/F-017/` (`tst_f017_picture_formats.cpp`: BMP, PPM, XPM and SVG data in `images/a.png` are decoded and the file opens; the test wants PNG and JPEG only). What the SVG renderer does with an SVG that refers to other files was not tested.
- **Why it happens**: `QImageReader reader(&buffer); const QByteArray format = reader.format(); const QImage image = reader.read();`. The comment two lines below ("Other formats may need a plugin that another computer lacks") shows the problem was seen, but only the writing side was restricted.
- **Suggested fix**: look at the first bytes; if they are the PNG signature read with `QImageReader(&buffer, "png")`, if JPEG with `"jpeg"`, anything else is not a picture QInk reads from a document. Dropping a picture file by hand (`loadDropped`) may stay open to more formats, since the user chose that file and the result is saved as PNG.
- **Test to add**: the evidence test in `tst_fileformat`, and the same rows for `.xopp` pictures in `tst_xopp`.
- **Related**: ADR 0031, F-021; `docs/` has no statement of the picture formats (see F-027).
- **Format impact**: yes: the format must say "PNG or JPEG" before 1.0, or every format any Qt can decode is part of `.qink` for good.
- **Verification**: holds, severity kept (medium); the package question is now answered and the SVG case produced a new finding. Re-ran the evidence test: BMP, PPM, XPM and SVG in `images/a.png` all decode and the file opens. Packages (`release.yml`): `QInkApp` links `Qt6::Svg` (`CMakeLists.txt:268`), so `qtsvg` is present and `linuxdeploy-plugin-qt`/`windeployqt`/`macdeployqt` bundle `plugins/imageformats` including `libqsvg`; `install-qt-action` is called with no `modules`, so the `qtimageformats` add-on is NOT installed and `tiff`, `webp`, `tga`, `wbmp`, `icns` plugins do NOT ship, while `svg`, `bmp`, `gif`, `ico`, `xpm`, `pbm/pgm/ppm`, `xbm` (qtbase + qtsvg) DO. So the portability trap is real and concrete: a `.qink` with a WebP or TIFF picture opens on a dev machine (or a KDE desktop) and is "Couldn't open file" in the shipped package, and after the freeze such files must keep their behaviour. The SVG case the reviewer flagged as most important: I tested an SVG that refers to another file and it reads that local file -- see new finding F-040. F-017's fix (read only PNG/JPEG by signature) also closes F-040.
- **Fix group**: G-03

### F-021 · medium · Untrusted input · A .qink of a few KB opens into gigabytes of pixels, and no limit counts them

- **Where**: `src/core/model/document.cpp:414-440` (each named picture decoded once), `src/core/formats/container.cpp:149` (10,000 entries), `src/core/formats/sizelimit.h` (`Size` counts bytes of XML and of entries); ADR 0031 ("Not limited yet: the pixels of many different pictures")
- **Status**: proven (test)
- **What is wrong**: the limits of ADR 0031 and 0036 count bytes: the XML times 7 and the entries as they are. A picture's cost in memory is its pixels, which have nothing to do with its bytes: a one-colour PNG of 7900 x 7900 is about 200 KB and, deflated again in the ZIP, about 2 KB, and takes 238 MiB decoded. The reader's own limit only stops a single picture past 256 MB.
- **How it fails**: a file of 8,925 bytes with four such pictures opens, without a question, into 952 MiB of pixels (measured). Each further picture costs the file 2 KB and the machine 238 MiB; an archive may hold 10,000. Fifty are enough to exhaust a 16 GB laptop: the system swaps, then kills QInk or something else, and every QInk window's unsaved work goes with it. The read threads of ADR 0039 decode several at a time. The same applies to `.xopp` and the older `.qink` with pictures as base64, where the XML is larger but compresses as well.
- **Evidence**: `review/evidence/F-021/` (`tst_f021_pixel_bomb.cpp`: "file: 8925 bytes; pixels held after opening: 952 MiB").
- **Why it happens**: the ADR names it as open. The estimate is made before the pages are read, from sizes the archive lists; pixel sizes are only known from each picture's header.
- **Suggested fix**: count pixels as the pictures are met. `QImageReader::size()` reads the header without decoding: add `width x height x 4` for each distinct picture to a running sum in `PageReading` (it has the lock already) and give the sum to the same `SizeLimit::Gate`: ask past 1 GiB, stop past half the memory. This fits ADR 0036's "counted while unpacking". Cheaper still: also refuse a single picture above a size no note needs.
- **Test to add**: the evidence test in `tst_fileformat` (with the limit lowered through `setAskAboveForTests`, it needs no large pictures at all).
- **Related**: ADR 0031, ADR 0036, ADR 0039, F-006, F-016.
- **Format impact**: no.
- **Verification**: holds, severity kept (medium). Re-ran the evidence test: a 8,925-byte `.qink` with four 7900x7900 single-colour PNGs opens with no question into 952 MiB of pixels; each further picture is ~2 KB in the file and ~238 MiB decoded, and the archive may hold up to 10,000 entries (`container.cpp:149`). ADR 0031 line 107 names "the pixels of many different pictures" as explicitly NOT limited yet, so this is a known gap, not an overlooked guard; the reviewer's suggested `QImageReader::size()` running sum fits ADR 0036's model. Reachable from File > Open.
- **Fix group**: G-03 (after F-017)

### F-034 · medium · Document model and undo · One Undo takes back every move, turn and resize of a selection, not only the last one

- **Where**: `src/core/editing/commands.cpp:209` (`TransformSelectionCommand::mergeWith`), `src/core/editing/commands.h:90` (`id()` is always 1); pushed from `src/app/canvas/tools/selecttool.cpp:194`, `:272`, `:375` and `src/app/canvas/widget.cpp:2481`
- **Status**: proven (test)
- **What is wrong**: every `TransformSelectionCommand` merges with the one before it, whatever it does and whichever gesture it belongs to. All moves, turns and resizes of a selection made one after another therefore become a single undo step.
- **How it fails**: select some writing, drag it into place, lift the pen, then turn it with the handle (or resize it) and get that wrong. Ctrl+Z: the selection is back where it was before the drag, not only unturned. Redo brings back everything, the wrong turn included; there is no way to take back the last gesture alone, the earlier ones must be done again by hand. (Gestures are separate steps only if the document was saved between them, because Qt does not merge at the clean index, or if the selection was let go and taken again.)
- **Evidence**: `review/evidence/F-034/`. `tst_f034_merged_gestures` (core only): a drag, a turn and a resize give 1 undo step, and after one Undo the stroke starts at (100,100), where it began, instead of (300,100). `tst_f034_gestures_on_canvas` (real `Widget`, real pen events): two drags with the pen lifted in between give 1 undo step, and one `Widget::undo()` puts the selection back at 98.59 instead of 198.59.
- **Why it happens**: `mergeWith` only checks the id: `transform *= other.transform; pageNum = other.pageNum; setObsolete(transform.isIdentity() && ...)`. Merging is what makes one drag (a command per pen move) one step and what drops a move that ends where it began (ADR 0030), but nothing tells one gesture from the next: the tool pushes nothing at release.
- **Suggested fix**: merge only within a gesture. For instance give the command a gesture number that the select tool takes at press (`Widget::rotateSelection` takes a new one each time) and let `mergeWith` return false when the numbers differ. The put-back of ADR 0030 stays as it is, since it happens inside the gesture. Pushing one command at release instead would lose that put-back; a macro per gesture would leave an empty macro when the move is dropped.
- **Test to add**: the first evidence test in `tst_editor` (adapted to how gestures are told apart) and the second in `tst_commands`; and one more there: a drag moved back to its start within the gesture still leaves no undo step (ADR 0030).
- **Related**: ADR 0030 (merge and obsolete are described for one drag), ADR 0011. Design note 1.
- **Format impact**: no.
- **Verification**: holds, severity kept. Read `mergeWith`, `id()` and all five pushes (`selecttool.cpp:194`, `:230`, `:272`, `:375`, `widget.cpp:2481`): nothing is pushed at pen release and nothing separates gestures; any other command in between (a colour change, say) also ends the merge. No ADR and no line of the manual asks for the merge across gestures: ADR 0030 and the project's own test (`tst_commands.cpp:825`, "Consecutive transforms (as while dragging) merge into one undo step") describe it for one drag. Rebuilt and re-ran both evidence tests on the plain build: 1 undo step for three gestures (core) and for two drags with the pen lifted in between (real `Widget`, real press/move/release events), and one Undo goes back to the start. The same holds for Rotate from the menu (`Widget::rotateSelection`) pressed twice.
- **Fix group**: G-08

### F-053 · medium · Canvas and drawing · On a display scaled 125 %, 150 %, 175 % or 250 %, writing that is already there jumps by a pixel in the areas repainted while one writes or draws a shape

- **Where**: `src/app/canvas/widget.cpp:870-889` (`Widget::paintEvent`, the `State::DRAWING` branch, used while the pen writes: a cut-out copy of the page's picture) and `:921-935` (the other branch, used while a line, rectangle, ellipse or highlighter stroke is drawn: the whole picture, copied to a position that is not a whole device pixel)
- **Status**: proven (test)
- **What is wrong**: the canvas copies each page's picture to the window at a position that is whole in logical pixels (scroll position, page position, repaint rect) and therefore falls between device pixels at a fractional display scale. Qt's raster engine must round every such copy, and it does not round all of them alike. (1) The pen's branch copies a cut-out (`drawPixmap(rectTarget, buffer, rectSource)` with `rectTarget = pageRect.intersected(event->rect())`): its fractional source and target edges round differently from the whole-page copy of the idle state. (2) The other branch copies the whole page and lets the paint event's clip cut it; Qt paints that through one code path when the event's region is one rect and through another when it is several rects, and the two round a fractional position differently. The shape tools ask for several rects a move (`ShapeTool::paintOverlay`, `shapetool.cpp:270-279`). Either way the writing already on the page lands one device pixel off, inside the repainted area only, compared with where the idle window showed it.
- **How it fails**: `QT_SCALE_FACTOR=1.25` (or a display at 125 %, 150 %, 175 %: the usual settings of Windows laptops and of Wayland fractional scaling), a page with writing on it. Write over or beside it, or drag out a line, rectangle or ellipse: inside the small areas repainted under the pen the old strokes sit one device pixel to the right or lower (or both) than in the rest of the page, so thin lines get a step at the edge of each repainted area; when the pen is lifted the whole view is repainted and they jump back. Nothing is wrong in the document, and nothing is wrong on the screen after the gesture. Measured (verifier; pixels **the new stroke or shape does not touch** that differ from the idle picture after 120 moves, in the top left 800 x 600 device pixels of the window; in brackets those differing by 96 or more in a colour channel):

  | scale | pen, zoom 1.7, scrolled to 114/87 | pen, zoom 1, not scrolled | line / rectangle / ellipse, zoom 1.7 | ellipse, zoom 1 |
  |---|---|---|---|---|
  | 1 | 114 (0) | 69 (0) | 0 / 0 / 0 | 0 |
  | 1.25 | 2,100 (658) | 1,454 (471) | 10,763 (2,178) / 11,070 (2,673) / 8,863 (1,883) | 0 |
  | 1.5 | 1,861 (829) | 121 (0) | 8,576 (4,786) / 8,576 (4,786) / 6,294 (3,514) | 0 |
  | 1.75 | 1,778 (749) | 73 (0) | 12,356 (2,422) / 12,461 (2,530) / 10,007 (1,996) | 0 |
  | 2 | 86 (0) | 58 (0) | not run | not run |

  The 58 to 142 faint pixels (all below 32) at every scale are the new stroke's own edge, which looks slightly different segment by segment than whole; they are not this defect. Of the pen's 1,861 pixels at 1.5, 911 equal the idle picture moved one pixel to the right, 387 one right and one down, 275 one down: it is the ink moving, not antialiasing noise. The highlighter, which asks for one rect a move, shows 1 to 64 pixels. Whether it shows depends on where the page lies: at 1.5 a page not scrolled and at zoom 1 is on whole device pixels and is right. One more effect of the pen's branch: anything that repaints the whole view while the pen is down (an expose, `update()`) shows the **whole view** one pixel off at 1.5 and 1.75 when the scroll position is odd (58,942 and 64,693 of 480,000 pixels differ from the idle picture). The reviewer's first test compared the small repaints with exactly such an `update()` while the pen was down, so its figures (61,378 at 1.5, 66,216 at 1.75, 74,773 at 2.5) mostly count that reference being off, not what a writer sees; the table above replaces them.
- **Evidence**: `review/evidence/F-053/tst_repaintvsidle.cpp` (verifier): `qink` rows fail at 1.25, 1.5 and 1.75 and pass at 1 and 2; `plainQt` rows are a control without QInk code. `V05_SX=114 QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1.5 build/bin/tst_repaintvsidle`. The README has the output. (`tst_canvasrepaint.cpp`, the reviewer's first test, is kept: it shows that the pen's branch disagrees with itself, see above.)
- **Why it happens**: Qt paints a widget into the window's raster backing store with the painter scaled by the device pixel ratio; `QRasterPaintEngine::drawImage` (Qt 6.8.3 `qpaintengine_raster.cpp:2292-2340`) rounds the target of a scaled copy to whole device pixels (`tr.setX(qRound(tr.x()))`) but not its source rect, and takes this fast path only when the clip is a single rect (`!clip || clip->hasRectClip`); with a region of several rects it falls through to the general span path, which places the picture by another rounding. The control shows it without any QInk code: a plain widget in a `QScrollArea` painting one picture whole, at scroll 114/87: one rect an event 0 (1.25), 744 (1.5), 0 (1.75) pixels differ from the picture painted at once; several rects an event 36,943, 25,820, 54,151; a cut-out copy as in QInk's pen branch 14,599, 49,989, 54,283; and **0 in all cases when the picture's top left is first put on a whole device pixel of the window**. So Qt is not exact for a picture at a fractional position, every Qt program copying a cached picture there has this, and the program is where it is avoided: QInk decides where its page pictures land. The same paint path (`QWidgetRepaintManager`, `QRasterPaintEngine` on the backing store's `QImage`) is used by the xcb, Wayland and Windows plugins as by offscreen; it was not looked at on a real screen. The canvas tests that run at 1.25 (`tst_commands_scaled`, `tst_input_scaled`) look at pictures from `grab()`, which repaints everything, so they cannot see this.
- **Suggested fix**: in `paintEvent`, both branches, put each page's picture on a whole device pixel of the window before copying it whole: with `origin = QPointF(mapTo(window(), QPoint(0, 0))) * dpr` and the page's wanted corner `p = origin + QPointF(pageLeft, pageTop) * dpr`, translate the painter by `(QPointF(qRound(p.x()), qRound(p.y())) - origin) / dpr` and draw the whole picture with target size `buffer.size() / dpr` (the control's third mode does exactly this and gives 0 differing pixels with one and with several rects an event at 1.25, 1.5, 1.75 and 2.5). The tool overlay and the selection must be painted with the same translation. Making the pen's branch paint as the idle branch does (the first proposal) is needed as well, to drop the cut-out, but is **not enough** alone: the shape tools already use the idle branch and show the larger numbers, and on a real tablet several pen moves fall into one paint event, whose region then has several rects. Pen positions are not affected by a shift of at most half a device pixel, but `PageLayout::toPage` could take the same rounding to stay exact.
- **Test to add**: the `qink` function of the evidence test, in a canvas test registered at `QT_SCALE_FACTOR=1.25` and `1.5` as `tst_commands_scaled` is: with the pen down (and with a rectangle being dragged), pixels of the screen read back with `QScreen::grabWindow` that the gesture does not touch equal the screen before the gesture. Scroll the view to an odd position first (at 1.5 an unscrolled page hides the defect).
- **Related**: CLAUDE.md section 5 ("strokes remain crisp at arbitrary fractional display scales", and section 2's run at `QT_SCALE_FACTOR=1.25`): this is a breach of that rule with a visible, passing effect; ADR 0042 (pen path); F-055 (the rect itself too small); F-054 (same branch; one paint routine for both branches settles both); area 06 (the shape tools' several rects a move).
- **Format impact**: no
- **Verification**: confirmed in substance, corrected in figures, cause and fix. Rebuilt and re-ran the reviewer's test (same counts), found its reference (`update()` with the pen down) is itself displaced, wrote `tst_repaintvsidle.cpp` comparing with the idle picture on pixels the gesture does not touch, and a plain-Qt control that separates QInk's cut-out copy from Qt's own two clip paths and shows that placing the picture on whole device pixels gives 0. The reviewer's note about the shape tools at 1.5 is this defect and is now part of it. Severity kept at medium as a broken CLAUDE.md rule with a visible effect; nothing is lost and the screen is right after each gesture, so it is at the low end of medium.
- **Fix group**: G-10

### F-058 · medium · Canvas and drawing · Select All at a high zoom takes hundreds of megabytes and stops the window for over a second; on a 250 % display the selected ink is blurred

- **Where**: `src/core/model/selection.cpp:177-189` (`Selection::updateBuffer`); callers in `src/app/canvas/widget.cpp` (`undo()`, `redo()`, the zoom) and the select tool
- **Status**: proven (test)
- **What is wrong**: the selection's picture is made `2 * zoom` pixels a point, whatever the display's device pixel ratio, for the selection's whole bounding box, with no upper bound, on the GUI thread. The image is filled and then given its own alpha channel (`m_buffer.setAlphaChannel(m_buffer)`), which converts a copy to 8-bit grey and writes every pixel again.
- **How it fails**: (1) Size and time: one A4 page with ten short strokes spread over it, zoom 10 (the largest zoom of Zoom In, Ctrl+wheel and pinch), Select All: a 10,696 x 15,015 picture, 642 MB, and 1.4 s of the GUI thread on an optimized build during which the pen and the window do nothing (102 MB and 218 ms at zoom 4, 160 MB and 338 ms at zoom 5; at fit-width in a 1,920 px window, zoom 3.1, about 60 MB and 130 ms: the cost goes with the selected area times zoom squared, not with what is selected). `Widget::undo()` and `redo()`, a change of colour, width, pattern or font of the selection, a turn of it and the end of a zoom all make the picture again while something is selected (`widget.cpp:505-544`, `:1946`, `:2420`, `:2433`, `:2484`). If the image cannot be allocated, `QImage` is null, painting on it only warns, and the selected elements are not drawn at all (they are taken out of the page's picture while selected). (2) Resolution: at display scale 1 the picture has four times the pixels the screen can show; at 2.5 it has 0.8 picture pixels per screen pixel (0.67 at 3), so what is selected turns soft the moment it is selected and sharp again when let go. CLAUDE.md asks for pixmaps scaled by `devicePixelRatioF()`.
- **Evidence**: `review/evidence/F-058/README.md`; the test is `review/evidence/F-057/tst_canvaslimits.cpp`, functions `selectionPictureIsBounded` and `selectionPictureFollowsTheDisplayScale` (the second with `QT_SCALE_FACTOR=1`, `2`, `2.5`).
- **Why it happens**: `qreal upscale = 2.0; m_buffer = QImage(static_cast<int>(upscale * zoom * width()), static_cast<int>(upscale * zoom * height()), QImage::Format_ARGB32_Premultiplied);`, then `fill`, `setAlphaChannel(m_buffer)`, and the elements painted at `upscale * zoom`. ADR 0042 ("What is left") accepts that this is drawn on the GUI thread and gives 55-190 ms at zoom 1.6; it does not mention that the cost grows with zoom squared and has no bound, nor the fixed factor 2.
- **Suggested fix**: make the picture `zoom * devicePixelRatio` pixels a point (pass the ratio in, as `Page::pixelWidth(zoom, dpr)` does) and set its `devicePixelRatio`; bound its pixel count (for instance to the pixels of the viewport times a small factor, or 64 million) and draw the selection at a lower resolution, stretched, beyond that; drop `setAlphaChannel` (a fill with `Qt::transparent` gives the same image); check for a null image and paint the elements directly then.
- **Test to add**: the two evidence functions, in `tst_commands` (and `tst_commands_scaled` for the scale): after Select All at zoom 10 the selection's picture is below a stated bound, and its pixels a point equal `zoom * devicePixelRatio`.
- **Related**: ADR 0042 ("What is left", first item); CLAUDE.md section 5 (pixmaps scaled by `devicePixelRatioF()`); F-059 (the same missing bound on the page's picture; one pixel limit can serve both); F-006 (a separate defect, the page size taken from a file unchecked: Select All on such a page is one more place where its size becomes pixels, and the bound proposed here stops that too, so this is where the selection's half of F-006's cure belongs; F-006's own bound on the page size does not help here, where the page is an ordinary A4); F-021 (not related beyond the theme: it counts the pixels of pictures stored in a file, decoded when the file is read); area 06 (select tool).
- **Format impact**: no
- **Verification**: read `Selection::updateBuffer` and `Selection::paint` (fixed factor 2, no bound, drawn stretched to the selection's rect) and all its callers; re-ran `selectionPictureIsBounded` on the optimized build at zoom 4 (102 MB, 217 ms) and zoom 5 (160 MB, 338 ms), which fit the reviewer's 642 MB and 1.4 s at zoom 10 (not run at 10, to spare the shared machine), and `selectionPictureFollowsTheDisplayScale` at scale 2.5 (4 picture pixels a point where the screen has 5: FAIL). Reached from the interface without any crafted file. The 13.9 "real-size" zoom of the draft was dropped from the text: it needs a screen of 360 logical pixels an inch and the calibration at its limit. Separate from F-006 and F-021, see Related. Severity medium kept: a wait of over a second and hundreds of MB from Select All at a high zoom, and a breach of CLAUDE.md's rule on `devicePixelRatioF()` that shows on displays scaled above 200 %.
- **Fix group**: G-12 (after F-059)

### F-059 · medium · Canvas and drawing · At the largest zoom one visible A4 page takes 800 MB on a 200 % display and 1.25 GB at 250 %: visible pages have no memory limit

- **Where**: `src/app/canvas/pagerenderer.cpp:175-186` (`placeholder`), the buffer sizes from `src/core/model/page.cpp` (`Page::pixelWidth/pixelHeight`: `ceil(size * zoom * dpr)`), `src/app/canvas/pagerenderer.h:44` (`DefaultKeptBudget`), `src/app/canvas/tools/tooloverlay.cpp:21` (`renderer.emptyOverlay(pageNum)`)
- **Status**: proven (test)
- **What is wrong**: every visible page has a picture of the whole page at `zoom x devicePixelRatio`. ADR 0042's 256 MB budget counts only pages kept beyond the view; nothing bounds a visible page, the image a worker draws for it, the tool overlay of the same size, or the paper filled on the GUI thread in `placeholder()`.
- **How it fails**: an ordinary A4 page, zoom 10 (the limit of Zoom In, Ctrl+wheel and pinch: a pinch held to its end gets there): the page's picture is 5,950 x 8,420 = 200 MB at display scale 1, 11,900 x 16,840 = 801 MB at 2 and 14,875 x 21,050 = 1,252 MB at 2.5 (measured; the process held that much with a blank page and drawing on the GUI thread). Two pages are visible at a page boundary, a worker holds a second image of the size while it draws, the highlighter and shapes add an overlay of the size, and Select All adds F-058's picture: several GB on a laptop with a 200 % display, from zooming in on a normal page. When an allocation fails, from reading: `PageRenderer::draw` returns a null image which `take()` drops, so the page never turns sharp; `bufferZoom()` is 0 for a null picture, so `paintStroke` draws nothing and the pen writes without ink showing (the stroke is in the document). Not provoked here: it needs the machine out of memory.
- **Evidence**: `review/evidence/F-059/README.md`; the test is `review/evidence/F-057/tst_canvaslimits.cpp`, function `visiblePagePictureIsBounded` with `QT_SCALE_FACTOR=1`, `2` and `2.5` (200, 801, 1,252 MB).
- **Why it happens**: the double-buffered whole-page design (CLAUDE.md, ADR 0042) with sizes that are a pure product of page size, zoom and device pixel ratio. F-006 is the same missing bound seen from a hostile file (page size); here page size is normal and zoom and display scale do it.
- **Suggested fix**: one bound in one place, `PageRenderer`, where a page's picture size is decided (and the same number passed to `PageDrawQueue` and `ToolOverlay`): if `pixelWidth x pixelHeight` is above a limit (for instance 64 million pixels, 256 MB), make the picture at a lower zoom and let `paintEvent` stretch it, which both branches already do for a picture "of another size"; `bufferZoom()` already tells the pen tool the picture's real zoom. This also bounds what F-006's oversized page allocates on the canvas, whatever the page size. A sharper cure (tiles, or a picture of the visible part only) changes the canvas architecture and needs the owner's word (CLAUDE.md section 7). The thumbnails belong to area 08; they scale to a fixed width, so the same bound applied to their height would cover a very tall page.
- **Test to add**: the evidence function in `tst_commands` and `tst_commands_scaled`: at the largest zoom the sum of the visible pages' picture bytes stays below the stated bound, and a stroke drawn there still shows.
- **Related**: F-006 (a separate defect with the same end: there a page size from a file is not checked, here the page is ordinary and zoom times display scale make the pixels. F-006's proposed bound on the page size, 14,400 pt, does not bound the picture: 14,400 x 14,400 pt is 829 MB at zoom 1, and an A4 page is 800 MB at zoom 10 on a 200 % display. The pixel bound proposed here, in `PageRenderer`, is the place where the canvas half of F-006's cure belongs; F-006's text names this case in its Related line); F-021 (not the same: pixels of pictures stored in a file, counted when the file is read; nothing in its fix touches the canvas); F-018 (sizes from a file); F-058; ADR 0042 (256 MB budget, "up to 54 MB a page", which is an A4 page at zoom 2.6 on a 200 % display: the ADR did not look at the largest zoom); CLAUDE.md section 1 and 7 (double-buffered canvas).
- **Format impact**: no
- **Verification**: read `Page::pixelWidth/pixelHeight`, `PageRenderer::placeholder`, `emptyOverlay` and the kept-pages budget (it counts only pages beyond the view); re-ran the evidence function at scale 1, zoom 10 and at scale 2, zoom 5: both 5,950 x 8,420 = 200 MB (process peak 227 and 237 MB), so the size is the plain product and 801 MB at scale 2 and 1,252 MB at 2.5 follow; those two were not run, to spare the shared machine. Zoom 10 is reached through the interface. What happens when the picture cannot be made was checked by reading only: `placeholder()` stores the null pixmap, `bufferZoom()` gives 0 for it, `paintStroke` returns, both paint branches fill the page with its paper colour; no null picture is dereferenced, the stroke still goes into the document, the user writes without seeing ink. On Linux the more likely end is the system killing the process (memory is handed out before it is there). Separate from F-006 and F-021, see Related. Severity medium kept: gigabytes from zooming in on an ordinary page on any 200 % display (every Mac), without a crafted file.
- **Fix group**: G-12

### F-045 · medium · Tools · With something selected, writing at the same place of another page drags the selection onto that page

- **Where**: `src/app/canvas/tools/selecttool.cpp:110` (`grabZoneAt`), `:246` (`moveTo`); `src/app/canvas/widget.cpp:1213`
- **Status**: proven (test)
- **What is wrong**: Whether a press grabs the shown selection is decided from the pen's position on the page under
  the pen, compared with the selection's box on the selection's own page. A press on any other page at the same
  page position counts as a press on the selection.
- **How it fails**: Select a line near the top of page 1, scroll to page 2 and start writing near its top with the
  pen tool. Instead of letting go of the selection and drawing, the pen grabs the selection: it leaves page 1 and
  follows the pen on page 2, and no stroke is drawn. The user sees ink from the page before appear under the pen.
- **Evidence**: `review/evidence/F-045/` (`tst_f045.cpp`): after the stroke on page 1 the selection is still shown,
  on page 1, moved by (30, 30); page 0 holds no element. `tst_f045_pen.cpp` (`observed-pen.log`): the same with
  pen strokes, a lasso and the scroll bar only.
- **Why it happens**: `grabZoneAt()`: `const QPointF pagePos = layout.toPage(mousePos, layout.pageAt(mousePos.y()));
  return m_host.editor().selection().grabZone(pagePos, m_host.zoom());` never compares `layout.pageAt(...)` with
  `selection().pageNum()`. `moveTo()` then pushes `TransformSelectionCommand(&editor, pageNum /* under the pen */, ...)`,
  which moves the selection to that page.
- **Suggested fix**: In `grabZoneAt()` map the pen position onto the selection's page
  (`layout.toPage(mousePos, selection.pageNum())`), as `press()` already does for rotate and resize; the move zone
  then lies where the selection is painted, on every page, and a press elsewhere lets the selection go.
- **Test to add**: `tst_commands` (or `tst_input`): the function in `tst_f045.cpp`: a press on page 1 at the page
  position of a selection on page 0 lets the selection go on page 0 and draws on page 1.
- **Related**: F-044; ADR 0014.
- **Format impact**: no
- **Verification**: Code read: `grabZoneAt()` (`selecttool.cpp:110`) maps the pen onto the page under it and never compares that page with `selection().pageNum()`, and `handlePress` (`widget.cpp:1213`) trusts it; dragging a selection to another page is a feature, so `moveTo()` then moves it there. Reviewer's test re-run on the plain build (fails as described); it pushed commands directly and used the mouse, so the verifier added `tst_f045_pen.cpp`: pen strokes, a lasso, the scroll bar and a pen stroke on page 2 (tablet events with proximity and pressure) give the same result: the ink of page 1 is on page 2 and no stroke is drawn. Kept at medium: visible, one Undo puts it back.
- **Fix group**: G-13

### F-047 · medium · Tools · Dots from a light pen tap (i-dots, full stops) leave a ghost after undo and are cut by redraws next to them

- **Where**: `src/core/model/stroke.cpp:26` (dot painted), `:459` (`boundingRect`), `:483` (`finalize`);
  `src/core/model/page.cpp:140`
- **Status**: proven (test)
- **What is wrong**: A stroke too short to see becomes a one-point dot that is painted as wide as the pen
  (`penWidth / 2` radius, whatever its pressure), but its bounding box is padded by `pressure * penWidth`. With a
  pressure factor below 0.5 (raw tablet pressure below 0.4, which is what a quick tap starts with) the box is
  smaller than the dot. Everything that goes by the box (the dirty region of an edit, the elements drawn into a
  redrawn region) then misses part of the dot.
- **How it fails**: (1) Tap a dot lightly and undo it: its middle is wiped, a ring of it stays on the page until the
  page is drawn again whole. (2) With a light dot on the page, draw a stroke through its rim and undo that stroke
  (or erase or move anything beside the dot): the part of the dot inside the redrawn region disappears from the
  screen although the dot is still in the document. In both cases what the screen shows is not what is saved.
- **Evidence**: `review/evidence/F-047/` (`tst_f047.cpp`): pen width 8, pressure factor 0.125: drawn radius 4,
  `boundingRect()` 2 x 2; both symptoms fail their checks on the page picture. `tst_f047_tap.cpp`
  (`observed-tap.log`): a tap as a tablet sends it, at the toolbar's pen widths and 100 to 400 %.
- **Why it happens**: `Stroke::paint()`: `qreal pad = penWidth * zoom / 2; ... drawEllipse(pointRect.adjusted(-pad, ...))`;
  `Stroke::boundingRect()`: `qreal pad = maxPressure * penWidth;`; `finalize()` keeps `pressures.at(0)`, the first
  and lightest sample. `Page::paint()` draws only elements with `QInk::boxesMeet(m_bounds[i], region)`.
- **Suggested fix**: Make the two agree: for a one-point stroke pad the box by at least `penWidth / 2` (or draw the
  dot with `pressure * penWidth`, which changes how existing dots look, so the box is the safer side). Setting the
  dot's pressure to 1 in `finalize()` also does it for new dots, but files already hold light dots.
- **Test to add**: `tst_model`: for a one-point stroke of any pressure, `boundingRect()` contains the disc
  `paint()` draws; `tst_drawing` or `tst_commands`: the two functions of `tst_f047.cpp`.
- **Related**: ADR 0018 (pressure switch), ADR 0042 (drawing without waiting: regions drawn again on threads).
- **Format impact**: no
- **Verification**: Code read: `Stroke::paint` draws a one-point stroke with radius `penWidth / 2`, `boundingRect()` pads by `maxPressure * penWidth`, `finalize()` keeps the first pressure, `Page::paint` and the dirty regions go by the box. Test re-run on the plain build: both functions fail as described. Its tap was a press at 0.1 and a release with a pen of width 8; the verifier added `tst_f047_tap.cpp`, a tap as a tablet sends it (proximity, press at 0.15, moves up to 0.6, release) at the toolbar's widths: the ghost shows with the Medium pen from 200 % and with the Thick pen at 100 %. With pressure switched off (ADR 0018) the factor is 1 and nothing is wrong. Kept at medium: the screen shows ink that is not in the document (or hides ink that is) until the page is drawn again.
- **Fix group**: G-14

### F-050 · medium · Tools · The eraser erases far beyond its cursor when zoomed in, and next to nothing when zoomed out

- **Where**: `src/app/canvas/tools/erasertool.cpp:77`
- **Status**: proven (test)
- **What is wrong**: The eraser's square is sized in page units as `10 * zoom * devicePixelRatio`. The page is then
  shown scaled by the zoom again, so on the screen the eraser's reach goes with the square of the zoom, and with
  the display scale, while its cursor is a fixed 32 x 32 picture.
- **How it fails**: At 400% a tap of the eraser removes (or cuts) every stroke within 79 logical pixels of the pen,
  five times the cursor's half-width: ink the user never touched disappears around the pen. At 200% it is 19 px.
  At 50% it is 1 px and at 25% 0 px: the eraser only works where the pen's middle crosses a stroke's centre line.
  On a 125% display the same taps reach a quarter further (99 px at 400%). Both erasers and the pen's eraser end
  are affected.
- **Evidence**: `review/evidence/F-050/` (`tst_f050.cpp`, `observed.log`, `observed-scale-1.25.log`).
- **Why it happens**: `qreal eraserWidth = 10 * m_host.zoom() * m_host.renderSettings().devicePixelRatio;` and then
  `pagePos + QPointF(-eraserWidth, -eraserWidth) / 2.0` etc.: `pagePos` is in page units (canvas position divided
  by the zoom), so a size meant in screen pixels would have to be divided by the zoom, not multiplied; the display
  scale has no place in logical coordinates at all (CLAUDE.md section 5: geometry in logical coordinates).
- **Suggested fix**: Decide the size on the screen (for example the cursor's: about 10 to 16 logical pixels across)
  and use `size / m_host.zoom()` in page units, without the device pixel ratio. If a size on the page is wanted
  instead (as the comment's "10 points" suggests), use a constant in page units and draw the cursor to match.
- **Test to add**: `tst_commands` or `tst_input`: `eraserReach` of `tst_f050.cpp` at several zooms (and in the
  `_scaled` runs): the reach stays within the cursor.
- **Related**: CLAUDE.md section 5 (fractional HiDPI); ADR 0014.
- **Format impact**: no
- **Verification**: Code read: `pagePos` is in page units and the square is `10 * zoom * devicePixelRatio` page units, so the reach on the screen is `5 * zoom^2 * dpr` pixels; test re-run on the plain build as well as ASan: 0, 1, 4, 19 and 79 px at 25 to 400 %, as claimed (its presses are plain mouse clicks with the Stroke Eraser). Not a decision: no ADR speaks of the eraser's size, the manual says the eraser erases "the parts of strokes it touches", and the only statement is the code comment at `erasertool.cpp:76` ("10 points at zoom 1 and 100%, growing with the zoom and the display scale"), which describes the formula; the cursor is a fixed 32 px picture. Kept at medium (ink the pen never touched is erased when zoomed in; visible and undoable).
- **Fix group**: G-16

### F-051 · medium · Tools · The word an input method is still composing is lost when the pen ends the text

- **Where**: `src/app/canvas/tools/texttool.cpp:140` (`finish`)
- **Status**: proven (test)
- **What is wrong**: `TextTool::finish()` reads the editor's text and adds it to the page before the editor is
  hidden. Text an input method is still composing (the underlined word of an on-screen keyboard with suggestions,
  or of a Chinese, Japanese or Korean input method) is not part of `toPlainText()` until it is committed, and
  nothing commits it before the text is read.
- **How it fails**: With the Text tool, type with an on-screen keyboard that composes words (ADR 0022 is about
  just these keyboards) and, without pressing space, lift the pen elsewhere on the page to finish. The last word is
  missing from the text on the page. On most platforms Qt commits the composing text when the editor loses the
  focus; here that happens in `m_edit->hide()`, after the element was added, so the word lands in the hidden editor.
- **Evidence**: `review/evidence/F-051/` (`tst_f051.cpp`): "hello " typed, "world" composing (a `QInputMethodEvent`
  with a preedit string, standing in for an input method, which the offscreen platform lacks): the page gets
  "hello ". Not tried with a real input method: say so if one behaves differently.
- **Why it happens**: `m_text.m_text = m_edit->toPlainText(); if (m_text.m_text.size() != 0) { ... push(addElem) }`
  comes first, `m_edit->hide(); QGuiApplication::inputMethod()->hide();` after. The same holds for
  `openText()`, from which a recovery copy takes the text being written.
- **Suggested fix**: At the start of `finish()`, if the editor has the focus, call
  `QGuiApplication::inputMethod()->commit()` and then read the text. (For `openText()` the composing text can be
  left out: it is not typed yet.)
- **Test to add**: `tst_commands`: `composedTextAtFinish` of `tst_f051.cpp`, with a test input context if the
  preedit event alone cannot be committed.
- **Related**: ADR 0022 (on-screen keyboard and finger taps), ADR 0032 (the text being typed is in the recovery copy).
- **Format impact**: no
- **Verification**: Code read: `TextTool::finish()` (`texttool.cpp:136-156`) reads `m_edit->toPlainText()` and pushes the element before `m_edit->hide()`, and nothing in QInk calls `QInputMethod::commit()` (grep: only `show()` and `hide()`). The canvas has no focus policy and accepts tablet events, so the pen's press elsewhere does not take the focus from the editor first; the focus leaves it only in `hide()`, which is where Qt commits a composing text on real platforms (`QApplicationPrivate::setFocusWidget` calls `QInputMethod::commit()`), after the text was read; the next `startNew()` then empties the editor with `setPlainText("")`. So QInk's own path discards the word, on every way a text ends (pen or finger elsewhere, tool chosen, Save). Test re-run on the plain build as well as ASan (fails as described). The proof stands in for an input method with a `QInputMethodEvent`, as the offscreen platform has none: no real input method was run by reviewer or verifier, and which keyboards compose Latin words differs by platform (CJK input methods and macOS accent composing always do). Kept at medium with that reservation.
- **Fix group**: G-15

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
- **Fix group**: G-20

<!-- ===== low ===== -->

### F-014 · low · Saving and loading · Discard does not bring the copy up to date as ADR 0032 and the manual say: with a busy writer a just restored copy, or the last strokes, are not in `discarded/`

- **Where**: `src/core/formats/recoverywriter.cpp:142-150` (`Writer::discard`),
  `src/app/ui/autosave.cpp:73-83`, `src/app/ui/mainwindow.cpp:2018-2025` (`forgetRestored`),
  `tests/tst_commands.cpp:5386` (`closeDoesNotWaitForACopy` pins it)
- **Status**: proven (test)
- **What is wrong**: ADR 0032 says "Discard moves it, brought up to date, to
  `recovery/discarded/`" and "Closing with Discard waits for one write"; the manual
  (`docs/QInkDoc.md:159`) says "if you discarded something by mistake, open it from there". In
  the code a copy is asked for when the question appears (the window loses activation), but
  Discard cancels a copy that is waiting or under way and moves whatever copy exists; and a
  restored leftover is deleted outright.
- **How it fails**: needs the writer to be busy when Discard is clicked (a large document, "about
  a second for 30 pages", or a quick click). (a) Restore a copy offered at start, close with
  Discard before the window's own copy is written: the leftover is removed, the own copy was
  cancelled, `discarded/` is empty; the recovered work is gone. (b) Draw, close with Discard:
  the copy in `discarded/` lacks the strokes since the last written copy (1 of 3 in the proof),
  or does not exist. With a small document and an idle writer the copy is complete.
- **Evidence**: `review/evidence/F-014/` (`tst_f014_discard.cpp`, two tests).
- **Why it happens**: `Writer::discard()` starts with `newGeneration()`, which drops the waiting
  copy and cancels the one under way; `MainWindow::forgetRestored` calls
  `Recovery::removeLeftover` instead of moving the leftover to `discarded/`.
- **Suggested fix**: do what the ADR says (let the copy asked for at the question finish, then
  move it; move a restored leftover to `discarded/` when no own copy holds it), or change ADR
  0032 and the manual to say what a discarded copy may lack.
- **Test to add**: `tst_commands`: the two evidence tests; `closeDoesNotWaitForACopy` changes.
- **Related**: ADR 0032, `docs/QInkDoc.md:159`.
- **Format impact**: no.
- **Verification**: confirmed as narrowed, severity kept. Read `Writer::discard`
  (`recoverywriter.cpp:142-150`: `newGeneration()` first, then the move), `Autosave::discard`
  and `forgetRestored` (`mainwindow.cpp:2018-2025`: `removeLeftover`, no move). Both evidence
  tests hold the writer busy with a blocker, which is exactly the narrowed claim; with an idle
  writer the copy is complete. The behaviour is wanted by the project's own test
  (`tst_commands.cpp:5381-5384`: "the copy not yet written is let go of"), so what is wrong is
  that ADR 0032 (lines 56-57 and 94) and the manual promise more; the fix may be on either
  side. Re-ran both tests (GCC Debug build): `discarded/` empty after a restore, and 1 of 3
  strokes in the discarded copy.
- **Fix group**: G-06

### F-015 · low · Saving and loading · After a failed save, the recovery copy that was waiting is not written until the next edit

- **Where**: `src/core/formats/recoverywriter.cpp:159-161` (`save` begins a new generation),
  `src/app/ui/autosave.cpp:281-303` (`finishSave`), `:355-364` (`writeIfDue`)
- **Status**: proven (test)
- **What is wrong**: asking for a save drops the copy that was waiting (right, if the save
  works). When the save fails the copy is not asked for again: `m_asked == m_changes`, so
  `writeIfDue` has nothing to do until the document changes once more.
- **How it fails**: draw, press Ctrl+S while the copy of the last strokes is still waiting; the
  save fails (stick pulled, full disk, folder gone). The user reads the warning and goes to free
  space. Until the next stroke there is no copy of what was drawn since the last written copy; a
  crash in that time loses it. In the proof, 1.5 s after the failure (delays 50 ms and 500 ms)
  the document is modified, not protected, and the recovery folder is empty.
- **Evidence**: `review/evidence/F-015/` (`tst_f015_failed_save_copy.cpp`).
- **Why it happens**: `Writer::save` calls `newGeneration()` before it knows how the save ends;
  `Autosave::finishSave` with `ok == false` gives the name back but does not mark a copy as due.
- **Suggested fix**: in `finishSave`, when the save failed (or was stopped for its size) and the
  document is still modified, ask for the copy again at once.
- **Test to add**: `tst_commands`: the evidence test.
- **Related**: F-008, ADR 0032.
- **Format impact**: no.
- **Verification**: confirmed, severity kept. Read `Writer::save` (`recoverywriter.cpp:159-161`,
  a new generation before the result is known), `Autosave::finishSave` (`autosave.cpp:281-303`,
  nothing is asked again when `ok` is false) and `writeIfDue` (`:355-364`). A copy already on
  disk stays; what is unprotected is the work since that copy, until the next change. Re-ran
  the test (GCC Debug build): 1.5 s after the failed save the document is modified, not
  protected, and no copy exists.
- **Fix group**: G-06

### F-026 · low · Saving and loading · A `docversion` that is missing or not a whole number is taken for MrWriter's 0: every text grows by a third and nothing is said

- **Where**: `src/core/model/document.cpp:594` and `:525` (`attributes.value("docversion").toInt()`),
  `:450-452` (text sizes times 96/72 below version 3), `:592` (the root's name is looked for, not
  required)
- **Status**: proven (test)
- **What is wrong**: `toInt()` gives 0 for anything that is not a plain integer, and 0 is the
  version of upstream MrWriter. So `docversion="7.1"` or `"8-beta"`, or a `<QInk>` root without
  the attribute, is read as a file older than 3: no "newer version" notice, and each text's point
  size is multiplied by 96/72. A document with another root (`<xournal>` with `<page>`s) is read
  the same way.
- **How it fails**: a later QInk that writes `docversion="7.1"` for a small addition, or another
  program that writes `.qink` and leaves the attribute out: 1.0 opens it silently with 12 point
  text at 16 points, and saves it so.
- **Evidence**: `review/evidence/F-026/` (`tst_f026_docversion.cpp`: `7.1`, `8-beta` and no
  attribute give size 16 and `isFromNewerVersion()` false).
- **Why it happens**: no check of the conversion; the comment at `document.cpp:310` ("Files without
  a docversion are upstream MrWriter's") is right only for the root `MrWriter`.
- **Suggested fix**: 0 only for a `MrWriter` root without the attribute. A `QInk` root whose
  `docversion` is missing or does not read as a non-negative integer counts as newer (the notice,
  no scaling). Refuse a root that is neither. Write into the format's description that
  `docversion` is a decimal integer and will stay one.
- **Test to add**: `tst_fileformat`, beside `docversion` rows at lines 454-463: the rows of the
  evidence test.
- **Related**: F-012, F-024, ADR 0010, freeze candidate 1.
- **Format impact**: no (a sentence in the description; no file QInk writes changes).
- **Verification**: read `document.cpp:525`, `:592-599`, `:450-452` and `version.h:24-42`; rebuilt
  and re-ran the test (`7.1`, `8-beta` and a `QInk` root without the attribute give 16 points and
  no notice; `" 8 "` reads as 8). ADR 0010 gives 0 and 1 to MrWriter only; nothing chose 0 for an
  unreadable value. No file that exists is read wrongly, so low holds.
- **Fix group**: G-05

### F-027 · low · Saving and loading · There is no description of the `.qink` format, and the file named as its notes describes a format that was never built

- **Where**: `docs/line-based-file-format.md` (all of it), `CLAUDE.md:45` and `:108`,
  `src/version.h:24-42`
- **Status**: proven (test)
- **What is wrong**: the format about to be frozen is defined only by the code, by the comment
  in `version.h`, and piecemeal by the ADRs that changed it (0008, 0009, 0010, 0024, 0028, 0031,
  0034, 0036: each records one change, none describes the whole).
  `docs/line-based-file-format.md`, which CLAUDE.md lists as "the line-based file
  format notes", is upstream's draft of a different, line-based format
  (`MrDoc; doc-version:1; app-version:0.0.1`) that nothing reads or writes. A third party cannot
  write a reader from `docs/`, and neither can a later maintainer check a change against
  anything but today's behaviour.
- **How it fails**: every question of this review (units, the order of a matrix, which colours,
  which characters, what an old reader does with new content) had to be answered by running the
  code. After 1.0, "what the code happens to accept" is the format, including its accidents
  (F-024, F-026, `nan`).
- **Evidence**: `review/evidence/F-027/` (`check.log`: the commands and their output, for the
  first two differences below; `check-v14.log`, added by the verifier: one command for each of
  the others).
- **Differences between `docs/` and the code**:
  - `docs/line-based-file-format.md:1-49`: not the format (above).
  - `CLAUDE.md:108` names `src/xopp.cpp`; the file is `src/core/formats/xopp.cpp`.
  - `docs/adr/0031-zip-container.md:55-58` ("each entry and all entries read together unpack to
    at most 1 GiB"): replaced by ADR 0036 (ask above 1 GiB, stop at half the memory); ADR 0031
    itself does not say it was amended.
  - `docs/QInkDoc.md:133` ("each picture ... kept exactly as it came in"): true for PNG and JPEG
    files only; any other picture file and every pasted picture is encoded as PNG
    (`image.cpp:109`, `:63-78`).
  - Said, but only in the ADR of one change, where nobody looking for the format finds it:
    `fill` is how opaque the inside is, in the stroke's colour (ADR 0024 lines 20-21; the code,
    `stroke.cpp:238`, multiplies it with the colour's own alpha); `pressures` are relative to
    the pen width (ADR 0009 lines 33-34); a page is measured in points (ADR 0010 lines 8-9); at
    most 10,000 entries and the size question (ADR 0031 line 55, ADR 0036); `pdfpage` counts
    from 0 (only `src/version.h:40`). (The reviewer's draft said these were written nowhere;
    corrected by the verifier.)
  - Said nowhere in `docs/` (searched for `RRGGBB`, `exif`, `m11`, `m31`, "mean of"): a segment
    of a stroke is as wide as the mean of its two ends (`stroke.cpp:66-67`); a matrix is nine
    numbers `m11 m12 m13 m21 m22 m23 m31 m32 m33` with the move in `m31 m32`
    (`geometry.cpp:109-151`); a colour is `#RRGGBBAA` (`qinkdoc.cpp:9-39`); a picture is as large
    as its pixels, one pixel one unit, before its matrix, and its EXIF turn is not applied
    (`image.cpp:31`, `:113-139`).
- **Why it happens**: the format grew one ADR at a time from MrWriter's, and each ADR records its
  own change; the one file in `docs/` with "file format" in its name was inherited from upstream
  and never replaced.
- **Suggested fix**: one file, `docs/file-format.md`, that says what a `.qink` of docversion 7 (or
  8, after the changes chosen here) is and what a reader does with what it does not know;
  remove or clearly mark the old draft; correct CLAUDE.md. Add files written by the 1.0 release
  candidate to `tests/data/` and a test that later builds read them to the same page summaries
  (freeze candidate 3).
- **Test to add**: `tst_fileformat`: golden files, see candidate 3.
- **Related**: CLAUDE.md 6.4, 6.5; area 11 (manual and docs).
- **Format impact**: no.
- **Verification**: checked every listed difference against the files (commands and output in
  `check-v14.log`). The main claim holds: no file describes the format, and
  `docs/line-based-file-format.md` is a draft nothing reads or writes. Three "said nowhere"
  items were wrong (fill, pressures and the unit are in ADRs 0024, 0009 and 0010; the limits are
  in ADRs 0031 and 0036) and are corrected above. `proven (test)` kept: the two logs show each
  check; low holds (a documentation gap, though the one that matters most at a freeze).
- **Fix group**: G-05

### F-030 · low · Saving and loading · A document whose name is longer than about 214 bytes never gets a recovery copy

- **Where**: `src/core/formats/recovery.cpp:278-284` (`Copy::Copy`)
- **Status**: proven (test)
- **What is wrong**: the copy is named `<start time> <document name> <8 hex digits>` plus
  `.qink`, `.json`, `.lock`, `.pdfs`, and QSaveFile adds seven characters for its temporary file.
  With a document name over 214 bytes (72 CJK characters, 108 Cyrillic or Arabic letters) the
  names pass the 255-byte limit of ext4 and the like, and every copy fails. The document itself
  can be saved up to 243 bytes of name (`.qink` and the seven characters), so names of 215 to
  243 bytes are the ones that save and get no copy.
- **How it fails**: a document named with 75 CJK characters saves normally, but `Copy::write`
  fails ("Could not lock ..."); the user sees the one status bar line of F-033, and has no copy
  of unsaved work for as long as the document has that name.
- **Evidence**: `review/evidence/F-030/` (`tst_f030_long_name.cpp`).
- **Why it happens**: the whole document name goes into the file name, uncut.
- **Suggested fix**: cut the name to a safe number of bytes at a character boundary (the full
  name is in the `.json` description already).
- **Test to add**: `tst_recovery`: the evidence test.
- **Related**: F-033, ADR 0032.
- **Format impact**: no.
- **Verification**: confirmed, severity kept; the numbers corrected. Read `Copy::Copy`
  (`recovery.cpp:278-284`): the base name is 19 characters of time, a space, the whole document
  name, a space and 8 hex digits, so the copy's name is the document's plus 34 bytes and its
  temporary file's plus 41. Re-ran the test (GCC Debug build): a name of 225 bytes, copy name
  259 bytes, no copy written.
- **Fix group**: G-06

### F-031 · low · Saving and loading · A Xournal++ file comes back from QInk with other dashes: `style="dash"` becomes `cust: 12 6` at width 2

- **Where**: `src/core/formats/xopp.cpp:112-136` (`linePattern`), `:560-570` (the style written)
- **Status**: proven (test)
- **What is wrong**: Xournal++'s dash lengths are in points; QInk's patterns are multiples of
  the pen width. The import divides `cust:` lengths by the width but takes the named styles as
  QInk's named patterns unchanged; the export multiplies every pattern by the width. So a named
  style changes its length on the way in (unless the width is 1) and cannot be written back as
  the name on the way out.
- **How it fails**: a `.xopp` with strokes of width 2 and `style="dash"` and `style="dot"`,
  imported and exported: they are written as `cust: 12 6` and `cust: 1 6`. In QInk the dashes
  already show twice as long as in Xournal++. Nothing is reported.
- **Evidence**: `review/evidence/F-031/` (`tst_f031_xopp_dash.cpp`). Xournal++'s own source
  (commit 3d18ea0 of 2026-12-17) agrees: `src/core/model/StrokeStyle.cpp:17-18` defines `dash`
  as `{6, 3}`, `dashdot` as `{6, 3, 0.5, 3}` and `dot` as `{0.5, 3}`, and
  `src/core/view/StrokeViewHelper.cpp:22-25` hands them to `cairo_set_dash` as they are, in
  points, whatever the pen width. QInk's named patterns are the same numbers taken as
  multiples of the width, so they agree only at width 1; Xournal++'s medium pen is 1.41.
- **Why it happens**: see `linePattern`: "Xournal++'s named dash styles become QInk's named
  patterns. Its custom styles are lengths in points ...: they are divided by it".
- **Suggested fix**: on import divide the named styles by the pen width too (they then show as
  in Xournal++, and the export writes the name back when pattern × width equals the named
  lengths). This needs F-013 fixed, since such patterns are custom ones for `.qink`.
- **Test to add**: `tst_xopp`: the evidence test (`importReadsLineStyles` pins today's mapping).
- **Related**: F-013, ADR 0009 (which records that Xournal++'s dash lengths are in points and
  fixed the export and the custom styles, not the named ones).
- **Format impact**: no for `.qink` (yes together with F-013).
- **Verification**: confirmed, severity kept; checked against Xournal++'s source as said under
  Evidence, so the claim about what Xournal++ means is exact. Read `linePattern`
  (`xopp.cpp:112-136`) and the style writer (`:556-570`). Re-ran the test (GCC Debug build):
  `style="dash"` and `"dot"` at width 2 are exported as `cust: 12 6` and `cust: 1 6`.
- **Fix group**: G-07

### F-032 · low · Saving and loading · Export to Xournal++ changes text style and see-through colours without telling

- **Where**: `src/core/formats/xopp.cpp:632-663` (`writeText`), `:572-630` (`writeStroke`),
  `src/core/formats/xopp.h:22-33` (`XoppLoss` has no entry for it)
- **Status**: proven (test)
- **What is wrong**: the export tells the user about turned text and second PDFs, but not that
  it writes only a text's family, size, bold and italic and its colour without transparency, and
  that every see-through stroke gets the highlighter's alpha (0x7f).
- **How it fails**: a text set underlined or demi-bold in QInk's font dialog
  (`mainwindow.cpp:1725`) is plain or bold after export and import; a half see-through text is
  opaque; a stroke of alpha 40 has alpha 127. `XoppLosses` is empty, so no message. (The last
  point's pressure also changes, 0.9 to 0.5 in the probe: the format holds one width fewer than
  points.)
- **Evidence**: `review/evidence/F-032/` (`tst_f032_xopp_silent.cpp`).
- **Why it happens**: `writeText` writes `font`, `size`, `color` and a bold/italic name only;
  `writeStroke` treats `alpha < 255` as highlighter.
- **Suggested fix**: add `XoppLoss` entries (text style, see-through colours) and report them as
  the others are. Xournal++ cannot hold most of it (its source, commit 3d18ea0): a stroke is
  saved opaque or, as highlighter, with alpha 0x7f and drawn at opacity 0.47
  (`SaveHandler.cpp:111-126`, `StrokeView.h:39`); a text's colour is drawn without its alpha
  (`TextView.cpp:44`); its `font` is a Pango font description (`Text.cpp:139`), which can hold
  a weight such as "Semi-Bold" (so QInk could write it) but no underline. So the weight can be
  kept, the rest can only be told.
- **Test to add**: `tst_xopp`: the evidence test.
- **Related**: ADR 0009; `exportKeepsText` tests family, size, bold and italic only.
- **Format impact**: no.
- **Verification**: confirmed, severity kept; checked against Xournal++'s source as said under
  the fix: what QInk writes is what Xournal++ can hold, the defect is only that nothing is
  told. Read `writeText` (`xopp.cpp:632-663`) and `XoppLoss` (`xopp.h:22-33`). Re-ran the test
  (GCC Debug build): no loss told; stroke `#28ff0000` becomes `#7fff0000`, text `#800000ff`
  becomes `#ff0000ff`, underline lost, DemiBold becomes Bold.
- **Fix group**: G-07

### F-033 · low · Saving and loading · When recovery copies cannot be written, the user is told once, in the status bar only

- **Where**: `src/app/ui/mainwindow.cpp:252-257`
- **Status**: proven (test)
- **What is wrong**: `Autosave::failed` leads to one `statusBar()->showMessage(...)`, shown only
  for the first failure until a copy succeeds again. The message is replaced by the next status
  text and is never seen if the status bar is hidden or the user looks at the page.
- **How it fails**: full data partition, unwritable data folder, F-008, F-030: the user works
  for hours believing that unsaved work is being kept (the manual says so), and it is not.
- **Evidence**: `review/evidence/F-033/README.md` (the window test of F-008 prints the state:
  no copy, one `failed`, the status bar text).
- **Why it happens**: by design ("A failed copy is told once"), with the quietest channel.
- **Suggested fix**: keep a lasting sign while copies fail (the Saved/Unsaved mark in the status
  bar could say "no recovery copy"), and a message box the first time.
- **Test to add**: `tst_commands`: copies fail, the lasting sign shows; it goes when one works.
- **Related**: F-008, F-030, F-015, ADR 0032, ADR 0025 (the status bar's Saved/Unsaved mark).
- **Format impact**: no.
- **Verification**: confirmed and kept as a finding of its own: it has its own cause, fix and
  test (how a failing safety net is told, whatever made it fail), while F-008, F-015 and F-030
  are three reasons for copies to fail. Read `mainwindow.cpp:252-261` (one `showMessage`, the
  flag cleared when a copy is written) and `:2088-2096` (the lasting mark knows Saving, Unsaved,
  New and Saved only); no ADR chooses the one message, the code comment does. The window test
  of F-008, re-run, prints one `failed` signal, no copy and the status bar line.
- **Fix group**: G-06

### F-042 · low · Saving and loading · A Xournal++ file whose text holds a control character cannot be imported at all

- **Where**: `src/core/formats/xopp.cpp:217` (`readText`) and `:372` (a page with a reader error ends the import); the reader is `QXmlStreamReader`
- **Status**: proven (test)
- **What is wrong**: Xournal++ writes a text's characters raw, replacing only `&`, `<` and `>`, so a text into which a vertical tab, a form feed or another C0 control character was pasted is in the `.xopp` as it is, and Xournal++ reads it back. QInk reads the file with a strict XML 1.0 reader, which stops at such a character: the whole file is refused, every page of it.
- **How it fails**: in Xournal++, paste a slide's text (PowerPoint puts U+000B on the clipboard for a line break inside a text box) into a text field and save. In QInk, File > Import (or opening the `.xopp`): "could not be opened". Nothing says which text is the cause; the user's notes stay in Xournal++ only.
- **Evidence**: `review/evidence/F-042/` (`tst_xopp_control_character.cpp`, a probe that prints `loadXopp: false` for a raw U+000B, U+000C and U+0001 and for the character reference `&#xb;`, and `loadXopp: true` for U+0085 and U+007F).
- **Why it happens**: XML 1.0 allows only tab, line feed and carriage return below U+0020, in raw form or as a character reference, and `QXmlStreamReader` reports a well-formedness error for anything else; `xopp.cpp:372` then gives the import up. Xournal++'s own writer (`XmlTextNode::writeOut`, read by the verifier at commit 3d18ea0) does not remove them, and its reader (GLib's markup parser) does not mind.
- **Suggested fix**: before parsing a `.xopp` or `.xoj`, replace the bytes XML 1.0 cannot hold (U+0000 to U+0008, U+000B, U+000C, U+000E to U+001F, and their character references): U+000B and U+000C by a line break, the others by nothing; add an entry to `XoppLosses` so that the import says a text was cleaned. This is the reading side of F-008's rule on which characters a text may hold (FF-04).
- **Test to add**: in `tst_xopp`: a `.xopp` with a text `a\vb` imports, the text is `a\nb`, and the losses name it. Fails today (the import is refused).
- **Related**: F-008 (the same characters, pasted inside QInk, make a document impossible to save), FF-04. Found by the verifier v01 while checking F-008's routes and written up by the main session.
- **Format impact**: no
- **Verification**: the finder was the verifier of this area, so the second check is the main session's: the probe was built with the kit on the GCC Debug build and run again; rows "raw VT", "char ref VT", "raw FF" and "raw U+0001" print `loadXopp: false`, "C1 U+0085" and "DEL" print `loadXopp: true`. What Xournal++ writes rests on the verifier's reading of its source; no Xournal++ was run.
- **Fix group**: G-01 (after F-008)

### F-007 · low · Untrusted input · A .xopp can keep its PDF out of the size check that ADR 0036 promises

- **Where**: `src/core/formats/xopp.cpp:766-807` (`pdfBackgroundSize`), used at `:820`; `src/core/formats/pdfreader.cpp` `openFile` (reads the file whole, no check of its own)
- **Status**: proven (test)
- **What is wrong**: before reading a `.xopp`'s pages, QInk adds the size of its PDF to the one estimate that decides "open, ask, or refuse". It finds the PDF by searching the raw bytes for `<background` up to the next `>` and matching `type="pdf"` with a regular expression. The XML reader that later places the PDF understands more spellings than that search, so a file can name a PDF that the estimate never sees.
- **How it fails**: `<background type="&#112;df" …>` or `<background name="a>b" type="pdf" …>`: the estimate counts no PDF, and `placePdf` then reads the whole file with `QFile::readAll()`. With F-004 the file can be any large file whose path the attacker knows: it is read into memory whole before poppler says it is not a PDF. A file larger than the free memory ends QInk (`std::bad_alloc` is not caught on this path) instead of the "needs more memory than this computer has" message.
- **Evidence**: `review/evidence/F-007/` (`tst_f007_xopp_pdf_escapes_estimate.cpp`: the honest spelling is refused at a lowered limit, the two others are opened with the PDF in memory).
- **Why it happens**: two parsers for one question. `const qsizetype end = xml.indexOf('>', start);` and `\stype\s*=\s*["']pdf["']` against bytes, versus `QXmlStreamReader` attributes in `readPage`.
- **Suggested fix**: let `placePdf` do the counting where the PDF is really opened: give `Pdf::openFile` the `SizeLimit::Gate` (it has the progress already) and check the file's size against it before `readAll()`. `pdfBackgroundSize` can stay as the early estimate for honest files.
- **Test to add**: the evidence test, in `tst_xopp`.
- **Related**: ADR 0036, F-004.
- **Format impact**: no.
- **Verification**: holds, severity kept (low). Read `xopp.cpp:766-806` and `:811-822`, and `pdfreader.cpp:113-120` (`readAll()` with no check of its own); rebuilt and re-ran the evidence test: the honest spelling is refused at the lowered limit, the two other spellings open with the PDF in memory, as described. What the bypass costs is only the question and the refusal of ADR 0036 for a PDF (or, with F-004, any regular file) that is already on the victim's disk and whose path the sender knows, so it stays low; the `std::bad_alloc` for a file larger than memory is by reading (`QFile::readAll()` on the open thread, nothing catches it), not run.
- **Fix group**: G-04

### F-018 · low · Untrusted input · Numbers in a file are not checked: "nan", "inf" and 1e308 become widths, pressures and coordinates

- **Where**: `src/core/model/stroke.cpp:369-410` (`fromXml`), the matrices of text and pictures (`readPlacement`), `src/core/model/document.cpp:176-181` (`.xoj`), `src/core/model/strokeoutline.cpp:57`; for comparison `src/core/formats/xopp.cpp:52-56` (`number()` drops values that are not finite)
- **Status**: proven (ASan) (UBSan reports on the ASan+UBSan build, and a failing test)
- **What is wrong**: `toDouble()` accepts "nan", "inf" and "-inf", and the `.qink` and `.xoj` readers use every result as it is. The `.xopp` reader filters values that are not finite but accepts any magnitude and sign.
- **How it fails**: no crash or hang was found (Qt's raster engine and the PDF export survive all of the cases tried, including dash lengths that are negative, zero or infinite). What happens: the element's bounding rectangle is `nan` or infinite (tested), and the values stay in the file through a save (a `nan` pressure was written and read back as `nan`); what such bounds do to selecting and erasing was not tried case by case; drawing code converts such values to `int`, which is undefined behaviour (UBSan: `strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'`, and signed overflows inside `qrect.h`; exporting a picture with a matrix of no area to `.xopp` reports the same in `qmath.h:39`). Undefined behaviour that happens to be harmless with today's compilers on x86-64 is not a promise.
- **Evidence**: `review/evidence/F-018/` (`tst_f018_numbers.cpp`: five rows, each with bounds that are not numbers).
- **Why it happens**: no reader has a "usable number" helper; each attribute is `value(...).toDouble()`.
- **Suggested fix**: one helper in `core/formats/numbertext` (finite, and within a range given by the caller) used by all three readers; an element whose numbers fail is left out and counted, so that the user can be told. `addArc` and the other float-to-int casts clamp first.
- **Test to add**: the evidence test in `tst_fileformat`; the same values through `.xoj` and the clipboard.
- **Related**: F-006 (page sizes are the same problem with worse effects), F-005, FZ-1.
- **Format impact**: yes, small (FZ-1).
- **Verification**: holds, severity kept (low). Re-ran plain (5 rows fail: inf/nan/1e308 bounds in strokes, text and picture matrices from `.qink`/`.xoj`) and ASan/UBSan (confirmed `strokeoutline.cpp:57:51 inf is outside the range of representable values of type 'int'` and `qrect.h` signed-integer overflows). Low is right: no crash or hang was produced, only currently-harmless UB and non-finite bounds that persist through a save. NOTE: the `strokeoutline.cpp:57` UB is the same location as F-039 (area 04, model-undo); the two overlap -- cross-referenced for the main session.
- **Fix group**: G-04
- **Merged here**: F-039 (the same defect found by another area; see `review/areas/`)

### F-019 · low · Untrusted input · The clipboard has no size limit, though ADR 0036 says it stays within 1 GiB

- **Where**: `src/core/formats/clipboardformat.cpp` (`Clipboard::elements`, `Clipboard::page`), `src/core/model/document.cpp:565` (`fromQInkXml`: no `SizeLimit::Gate`), called from `src/app/canvas/widget.cpp` (`paste`, `pastePage`) on the window's thread
- **Status**: proven (test)
- **What is wrong**: ADR 0036: "the side panel's saved drawings and the clipboard have no one to ask, so they stay within 1 GiB." The saved drawings do, because `loadQInk` without a `LoadProgress` refuses past the limit. The clipboard path never meets a gate.
- **How it fails**: whatever another program (or another QInk with a huge page and its PDFs as base64) puts on the clipboard as `application/x-qink-page` or `application/x-qink-elements` is parsed whole, on the GUI thread, with no progress and no way to cancel. With the limit lowered to 1 KiB in the test, 12 KiB of clipboard XML are read all the same.
- **Evidence**: `review/evidence/F-019/` (`tst_f019_clipboard_limit.cpp`).
- **Why it happens**: the gate lives in the file loaders (`document.cpp:56`, `:221`), not in `fromQInkXml`, which the clipboard calls directly.
- **Suggested fix**: check `xml.size()` (times `XmlFactor`) against `SizeLimit::askAbove()` at the top of `Clipboard::elements` and `Clipboard::page` and refuse past it; or correct the ADR.
- **Test to add**: the evidence test in `tst_fileformat`.
- **Related**: ADR 0036, F-021 (pictures on the clipboard are pixels too), F-006 (a pasted page has a size).
- **Format impact**: no.
- **Verification**: holds, severity kept (low). Re-ran the evidence test: with the limit lowered to 1 KiB, 12 KiB of `application/x-qink-*` clipboard XML is still parsed whole on the GUI thread (`fromQInkXml` has no `SizeLimit::Gate`). ADR 0036 line 66-67 states the clipboard "stays within 1 GiB", which is not enforced, so this is a real gap against the ADR; low because it needs a hostile clipboard producer and the pasted content is still bounded by what fits on the clipboard.
- **Fix group**: G-04

### F-020 · low · Untrusted input · Dropping a file that cannot be read as a picture adds an empty picture and an undo step, and says nothing

- **Where**: `src/app/canvas/widget.cpp:2540-2577` (`dropEvent`)
- **Status**: proven (test)
- **What is wrong**: the result of `image.loadDropped(...)` is ignored. Whatever the file was, a picture element is made, selected and pushed on the undo stack.
- **How it fails**: drop a damaged picture, a file that only has a picture's suffix, or a photo past the image reader's limit (a 108-megapixel phone photo: F-016). An empty selection box of 10 x 10 points appears, the undo list gets "Drop image", the document counts as changed, and the user is not told that the file could not be read. (A picture without pixels is left out on saving, so nothing wrong reaches the file.) The dropped file is also read whole with `readAll()` on the window's thread, whatever its size.
- **Evidence**: `review/evidence/F-020/` (`tst_f020_drop_undecodable.cpp`: "undo steps: 1 "Drop image"", "selection holds 1 element(s)").
- **Why it happens**: `if (file.open(QIODevice::ReadOnly)) { image.loadDropped(file.readAll()); }` and then the paste, unconditionally.
- **Suggested fix**: if neither the image data nor the file gave a picture, do nothing and show a message ("… could not be read as a picture"); refuse files past a size before reading them.
- **Test to add**: the evidence test in `tst_commands`, beside `droppedPhotoLiesUpright`.
- **Related**: F-016, F-017.
- **Format impact**: no.
- **Verification**: holds, severity kept (low). Re-ran the evidence test: dropping a file that is not a picture leaves one "Drop image" undo step and a 10x10 empty selection, with no message; the empty picture is left out on save so nothing wrong reaches the file (confirmed: elements on page 0). `widget.cpp:2547` ignores `loadDropped`'s bool. Low is right (cosmetic/UX plus an unneeded whole-file `readAll()` on the GUI thread).
- **Fix group**: G-03

### F-043 · low · Threads · A closed window is never deleted: its document, its page pictures and its PDF threads stay until QInk quits

- **Where**: `src/app/ui/mainwindow.cpp:1955-1984` (`closeEvent` accepts and deletes nothing),
  `:2124`, `:2133` (`new MainWindow()` in `newWindow` and `cloneWindow`), `:1348`-`:1357`
  (`openFromSystem`) and `:2277`-`:2289` (`offerRecovery`), both of which `release()` the window
  with the comment "closing it ends it", `src/main.cpp:25`; no `Qt::WA_DeleteOnClose` and no
  `deleteLater()` for a main window anywhere
- **Status**: proven (test)
- **What is wrong**: closing a main window only hides it. The `MainWindow`, its `Widget` with the
  document and the page buffers, both `PdfRenderQueue`s (canvas and Pages tab, one thread each,
  with their poppler documents and cached pictures) and the draw queues live on until the
  process ends. Nothing deletes them at quit either: Qt's `~QApplication` only frees the native
  windows (`w->destroy(true, true)`, `qapplication.cpp:679-688` in Qt 6.8.3), not the `QWidget`
  objects. Only the recovery writer's thread is stopped (`Autosave::stop()` in `closeEvent`).
- **How it fails**: File > New Window (or Clone Window), open a large PDF in it, close that
  window, go on working in the first: the memory of the closed document is not given back, and
  each further window opened and closed adds its own. Closed windows also still take part in
  everything that goes through all windows (`QApplication::topLevelWidgets()` at
  `mainwindow.cpp:630`, `:673`, `:693`, `:1650`; these only pass settings on, so nothing goes
  wrong there). Nothing is lost; a long session with several windows just grows until QInk is
  quit: about 14 MB and four threads for every closed window even if it was empty (measured,
  Debug build), plus its document. Who meets it: users of New Window and Clone Window, every
  window opened for a recovery copy at start, and on macOS every file opened from the Finder
  while QInk runs (`QEvent::FileOpen` always makes a new window), which is the usual way to
  open files there; thirty PDFs opened and closed that way in a day keep thirty documents.
  At quit: the destructors that stop and join the worker threads (`~PageDrawQueue`,
  `~PdfRenderQueue`) never run in the application, only in the tests, so a draw worker or a PDF
  thread that is still working when `main()` returns goes on while Qt and the libraries' global
  objects are taken down (and a draw worker starting its next page calls
  `QCoreApplication::instance()->thread()` on a null pointer, `pagedrawqueue.cpp:138`). I could
  not make a worker busy at that moment (12 runs of a program that opens a large document,
  zooms and quits as `main.cpp` does all ended cleanly), so a crash at quit is a hazard by
  reading, not a proven effect.
- **Evidence**: `review/evidence/F-043/` (`tst_closed_window_stays.cpp`, `run.txt`): five windows
  made, shown and closed: `threads: 2 before, 26 with 5 windows open, 21 after closing them`,
  and `Actual (alive): 5, Expected (0): 0`. `tst_closed_window_memory.cpp`, `run-memory.txt`
  (added by the verifier): ten empty windows opened and closed beside one that stays, 147 MB
  more resident memory (14.7 MB each). `quit_leaves_windows.cpp`, `run-quit.txt` (added by the
  verifier): after the application object is destroyed, as at the end of `main()`, `the window
  is still alive, 4 threads`.
- **Why it happens**: a `QWidget` without a parent is deleted on close only with
  `Qt::WA_DeleteOnClose`; `closeEvent` ends with `event->accept()` and, for the last window,
  `QGuiApplication::exit(0)`.
- **Suggested fix**: `setAttribute(Qt::WA_DeleteOnClose)` in the `MainWindow` constructor, which
  also makes the queues' destructors run before the application object goes (the
  destructors already stop and join everything: `~PageDrawQueue` stops and waits,
  `~PdfRenderQueue` joins, `~Writer` finishes). Check first that nothing uses a window after its
  `close()`: `TabletApplication::exit` closes `mainWindows.last()` in a loop, `openFromSystem`
  and `offerRecovery` keep raw pointers, and `m_closeWhenRead` closes from inside
  `readInBackground`. Tests that close a window and look at it afterwards need `QPointer`s.
- **Test to add**: the evidence test in `tst_commands`: a window made, shown and closed is gone
  after the deferred deletions ran (`QPointer` is null), and the process has the threads it had.
- **Related**: ADR 0042 and ADR 0034 (the queues' destructors, which today run only at quit),
  CLAUDE.md section 4 (ownership). No duplicate in the other area files.
- **Format impact**: no
- **Verification**: holds, severity kept (low; it would be medium only if memory ran out in
  practice, which needs dozens of large documents opened in windows of their own in one
  session). Read `closeEvent`, the five places that make a main window (`main.cpp:25`,
  `mainwindow.cpp:1348`, `:2124`, `:2133`, `:2277`), `TabletApplication::exit` and
  `Autosave::stop`: nothing deletes a closed window, and two of the places say in a comment
  that closing does. Rebuilt and re-ran the evidence (5 of 5 windows alive, threads 2, 26, 21)
  and measured what an empty closed window keeps. Corrected: the draft said `~QApplication`
  deletes the windows at quit; it does not (Qt source read, and shown by `quit_leaves_windows`). Not measured: a closed window that showed a
  large PDF (closing a window with a freshly opened PDF asks whether to save, which my test did
  not answer).
- **Fix group**: G-09

### F-035 · low · Document model and undo · A text opened and closed with nothing typed jumps above what was drawn over it, and the saved document becomes "changed"

- **Where**: `src/app/canvas/tools/texttool.cpp:197` (macro and removal when a text is opened), `:143` and `:149` (added at the end, macro closed)
- **Status**: proven (test)
- **What is wrong**: editing a text is "remove it, add it again at the end of the page" in a macro. The text always moves to the top of its page, and the macro is kept even when nothing was typed.
- **How it fails**: a page with a text and something put over it later (a filled shape, a stroke, a highlighter line, a picture). Tap the text with the text tool, then tap beside it. The text now lies above what covered it, the title shows unsaved changes and closing asks to save, and Undo has an "Edit text" step. When the text was really edited the order changes in the same way and stays so in the file.
- **Evidence**: `review/evidence/F-035/` (`tst_f035_text_reopened`, on a real `Widget`): order `TS` becomes `ST`, undo steps 2 -> 3, `isModified()` true.
- **Why it happens**: `startEditing`: `beginMacro("Edit text"); push(new RemoveElementCommand(&editor, pageNum, index));` and `finish`: `push(new AddElementCommand(&editor, m_pageNum, m_text.clone()));` (`atEnd` defaults to true) `... endMacro();` with no comparison with the text as it was.
- **Suggested fix**: put the text back at its index (`AddElementCommand(..., false, index)`, as the eraser does for the pieces of a stroke), and when text, font and colour are unchanged leave no step. One way: keep the stack untouched while the text is open (the canvas hides the element instead) and push one "replace element" command at the end only if something changed; `Widget::snapshot()` already has a special case for the text being typed.
- **Test to add**: the evidence test, in `tst_commands` next to `textIsOneUndoStep`.
- **Related**: ADR 0016 says that selecting and letting go is a change that puts elements on top; it says nothing of the kind for text. `MainWindow::pageSettingsOf` (`mainwindow.cpp:2528`) likewise pushes a "Page Settings" macro when OK is pressed with nothing changed (read only, not run).
- **Format impact**: no.
- **Verification**: holds, severity kept. Read `TextTool::startEditing` and `finish` (`texttool.cpp:197`–`199`, `:142`–`:150`): remove + add-at-end in a macro, closed unconditionally, no comparison with the old text. ADR 0016 accepts a new order only for selections ("selecting and letting go is a change"), and ADRs 0010 and 0014 say nothing about text changing its place. Rebuilt and re-ran the evidence test (real `Widget`, real taps): order `TS` -> `ST`, undo steps 2 -> 3, `isModified()` true after a saved state. What the user sees is small (a text hidden under an opaque shape or picture comes to the front; a save prompt for nothing), so low is right.
- **Fix group**: G-08

### F-036 · low · Document model and undo · Redoing a cut puts the cut elements back on QInk's clipboard, over what was copied since

- **Where**: `src/core/editing/commands.cpp:475` (`CutCommand::redo`); `src/app/canvas/widget.cpp:2376` (`Widget::cut`), `:2253` (`Widget::paste`)
- **Status**: proven (test)
- **What is wrong**: the cut command writes the clipboard object each time it is redone. The system clipboard is written once, by `Widget::cut`, so after a redo the two can differ.
- **How it fails**: cut A, undo. Copy B without touching this window's history: in another QInk window (all windows of a process share one clipboard object, `Widget::clipboard()`) or with Copy in the Saved list (`mainwindow.cpp:2402`, `Widget::copyElements`, no undo step). Back in the first window, redo. Paste in QInk now pastes A (`Widget::paste` prefers its own copy while `QClipboard::ownsClipboard()` is true, as it is on a real desktop after QInk copied), other programs and another QInk process paste B. A second form, which needs no clipboard ownership: after the undo, Copy Page in another window (QInk's clipboard is emptied on purpose, `widget.cpp:2127`, "the clipboard holds a page now, not elements to paste"); redo in the first window, and Paste pastes A again.
- **Evidence**: `review/evidence/F-036/`. `tst_f036_cut_redo_clipboard` (core only): after the redo the clipboard holds 1 element (the cut one), not the 2 copied last. `tst_f036_paste_after_redo` (real `Widget`s, added by the verifier): after Cut, Undo, Saved-list Copy, Redo, QInk's clipboard holds 1 element and the system clipboard 2; after Cut, Undo, Copy Page in a second window, Redo, `Widget::paste()` pastes the cut stroke (one new undo step) though a page was copied last.
- **Why it happens**: `CutCommand::redo()`: `m_clipboard = previousSelection;` on every redo; `Widget::cut()` calls `putOnSystemClipboard(m_clipboard)` only when the user cuts.
- **Suggested fix**: copying is not part of the undoable change. Let `Editor::cut` copy to the clipboard once, before pushing, and let the command only take the selection away (what `DeleteCommand` does).
- **Test to add**: the first evidence test in `tst_editor`, the two functions of the second in `tst_commands` (next to `copiedPageIsNoElementsToPaste`).
- **Related**: none.
- **Format impact**: no.
- **Verification**: holds, severity kept; status raised from "for the editor only" to proven on a real canvas. Read `CutCommand::redo` (`commands.cpp:475`), `Widget::cut`, `copyElements`, `copyPage`, `paste` and the Saved list's Copy; rebuilt and re-ran the core test, and wrote and ran `tst_f036_paste_after_redo` on real `Widget`s (see Evidence). Limit of the proof: the offscreen platform never reports `ownsClipboard()`, so for the Saved-list form the wrong Paste itself could not be run there (the two clipboards differing is shown; which one Paste takes on a real desktop is read from `widget.cpp:2253`); for the Copy Page form the wrong Paste is shown directly. Low: it needs a redo of a cut after copying something elsewhere, and nothing is lost.
- **Fix group**: G-08

### F-037 · low · Document model and undo · A page or selection assigned to itself loses all its elements (latent: no caller does it today)

- **Where**: `src/core/model/page.cpp:51`
- **Status**: proven (test)
- **What is wrong**: the assignment has no check for self-assignment: it clears its elements, then clones them from the source, which is the same, now empty, page.
- **How it fails**: no caller at this commit assigns a page or a selection to itself (searched: the commands assign copies they keep, `Widget::copyElements` is called with the editor's selection or a kept drawing). It is a trap for the next caller, for example `copyElements(m_clipboard)`: the elements are gone without any message.
- **Evidence**: `review/evidence/F-037/` (`tst_f037_page_self_assignment`, core only): a page with 2 elements and a selection with 1 have 0 after `x = x`.
- **Why it happens**: `Page::operator=` starts with `m_elements.clear(); size_t numElements = page.m_elements.size();` and then clones `page.m_elements[i]`; there is no `if (this == &page) return *this;`.
- **Suggested fix**: return early on self-assignment, or copy and swap. The copy constructor and the assignment also leave `m_dirtyRect` out, which is harmless today (the renderer clears every page's rectangle after drawing) but worth a comment.
- **Test to add**: the evidence test, in `tst_model`.
- **Related**: CLAUDE.md §4 (value semantics for model objects).
- **Format impact**: no.
- **Verification**: the code is as described and the evidence test fails as claimed (page 2 -> 0 elements, selection 1 -> 0; rebuilt and re-run, plain build). Not reachable from the application at this commit: I searched every assignment of a `Page` or `Selection` in `src/` (the commands assign between the editor's selection and a copy they keep; `Widget::copyElements` is called with the editor's selection or a kept drawing, never with `Widget::clipboard()`; `SelectTool` assigns a local; `Widget::cloneFrom` assigns from another widget; the move assignment is defaulted, so standard algorithms on pages do not go through this operator). Kept as a low, latent defect rather than dropped: a value type that silently destroys its content on `x = x` breaks the value semantics CLAUDE.md §4 asks for, the fix is one line, and the fixer should know. It is not a 1.0 blocker.
- **Fix group**: G-08

### F-038 · low · Document model and undo · A mirrored stroke would get a pen width that is not a number (latent: nothing in the application mirrors today)

- **Where**: `src/core/model/stroke.cpp:446` (`Stroke::transform`)
- **Status**: proven (test)
- **What is wrong**: the pen width is scaled by `sqrt(_transform.determinant())`. For a transform that mirrors, the determinant is negative and the width becomes NaN.
- **How it fails**: not from the window today: resizing keeps both factors above 0.01 (`selecttool.cpp:357`), turning and moving have determinant 1. Any later "flip" action, or a resize allowed to cross over, would give strokes a NaN width, which the file then keeps (`width="nan"`).
- **Evidence**: `review/evidence/F-038/` (`tst_f038_mirrored_stroke`, core only): pen width `nan` after `QTransform::fromScale(-1, 1)`, alone and through `Selection::transform`.
- **Why it happens**: `qreal s = sqrt(_transform.determinant()); ... this->penWidth = this->penWidth * s;` (`stroke.cpp:448`–`451`).
- **Suggested fix**: `sqrt(std::abs(determinant))`.
- **Test to add**: the evidence test, in `tst_model`.
- **Related**: F-018 (numbers that are not finite entering the model).
- **Format impact**: no.
- **Verification**: the code is as described (`stroke.cpp:446`–`452`) and the evidence test fails as claimed (width `nan`; rebuilt and re-run, plain build). Not reachable from the application at this commit: `Element::transform` is called only from `Selection::transform` and `Selection::finalize` (`selection.cpp:286`, `:311`), and every transform that reaches them is a move, a turn, a resize with both factors above 0.01 (`selecttool.cpp:357`–`367`; the box is padded to at least 10 points by `Selection::finalize`, so the factors cannot be NaN either) or the fixed 0.5 of a pasted picture (`widget.cpp:2565`): the determinant is always positive. No file format carries a transform for strokes. Kept as a low, latent defect rather than dropped, because the fix is one word and a NaN width would be written to the file by the first feature that mirrors; it is not a 1.0 blocker and may be left out of the fix list without risk.
- **Fix group**: G-08

### F-054 · low · Canvas and drawing · In a document of several thousand pages the ink lags behind the pen: every repaint while the pen is down costs 2 ms at 1,000 pages, 20 ms at 3,000 and 65 ms at 5,421

- **Where**: `src/app/canvas/widget.cpp:867-897` (`Widget::paintEvent`, the `State::DRAWING` branch), `src/core/view/pagelayout.cpp:26-41` (`pageLeft`, `widestPage`)
- **Status**: proven (test)
- **What is wrong**: while the pen is down, each paint event walks all pages and calls `layout.pageLeft(i)` for every one before it looks whether the page is in the repainted rect. `pageLeft` calls `widestPage()`, which walks all pages again. One repaint of 41 pixels therefore costs pages x pages steps.
- **How it fails**: open a long document (ADR 0039-0041 name a stress file of 5,421 pages) and write. Measured on an optimized build, blank A4 pages, zoom 1 (what is on the pages does not matter, the cost is the loop): the repaint after one pen move takes 0.008 ms with 1 page, 0.03 ms with 100, 0.19 ms with 300, 0.55 ms with 500, 2.2 ms with 1,000, 8.6 ms with 2,000, 19.6 ms with 3,000 and 63 to 66 ms with 5,421 (four times the cost for twice the pages). So a 1,000-page textbook is not affected (2.2 ms is an eighth of a 60 Hz frame); ADR 0042's own goal for work on the GUI thread (8 ms) is passed at about 1,900 pages; at 60 Hz a frame is 16.7 ms: from about 2,800 pages (2,000 on a 120 Hz screen, fewer on a slower machine than this one) the GUI thread cannot repaint once per frame while writing, and at 5,421 pages the ink appears at about 15 frames a second and pen events queue behind the paints. The idle branch (lines 907-919) culls pages first and does not have this cost.
- **Evidence**: `review/evidence/F-054/` (`tst_penpathcost.cpp`, function `repaintWhileDrawingDoesNotGrowWithThePageCount`, and the table of `bench` in `measured-optimized.txt`). `QT_QPA_PLATFORM=offscreen build-rel/bin/tst_penpathcost repaintWhileDrawingDoesNotGrowWithThePageCount`.
- **Why it happens**: `for (size_t i = 0; i < buffers.size(); ++i) { ... const QRectF pageRect(layout.pageLeft(i), pageTop, page.pixelWidth(m_zoom, dpr) / dpr, ...); const QRectF rectTarget = pageRect.intersected(event->rect());` and `PageLayout::pageLeft`: `return (widestPage() - m_document.pages[pageNum].pixelWidth(m_zoom)) / 2;` with `widestPage()` a loop over `m_document.pages`. The comment above the loop ("Every page is copied, not just the one being drawn on") explains why all pages are visited, not why each visit is O(pages).
- **Suggested fix**: test the page's vertical extent against `event->rect()` before anything else, as the idle branch does, and take `widestPage()` once before the loop (or give `PageLayout` cached page tops and the widest width, computed once per layout: see the design note on `PageLayout`). The same change removes the O(pages) part of the pen event itself (`layout.toPage` twice per move in `PenTool::move`, 0.006 ms -> 0.042 ms at 5,421 pages).
- **Test to add**: in `tst_drawing`: with 3,000 blank pages, count the calls or bound the time of a paint event in `State::DRAWING` relative to the same with one page (the evidence function does the latter); ADR 0042's table should gain a row "repaint under the pen, 5,421 pages".
- **Related**: ADR 0042 (its "one pen event" row measures the event without the repaint that follows; its sentence "a pen event costs 0.01-0.02 ms whatever the page holds" is true as written, it says nothing about the page count); ADRs 0039-0041 (the 5,421-page stress file); F-053 (same branch); F-056.
- **Format impact**: no
- **Verification**: read the loop and `PageLayout::pageLeft`/`widestPage` (as described: pages x pages steps a paint event in the pen's branch only), rebuilt the test against the optimized build and re-ran it with rows added for 100, 500, 1,000 and 2,000 pages (README); the reviewer's figures reproduce (19.6 against 19.5 ms, 65.6 against 62.7 ms). Severity lowered from medium to low: nothing is lost, and up to 1,000 pages, the long document one meets, the cost is 2.2 ms and cannot be seen; it is plain to see only in documents of 3,000 pages and more, which are rare, though the project's own stress file is one of them. If the owner counts that file as supported use, this is medium.
- **Fix group**: G-11

### F-055 · low · Canvas and drawing · The edge of a thick stroke is cut off on the screen until the pen is lifted, and a stroke that left the page looks different until then

- **Where**: `src/app/canvas/tools/pentool.cpp:147-150` (the rect), `src/app/canvas/tools/pentool.cpp:91-97` and `:152-154` (part ended at the page edge)
- **Status**: proven (test)
- **What is wrong**: the rect repainted after a pen move is the box of the two pen positions grown by `int(penWidth * zoom / 2) + 2`. That leaves out (a) pressure: a segment is drawn up to 1.25 times the pen width (`m_maxWidthMultiplier`), so its half width is `0.625 * penWidth * zoom`; (b) one pixel on each side whenever the pen moves left or up, because `QRect(from, to).normalized()` swaps corners as `x1 = x2 + 1; x2 = x1 - 1`; (c) the whole stroke part that `finishStrokePart()` paints again (`paintStroke(m_pageNum, m_stroke, false)`) when the pen leaves the page with the tip still down: only the last segment's rect is repainted.
- **How it fails**: (a) Very Thick pen (5.67 pt) at zoom 10 with full pressure: the stroke is 71 px wide, the repainted rect reaches 30 px from the pen's path, the ink 35.4 px: on the outside of every curve the outer 5 px are missing on the screen (flat cuts) until pen-up. It starts where `0.125 * penWidth * zoom > 2`, that is Very Thick from zoom 2.8 and Thick (2.26 pt) from zoom 7. 2,874 screen pixels were stale after a 120-move stroke at scale 1. (c) At zoom 1, draw out over the right page edge and back without lifting: the part before the edge is repainted in the page's picture in its final look but the screen keeps the thinner segment-by-segment look, except in rects repainted later; 2,249 pixels differ. Everything is right after pen-up (`PenTool::release` repaints all).
- **Evidence**: `review/evidence/F-055/README.md`; the test is `review/evidence/F-053/tst_canvasrepaint.cpp`, functions `veryThickPenAtHighZoomIsRepaintedWhole` and `strokePartEndedAtThePageEdgeIsRepainted` (both fail at every scale).
- **Why it happens**: `QRect updateRect(drawnFrom.toPoint(), drawnTo.toPoint()); const int rad = static_cast<int>(m_stroke.penWidth * m_host.zoom() / 2.0) + 2; updateRect = updateRect.normalized().adjusted(-rad, -rad, +rad, +rad);`. `PageRenderer::paintStroke` already computes a better box for its own bookkeeping (`pad = stroke.penWidth * zoom + 2.0`, `pagerenderer.cpp:731`), the pen tool does not use it.
- **Suggested fix**: build the rect from `QRectF(drawnFrom, drawnTo).normalized()` grown by half the widest width of the segment (`penWidth * zoom * max(pressure) / 2`) plus 2 for antialiasing, then `toAlignedRect()`. After `finishStrokePart()` repaint the part's bounds (or do not paint the part a second time there: the document command draws it again at pen-up anyway). Better still, let `paintStroke` return the rect it touched and repaint exactly that.
- **Test to add**: the two evidence functions, in `tst_drawing`: after pen moves with the events processed, the screen read back equals the screen after a full `update()`.
- **Related**: F-053; ADR 0042.
- **Format impact**: no
- **Verification**: read `PenTool::move` and `finishStrokePart` (as quoted; `QRect::normalized()` does give up a pixel on each side when it swaps, and the pressure factor goes up to `m_maxWidthMultiplier = 1.25`); rebuilt and re-ran both functions at scale 1, where the comparison with `update()` is sound: 2,874 and 2,249 pixels, as claimed. Case (a) needs a thick pen, a high zoom and full pressure together, case (c) is the difference between the look segment by segment and the final look, which every stroke goes through at pen-up anyway; both heal at pen-up. Low kept.
- **Fix group**: G-10

### F-056 · low · Canvas and drawing · A pen event costs more the longer the stroke already is: ten times ADR 0042's figure after 8,000 points

- **Where**: `src/core/model/stroke.cpp:123-140` (`Stroke::paint` with `last == true`), called from `src/app/canvas/pagerenderer.cpp:726` for every pen move
- **Status**: proven (test)
- **What is wrong**: to draw the newest segment, `Stroke::paint` loops over all segments of the stroke, and for each one sets the pen's width, sets the pen on the painter (the painter shares the `QPen`, so `setWidthF` detaches and allocates) and, even for a solid line, computes a `QLineF` length for the dash offset. Only the last iteration draws. The cost of a pen event is linear in the points the stroke has, a whole stroke quadratic.
- **How it fails**: measured on an optimized build: the first 800 moves of a stroke cost 0.012 ms each, moves 7,200 to 8,000 cost 0.108 ms each; in a 2,000-move stroke 0.006 ms at the start and 0.034 ms at the end. A long unbroken stroke (shading, a long underline with a 266 Hz pen: 8,000 points in 30 s) pays ten times ADR 0042's figure per event by its end. Still far below a frame, so nobody sees it today; it is the kind of per-event work the owner asked to have flagged, and it grows without bound with the stroke.
- **Evidence**: `review/evidence/F-056/README.md`; the test is `review/evidence/F-054/tst_penpathcost.cpp`, function `penEventCostDoesNotGrowWithTheStroke`.
- **Why it happens**: `for (int j = 1; j < points.length(); ++j) { ... pen.setWidthF(tmpPenWidth); painter.setPen(pen); if (last == false) { drawLine } else if (last == true && j == points.length() - 1) { drawLine } if (tmpPenWidth != 0) dashOffset += 1.0 / tmpPenWidth * QLineF(...).length(); }`.
- **Suggested fix**: for `last`, start the loop at the last segment when the pattern is solid; for a dashed pattern keep the running dash offset in the caller (the pen tool) or in the stroke being drawn, so that it is not summed again from the start at each event.
- **Test to add**: the evidence function in `tst_drawing` (cost of the last tenth of an 8,000-move stroke below three times the first tenth), or a count of `QPainter::setPen` calls through a recording paint device.
- **Related**: ADR 0042 (table row "One pen event 0.009-0.022 ms"; its sentence "a pen event costs 0.01-0.02 ms whatever the page holds" is about the page and stays true; the stroke's own length is what it does not mention); F-054.
- **Format impact**: no
- **Verification**: read `Stroke::paint` (the loop sets the pen and sums the dash offset for every segment and draws only the last when `last` is true) and its only per-move caller `PageRenderer::paintStroke`; re-ran the evidence function on the optimized build: 0.0135 ms a move for the first 800 moves, 0.109 ms for the last 800 of 8,000, FAIL as claimed. Title corrected (the ADR is not contradicted). No effect a user can see; kept as low because the owner asked for per-event work to be flagged.
- **Fix group**: G-11

### F-057 · low · Canvas and drawing · In a document of thousands of pages the last pages cannot be reached once the zoomed canvas is taller than 16,777,215 pixels

- **Where**: `src/app/canvas/widget.cpp:130-152`, `:1856`, `:1921` (`resize(getWidgetGeometry().size())`), `src/core/view/pagelayout.cpp:69-79` (`PageLayout::canvasSize`)
- **Status**: proven (test)
- **What is wrong**: the canvas is one `QWidget` as tall as all pages together. Qt cuts a widget's size at `QWIDGETSIZE_MAX` (16,777,215) without a word, so everything below that height does not exist on the screen. Nothing in QInk checks or tells.
- **How it fails**: 6,000 blank A4 pages at zoom 3.4 need 17,237,990 px; the widget is 16,777,215 px high. Scrolling, Last Page, the Pages panel and `scrollDocumentToPageNum` all end at page 5,840; pages 5,841 to 6,000 cannot be seen or written on until the user zooms out. For A4 pages the limit is passed when `pages x (842 x zoom + 10) > 16,777,225`: from 19,692 pages at zoom 1; at the zoom a document opens with (fit to width: 2.25 in a view 1,340 px wide, 3.1 in one of 1,850 px, 4.2 in one of 2,500 px) from about 8,800, 6,400 and 4,700 pages; from 1,991 pages at zoom 10, the largest zoom the interface gives (`MAX_ZOOM`; Zoom In, Ctrl+wheel and pinch all go through `Widget::setZoom`, which clamps to it). Seen the other way: 3,000 pages above zoom 6.6, and 5,421 pages (the stress file of ADRs 0039-0041) from zoom 3.67, which is one Zoom In step from fit-width in a 1,920 px window and less than fit-width in a 2,560 px one. A document of 1,000 A4 pages is never affected. Taller pages count for more. The limit is in logical pixels, so the display scale does not matter. The user is told nothing; zooming out brings the pages back, and nothing in the document is harmed. The page layout itself (`pageTop`, `pageAt`) still counts the cut pages, so page numbers and positions past the end disagree with what is shown.
- **Evidence**: `review/evidence/F-057/` (`tst_canvaslimits.cpp`, function `lastPageCanBeReached`). `QT_QPA_PLATFORM=offscreen build/bin/tst_canvaslimits lastPageCanBeReached`.
- **Why it happens**: `resize(getWidgetGeometry().size())` with `getWidgetGeometry()` = `QRect(QPoint(0, 0), pageLayout().canvasSize())`; `QWidget::resize` bounds the size by the maximum size, `QWIDGETSIZE_MAX` by default. `canvasSize()` sums the heights in an `int`, which is the next limit (2^31).
- **Suggested fix**: for 1.0, bound the zoom by the document: in `Widget::setZoom` clamp to the largest zoom at which `canvasSize().height() <= QWIDGETSIZE_MAX`, and say so in the status bar when the bound is reached (also after pages are added). The real cure is a canvas that is not as tall as the document: a widget of the viewport's size (or a `QAbstractScrollArea` subclass) that maps a 64-bit scroll position to pages itself; with cached page tops this also answers F-054.
- **Test to add**: the evidence function in `tst_commands` (canvas on a real `Widget`): after `pageLast()` in a 6,000-page document at zoom 3.4, `currentPage()` is the last page (or, with the zoom bound, the zoom is below 3.4 and the last page is reached).
- **Related**: ADRs 0039-0041 (long documents are a stated goal); F-054; F-006 (page sizes from a file: one very tall page passes the same limit).
- **Format impact**: no
- **Verification**: read `resize(getWidgetGeometry().size())` at the three places and `PageLayout::canvasSize`; re-ran the evidence function (widget 16,777,215 px high where 17,237,990 are needed; the scroll bar ends at 16,776,631, and Last Page and `scrollDocumentToPageNum(last)` both end on page 5,840 of 6,000). Checked that the zoom is reached through the interface and what the largest zoom is (10; real-size zoom can exceed it only on a screen reporting over 360 logical pixels an inch with the calibration at its limit of 2). Page counts added for zoom 1, fit-width and 10. Severity lowered from medium to low: it takes 2,000 pages at the largest zoom, or 4,700 and more at the opening zoom on a large screen; zooming out is the way round, and nothing is lost. If the owner counts the 5,421-page stress file as supported use, this is medium: that file loses its last pages at an everyday zoom.
- **Fix group**: G-11

### F-062 · low · Canvas and drawing · Every pen, mouse and touch event asks the window system for the keyboard state

- **Where**: `src/app/canvas/widget.cpp:1099` (`Widget::handlePointer`)
- **Status**: unproven
- **What is wrong**: each pointer event, moves included, calls `qApp->queryKeyboardModifiers()`. Unlike `keyboardModifiers()`, which returns what Qt already knows, this asks the platform: on X11 (xcb) it is a request to the X server and a wait for its answer, per pen event, on the GUI thread, on the path ADR 0042 measures in hundredths of a millisecond.
- **How it fails**: nothing visible on a local, idle X server, and nothing at all on Windows and macOS. With a busy or remote X server (X over the network, a server busy drawing for another program) each pen event waits for a round trip, and a 266 Hz pen queues events behind it. The offscreen platform used for all measurements here answers at once, so ADR 0042's figures and mine do not contain this cost.
- **Evidence**: none. To prove it: on an X11 session, run the pen benchmark of `review/evidence/F-054/tst_penpathcost.cpp` with `QT_QPA_PLATFORM=xcb` (the review's rules allow offscreen only) and compare with the call replaced by `event.modifiers`; or count the X requests per pen move with `xtrace`/`strace -c`.
- **Why it happens**: `// Under Linux the keyboard modifiers are not reported to tablet events; this works everywhere.` followed by `const ToolEvent rawEvent{event.pos, pressure, qApp->queryKeyboardModifiers()};`. In Qt 6.8.3 `QGuiApplication::queryKeyboardModifiers()` goes to the platform's key mapper. On xcb that is `QXcbKeyboard::queryKeyboardModifiers()` (`qxcbkeyboard.cpp:387-393`), which calls `QXcbCursor::queryPointer`, whose first statement is `auto reply = Q_XCB_REPLY(xcb_query_pointer, c->xcb_connection(), root);` (`qxcbcursor.cpp:562`): one request to the X server and a wait for its reply, each call. On Windows it is four `GetKeyState` calls (`qwindowskeymapper.cpp:1323-1332`), which read the thread's own key state; on macOS `NSEvent.modifierFlags` (`qapplekeymapper.mm:358`). The comment is out of date: the xcb plugin fills a tablet event's modifiers from the XInput event itself (`keyboard()->translateModifiers(ev->mods.effective)`, `qxcbconnection_xi2.cpp:1597` and `:1676`). The Wayland plugin is in another Qt module whose sources are not on the review machine; from memory it answers from the state it already holds, which was not checked.
- **Suggested fix**: ask once at the press (and when a key event arrives while a gesture runs) and keep the answer for the moves, or use the event's own modifiers where the platform fills them and fall back to the query only at the press.
- **Test to add**: in `tst_input`, a pen stroke with Shift held in the synthetic events' modifiers behaves as today (whatever the tools do with Shift), so that the change is safe; the cost itself needs the benchmark on xcb.
- **Related**: ADR 0042 (pen path); area 07 (input); F-056.
- **Format impact**: no
- **Verification**: decided by reading Qt 6.8.3's platform plugins, lines above: a synchronous round trip to the X server for every pen, mouse and touch event on xcb, cheap on Windows and macOS, Wayland not checked (sources absent). Real on xcb, so kept; it stays `unproven` because the cost can only be measured on an X11 session, which the review's rules exclude. On a local X server a round trip is of the order of the pen event itself or a few times it, so low is right.
- **Fix group**: G-11

### F-046 · low · Tools · A tap with a shape tool leaves an invisible or speck-sized element and an undo step

- **Where**: `src/app/canvas/tools/shapetool.cpp:335` (`release`), `:95` (`press`)
- **Status**: proven (test)
- **What is wrong**: Pen down and up in one place with any dragged shape (line, arrows, rectangle, square,
  ellipse, circle, triangles, axes) adds a stroke whose 2 to 101 points are all the same point. The pen and the
  highlighter turn such a stroke into a dot (`Stroke::finalize()`); the shape tool adds it as it is.
- **How it fails**: Choose Line and tap the page (a pen bouncing, a palm, a tap meant for a button): nothing is
  seen, but the page has a new element, the document is "changed", and the next Undo seems to do nothing. With the
  other shapes a speck of about 2 x 2 pixels appears. The elements are saved, exported and selected by Select All
  (whose box then reaches to them). The saved files open again, in `.qink` and in `.xopp`: nothing is lost or
  made unreadable.
- **Evidence**: `review/evidence/F-046/` (`tst_f046.cpp`): all ten shapes: 1 element with extent 0 x 0, 1 undo step;
  the line paints 0 pixels. `tst_f046_files.cpp` (passes): what the tapped shapes become in a file.
- **Why it happens**: `ShapeTool::release()` always does `updateStroke(event.pos, ...)` and
  `undoStack().push(new AddElementCommand(..., m_stroke.clone()))`; there is no check that the shape has any size.
  A filled shape (`fill >= 0`) of no size is added the same way.
- **Suggested fix**: In `release()`, when the shape's points span less than a small distance (for example less
  than the pen's width, or the 1 point `Stroke::finalize()` uses), add nothing: clear the overlay and go back to
  IDLE. (Turning it into a dot, as the pen does, is the other option; a "line" that is a dot is rarely wanted.)
- **Test to add**: `tst_shapes` or `tst_commands`: `shapeTap` of `tst_f046.cpp`, for every shape: no element, no undo step.
- **Related**: ADR 0023 (shapes menu), ADR 0024 (fill and line ends).
- **Format impact**: no
- **Verification**: Code read (`ShapeTool::release` adds the stroke without any size check); reviewer's test re-run on the plain build: all ten shapes fail as described. Because of F-005 the verifier also saved the tapped shapes (`tst_f046_files.cpp`, added to the evidence): each is written to `.qink` and `.xopp` and read back whole, with and without fill, and the eraser neither crashes on nor splits such a stroke (read: `QLineF::intersects` gives no intersection for a segment of no length). Severity lowered from medium to low: nothing is lost or made unreadable, the mark is no larger than a pen dot, and Undo removes it.
- **Fix group**: G-14

### F-052 · low · Tools · A text of only spaces or line breaks is added as an element nobody can see

- **Where**: `src/app/canvas/tools/texttool.cpp:142`
- **Status**: proven (test)
- **What is wrong**: `finish()` adds the text unless it has no characters at all. A text of spaces, tabs or line
  breaks is added: it paints nothing, its box is 0 wide, and it is one undo step that marks the document changed.
- **How it fails**: Open the text editor, press Return or space by mistake, tap elsewhere. Nothing shows, but the
  page has a text element; Undo then seems to do nothing, and Select All's box reaches to the unseen text.
- **Evidence**: `review/evidence/F-052/` (`tst_f052.cpp`): element `"  \n"` with box `QRectF(200,195.5 0x21.48)`.
- **Why it happens**: `if (m_text.m_text.size() != 0) { auto addElem = new AddElementCommand(...); ... }`.
- **Suggested fix**: Add the text only when `!m_text.m_text.trimmed().isEmpty()`; when an existing text was edited
  down to white space, treat it as emptied (removed), as an empty one is today.
- **Test to add**: `tst_commands`: `whitespaceText` of `tst_f052.cpp`.
- **Related**: F-008 (what the editor lets into a text), F-035, F-046 (the same kind of unseen element).
- **Format impact**: no
- **Verification**: Code read (`texttool.cpp:142` tests `size() != 0` only); test re-run on the plain build as well as ASan: fails as described (element `"  \n"`, box 0 wide, one undo step). Saved and read back by the verifier in `.qink` and `.xopp` (`review/evidence/F-046/tst_f046_files.cpp`, `whitespaceTextFile`): both files open and give the text back, so it stays low.
- **Fix group**: G-15

### F-063 · low · Tools · A lasso round a full page stops the window when the pen is lifted, and dragging a large selection costs more the more ink it holds

- **Where**: `src/app/canvas/tools/selecttool.cpp:95-97` (release), `src/core/editing/commands.cpp:120` and `:195`,
  `src/core/model/page.cpp:313-331` (`getElements`), `src/core/model/stroke.cpp:417-440` (`containedInPolygon`)
- **Status**: proven (test)
- **What is wrong**: Lifting the pen after a lasso searches the page twice, and each search tests every point of
  every stroke against every point of the lasso. Each pen move of a drag then copies the whole selection and maps
  every point of it. Both grow with the ink selected, where a move handler should cost the same whatever is selected.
- **How it fails**: On a page of 2,000 strokes (a full page of handwriting), a lasso of 800 points round the page
  stops the window for 0.5 s when the pen is lifted, and for 0.9 s with 4,000 strokes (optimized build; 2.2 s and
  5.1 s in the Debug build). A pen move of the drag costs 0.14 ms with 500 strokes selected and 1.5 ms with 4,000;
  letting go takes 0.26 s. Nothing is lost: the window stands still, and the selection trails the pen.
- **Evidence**: `review/evidence/F-063/` (`tst_f063.cpp`, the table in `README.md`, `observed-optimized.log`,
  `observed.log`). The times are from a 4-core machine that other work was sharing.
- **Why it happens**: `SelectTool::release` asks `pages[m_pageNum].getElements(polygon).empty()` (which clones every
  element found, to throw the list away), then `CreateSelectionCommand` runs `getElements(m_selectionPolygon)` again
  and clones each element once more into the selection. `Stroke::containedInPolygon` calls
  `selectionPolygon.containsPoint(points.at(j), Qt::OddEvenFill)` for each point: 800 edges for each of 160,000
  points here, 391 ms for one search. For the drag, `TransformSelectionCommand`'s constructor has
  `selection = editor->selection();` (a copy of every element) for each pen move, and `redo()` maps every point.
- **Suggested fix**: Search once (give the command the elements found, or ask the page only whether any element is
  inside). In `containedInPolygon`, take a stroke whose box lies inside a box that the lasso contains without testing
  its points, and thin the lasso (it has a point every pixel or less) before the search. For the drag, move the
  picture while the pen is down and push one command at pen-up, which is also what F-034 needs.
- **Test to add**: `tst_commands`: count the calls instead of the time, so that the test is not flaky: one
  `getElements` for each lasso (a counter in a test page, or a test of `CreateSelectionCommand` taking the found
  elements), and one undo command, built once, for each drag.
- **Related**: F-034 (one command for each gesture), F-058 (the selection's picture), F-056 (the pen's own move
  cost), ADR 0042 (what a pen event may cost).
- **Format impact**: no
- **Verification**: Code read: `SelectTool::release` (`selecttool.cpp:95-97`) searches the page with `getElements(...).empty()` and `CreateSelectionCommand`'s constructor (`commands.cpp:120`) searches it again; `TransformSelectionCommand`'s constructor (`commands.cpp:195`) copies the selection for each pen move. Test rebuilt against an optimized build (GCC RelWithDebInfo) and re-run: pen-up 122, 494 and 938 ms for 500, 2,000 and 4,000 strokes, a pen move of the drag 0.14, 0.80 and 1.67 ms: the README's numbers within a few percent. The lasso of 800 points and 2,000 strokes of 40 points are what a pen at 133 to 200 Hz and a full page of handwriting give. Kept at low: the window stands still, nothing is lost. The test's limits are times, so as a regression test it needs the call counts the finding proposes.
- **Fix group**: G-12 (after F-058)

### F-064 · low · Tools · A zoom change during a shape drag moves the shape's start to a place the pen never was

- **Where**: `src/app/canvas/tools/shapetool.cpp:103` and `:200` (also `selecttool.cpp:35` and `:48`)
- **Status**: proven (test)
- **What is wrong**: The shape tools keep where the pen went down in canvas pixels and turn it into a page point
  again at every move, with the zoom of that moment. When the zoom changes while the pen is down, the start of the
  shape lands on another place of the paper. The pen and the highlighter handle a zoom during a stroke
  (`aboutToZoom()`); the shape tools and the rectangle select do not.
- **How it fails**: Start a rectangle at page point (200, 200) at 100 %, keep the button or pen down, zoom in one
  step (Ctrl + wheel, or the Zoom In shortcut), go on and lift. The rectangle starts at (166.7, 166.7): 47 points
  from where it was begun, and the far corner is under the pen. The preview jumps in the same way, so the user can
  see it and undo, but the shape that is stored is not the one that was begun.
- **Evidence**: `review/evidence/F-064/` (`tst_f064.cpp`): line, rectangle and ellipse all get the box
  `QRectF(166.667,166.667 83.3333x66.6667)` for a pen that went down at (200, 200).
- **Why it happens**: `press` has `m_firstMousePos = event.pos;` and every move has
  `const QPointF start = limitToPage(snapped(layout.toPage(m_firstMousePos, m_pageNum)));` with the layout of the
  new zoom. `Widget::setZoom` calls `m_gestureTool->aboutToZoom()`, which `ShapeTool` and `SelectTool` do not
  override. The rectangle select has the same two lines (read, not tested: there the selected region moves, and
  nothing in the document changes).
- **Suggested fix**: Keep the start as a page point (taken once in `press`, after `snapped` and `limitToPage`), and
  turn it into canvas pixels only for drawing. The same for the rectangle select.
- **Test to add**: `tst_input` or `tst_commands`: `zoomDuringShapeDrag` of `tst_f064.cpp`, with a row for the
  rectangle select.
- **Related**: F-046 (the other way a shape tool stores a shape that was not drawn). No ADR found that speaks of a
  zoom during a gesture; the comment in `Widget::setZoom` ("A tool at work goes on on the pictures it has") shows
  the case is meant to work.
- **Format impact**: no
- **Verification**: Code read: `ShapeTool::press` keeps `m_firstMousePos` in canvas pixels (`shapetool.cpp:103`) and `updateStroke` maps it with the layout of the moment (`:200`); `Widget::setZoom` (`widget.cpp:1892`) calls `aboutToZoom()`, which only the pen and the highlighter override, so a zoom during a gesture is a case the code means to handle. Test re-run on the plain build as well as ASan: line, rectangle and ellipse all start at (166.7, 166.7) instead of (200, 200). The test calls `Widget::zoomIn()`, the slot of the always enabled Zoom In action (its shortcut, or Ctrl + wheel, with the button held). Kept at low: needs a zoom with the pen down, the preview shows the jump, Undo removes the shape.
- **Fix group**: G-13 (after F-044)

### F-067 · low · Tools · Snap to Grid snaps to 2.5 mm, not to the 5 mm the manual and ADR 0028 state, and no test covers it

- **Where**: `src/app/canvas/widget.cpp:1825-1831` (`pagePosToGrid`), `src/app/canvas/widget.h:579`;
  `docs/QInkDoc.md:103`; `docs/adr/0028-page-backgrounds.md:58-61`
- **Status**: proven (test)
- **What is wrong**: With Snap to Grid on, positions are rounded to half the grid width, 7.09 points or 2.5 mm. The
  manual says "Snap to Grid snaps to 5 mm whatever the paper" and that snapped points stay on the lines and dots of
  Graph and Dotted paper "to within 0.1 mm"; ADR 0028 says "Snap to Grid stays 5 mm whatever the paper"; the member's
  own comment says "what snap to grid snaps to, 5 mm". Half of the places a point can snap to lie in the middle
  between two lines of the paper. Nothing in `tests/` switches Snap to Grid on, so neither step is checked.
- **How it fails**: Graph paper, Snap to Grid on, Line tool: put the pen down 37 mm from the page's corner and lift
  it at 62 mm. The line runs from 37.5 mm to 62.5 mm, between the paper's lines, where the manual promises 35 or 40
  and 60 or 65. The same step applies to every shape's corners, a polygon's corners, how far a selection moves and
  is resized, and where a paste or a dropped picture lands.
- **Evidence**: `review/evidence/F-067/` (`tst_f067.cpp`, `observed.log`): a line and a polygon drawn with the pen:
  corners at 37.5, 62.5, 22.5, 47.5 and 52.5 mm; both functions fail their check for multiples of 5 mm.
- **Why it happens**: `pagePosOnGrid.setX(round(pagePos.x() / (m_gridWidth / 2.0)) * (m_gridWidth / 2.0));` with
  `m_gridWidth = 14.1732` (5 mm in points, `widget.cpp:175`). The half step is older than the papers of ADR 0028; the
  ADR and the manual describe the grid width, not the step.
- **Suggested fix**: Decide which is meant. If 5 mm: round to `m_gridWidth` (then snapped corners do lie on the
  paper's lines, as the manual says). If the half step is wanted (corners on lines and in the middle of squares):
  correct the manual's sentence, ADR 0028 and the comment in `widget.h` to 2.5 mm. Either way add the test.
- **Test to add**: `tst_commands` or `tst_shapes`: the two functions of `tst_f067.cpp` (with 5.0 or 2.5 as decided),
  and one for a selection moved with Snap to Grid on.
- **Related**: ADR 0028 (page backgrounds, "One grid"); the manual's Paper section. (found by verifier)
- **Format impact**: no
- **Verification**: Found and proven by the verifier (v06) on the plain build; second check by the main session, by reading: `Widget::pagePosToGrid` (`widget.cpp:1825-1831`) rounds to `m_gridWidth / 2.0`, `m_gridWidth` is 14.1732 pt (`widget.cpp:175`, commented "what snap to grid snaps to, 5 mm" in `widget.h:579`), so the step is 2.5 mm; the manual's Paper section and ADR 0028 both say 5 mm. Holds; low, since either the code or the two documents can be the one to change.
- **Fix group**: G-16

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
- **Fix group**: G-20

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
- **Fix group**: G-20 (after F-001)

### F-060 · low · Tests · UBSan reports in three test programs: the canvas' event filter calls into its scroll area while the scroll area is being destroyed (the application itself does not reach it)

- **Where**: `src/app/canvas/widget.cpp:1495`, `:1499` (`Widget::eventFilter`), `:1552` (`Widget::viewEvent`); the fixture at `tests/tst_commands.cpp:143` (and the same in `tests/tst_drawing.cpp`)
- **Status**: proven (ASan)
- **What is wrong**: `Widget` filters the events of `m_scrollArea->viewport()` and, for every event, calls `m_scrollArea->viewport()` again to compare. When the scroll area is destroyed as a visible top-level window, `~QWidget` hides it, the hide sends events (`WindowDeactivate`, `Hide`) to the viewport, and the filter then makes a member call on an object whose `QAbstractScrollArea` part is already destroyed. That is undefined behaviour by the letter (in practice harmless: `viewport()` is not virtual and reads the d-pointer, which lives until `~QObject`).
- **How it fails**: only where the scroll area is a visible top-level window when it dies, which is what the tests' `Canvas` fixture does (`QScrollArea area;` by value, `area.show()`): the ASan+UBSan run prints the three reports in `tst_commands`, `tst_drawing` and `tst_commands_scaled`. Judged by reading and by test for the real window: `MainWindow` makes the scroll area its central widget (`mainwindow.cpp:150-151`), so it is never a top-level window; when the main window is hidden or closed the events reach the viewport while the scroll area is whole, and when the main window is destroyed its children are already hidden and get no such event. The evidence test shows no report for that ownership, closed first or destroyed while shown. Today the question does not even arise, as a closed `MainWindow` is never deleted (F-043). So: no user-visible effect; the cost is noise that hides real UBSan reports, and a trap for whoever embeds the canvas otherwise.
- **Evidence**: `review/evidence/F-060/` (`tst_canvasteardown.cpp`, README with the report and stack). `UBSAN_OPTIONS=print_stacktrace=1 build-asan/bin/tst_canvasteardown scrollAreaIsTheWindow` prints the reports; `... scrollAreaIsTheCentralWidget` prints none.
- **Why it happens**: `if (watched == m_scrollArea->viewport() && event->type() == QEvent::Paint)` (1495), `if (watched == m_scrollArea->viewport() && viewEvent(event))` (1499), `QWidget *viewport = m_scrollArea->viewport();` (1552). The canvas is a child of the viewport, so it is deleted only in `~QObject` of the viewport's parent chain, after `~QWidget` of the scroll area has hidden the window; `~Widget` does not take the filter off.
- **Suggested fix**: remember the viewport once (`QPointer<QWidget> m_viewport` set in the constructor) and compare `watched == m_viewport`; `viewEvent` can use `static_cast<QWidget *>(watched)`. Or make the tests' fixture own the scroll area as `MainWindow` does. Either removes the nine reports.
- **Test to add**: none new; the ASan+UBSan run of `tst_commands`, `tst_drawing` and `tst_commands_scaled` is the test (it should print no `runtime error`), best made a CI job with `-fno-sanitize-recover=undefined` once the reports are gone.
- **Related**: F-043 (area 03: closed windows are never deleted; if that is fixed with `WA_DeleteOnClose`, windows will be destroyed after `close()`, which the evidence test shows to be clean); area 12 (tests): **this finding belongs to the Tests area**, the application cannot reach it (see Verification); the main session may move it there.
- **Format impact**: no
- **Verification**: rebuilt the evidence with ASan+UBSan and re-ran it: `scrollAreaIsTheWindow` prints the three reports (`widget.cpp:1495:34`, `1499:34`, `1552:39`), `scrollAreaIsTheCentralWidget` (closed then deleted, and deleted while shown) prints none. Checked by reading that no ownership of the application reaches it: the scroll area is always `new QScrollArea(this)` of a `MainWindow` (`mainwindow.cpp:150`), also for New Window and Clone Window (`:2124`, `:2133`); a `MainWindow` is never deleted (F-043), a window closed during a gesture or a glide is only hidden, and at quit `~QApplication` destroys the windows' native parts without running any destructor, so the scroll area is whole whenever its viewport gets an event. In `~QWidget` (Qt 6.8.3 `qwidget.cpp:1505-1579`) the only events sent before the children are deleted go to a widget that is a visible window (`close()`), or come from `sendSyntheticEnterLeave` for a visible child; a `MainWindow` deleted while shown hides first, so its scroll area is no longer visible when its turn comes. One order would reach it and does not occur in the application: deleting the scroll area alone while its window stays shown with the pointer over the canvas. So it is test-only: low, and a matter for the tests' fixture (or the one-line change in `Widget`).
- **Fix group**: G-20

### IDs not in the list above

IDs are never reused. These were given out and are not findings of their own:

- F-022 · no finding · taken by a second reviewer for the defect that is F-004 and never used
- F-028 · A custom dash pattern imported from Xournal++ becomes a solid line when the document is saved · same as F-013, merged into it
- F-039 · Undefined float-to-int conversion in the outline of a very wide stroke · same as F-018, merged into it

## Format freeze

What 1.0 would make permanent in `.qink` (and in the formats beside it), and should therefore be
changed, or decided and written down, **before** the release. Ranked: FF-01 to FF-03 should not ship
as they are; FF-04 to FF-09 need a decision that is cheap now and expensive later; the rest are small.
Each entry is a summary: the full text, with the lines of writer and reader, samples of real output,
what other formats do and what the verifier re-ran, is in the area file named under "Full text".
IDs are never reused. Several entries can be done in **one** version step (`docversion` 8): FF-01,
FF-02, FF-07 and the parts of FF-06, FF-08 and FF-10 that change what is written.

### FF-01 · A rule for what an older QInk does with a newer file

- **Today**: a `docversion` above 7 only sets a flag and shows one notice on opening. The reader then
  takes `page`, `background`, `stroke`, `image` and `text` elements at any depth and in any namespace,
  under any root element, drops every element, attribute, enum value and ZIP entry it does not know,
  and Save writes the result over the file as `docversion="7"` without a question.
- **Why now**: this is 1.0's own behaviour, so no later release can repair it. Without a rule there is
  no way for 1.1 to add something that 1.0 must not show as ink, must not drop, or must not open.
- **Change**: (a) read the tree strictly: an unknown element is skipped with all it holds, an unknown
  attribute ignored, the root must be `QInk` (or `MrWriter`); (b) a second number beside `docversion`,
  the lowest reader that may open the file (`readversion`), as Xournal++ (`current`/`min`) and
  Matroska (`DocTypeVersion`/`DocTypeReadVersion`) have; 1.0 refuses a file whose `readversion` is above
  its own with a clear message; (c) a file flagged as newer is never saved over: Save becomes Save As;
  (d) `docversion` that is not a whole number counts as too new, not as 0; (e) say that unknown ZIP
  entries are dropped; (f) say what a child element inside `text` or `stroke` means to an older reader
  (today it makes 1.0 refuse the whole file).
- **Findings**: F-012, F-024, F-026.
- **Full text**: `review/areas/14-format-freeze.md` candidate 1; `01-saving-loading.md` FF-1; `02-untrusted-input.md` FZ-6.

### FF-02 · A text's font is Qt's private string

- **Today**: `<text font="...">` is `QFont::toString()`: 16 or 17 fields from Qt 6.8, 19 or more from
  Qt 6.11 and later, and Qt 6.8 to 6.10 refuse the longer form, so the text falls back to the default
  font with no warning (the release packages use Qt 6.8).
- **Why now**: every 1.0 file with text would carry it, and every later reader would have to parse
  whatever each Qt version wrote.
- **Change**: attributes of the format's own (family, size, weight, slant, underline), in `docversion` 8;
  the old string is read by a parser of QInk's own that takes every length Qt has written (10, 11, 16,
  17, 19 fields). The clipboard and saved drawings carry the same attribute.
- **Findings**: F-023.
- **Full text**: `14-format-freeze.md` candidate 2; `01-saving-loading.md` FF-3.

### FF-03 · No description of the format, and no files kept from any release

- **Today**: `docs/line-based-file-format.md` describes a format that was never built; nothing describes
  the real one. Old versions are tested with a version number put on one MrWriter page; no file as QInk
  0.1 to 0.4 wrote it is kept, and no test compares a whole written `document.xml` with a kept one.
- **Why now**: a frozen format needs something to be frozen against; after 1.0 the only definition is
  the code of 1.0, mistakes included.
- **Change**: `docs/file-format.md` (the grammar, units, limits, what a reader does with what it does
  not know, when old versions may be dropped); `tests/data/format/` with one real file per released
  `docversion` and two or three written by the release candidate, read in a test; one test that writes a
  fixed document and compares `document.xml` byte for byte.
- **Findings**: F-027.
- **Full text**: `14-format-freeze.md` candidate 3.

### FF-04 · Which characters a text may hold

- **Today**: a text goes into the XML as it is; a character XML 1.0 cannot hold (form feed, vertical
  tab, other control characters, a lone surrogate) makes the writer fail and the whole document
  impossible to save. `\r\n` and `\r` come back as `\n`.
- **Change**: say that a text is XML 1.0 character data with `\n` as its only line break, and remove
  what does not fit where text comes in (typing, paste, import, clipboard). No escape scheme.
- **Findings**: F-008.
- **Full text**: `14-format-freeze.md` candidate 4; `01-saving-loading.md` FF-6.

### FF-05 · The entry limit, and which entries a reader unpacks

- **Today**: the reader refuses an archive with more than 10,000 entries; the writer has no such limit,
  so a document with more than 9,998 pictures saves and never opens. The reader also unpacks every
  entry into memory, known or not, and counts them all against the size question of ADR 0036.
- **Change**: one limit, known to writer and reader, stated in the description; unpack and count only
  the folders 1.0 knows (`images/`, `pdfs/`), which keeps ADR 0039's choice to free the archive early.
- **Findings**: F-025.
- **Full text**: `14-format-freeze.md` candidate 5.

### FF-06 · Numbers: what is a valid one, in which range and unit, and what separates them

- **Today**: `nan`, `inf` and `1e300` are valid file content and are written back; a page may have any
  size; numbers are split at the space character only (points separated by a line break make 1.0 refuse
  the file, a six-number matrix is silently read as none); any nine numbers are a matrix, a perspective
  included. Units are stated nowhere. Six significant digits are written (stable after the first save).
- **Change**: the description gives the grammar (a finite decimal, optional exponent), the units (1/72
  inch; pressures are factors), the range of a page's size and of widths, and that a reader repairs or
  refuses what is outside; split at any XML white space; require the matrix's third column to be `0 0 1`.
  More digits can be written later without breaking a reader, so the precision itself is not frozen.
- **Findings**: F-006, F-018, F-039.
- **Full text**: `14-format-freeze.md` candidate 6; `02-untrusted-input.md` FZ-1; `01-saving-loading.md` FF-4; `04-model-undo.md` (format freeze candidates).

### FF-07 · Line patterns

- **Today**: only four names can be written (`solid`, `dash`, `dashdot`, `dot`); any other pattern, such
  as a custom one imported from Xournal++, is saved as solid.
- **Change**: a way to write a custom pattern (an attribute holding the dash lengths), in the same
  version step as FF-02; a reader that does not know a name keeps the stroke and draws it solid.
- **Findings**: F-013, F-028.
- **Full text**: `14-format-freeze.md` candidate 7; `02-untrusted-input.md` FZ-5; `01-saving-loading.md` FF-2.

### FF-08 · What a stroke must hold

- **Today**: the reader refuses the whole file for a stroke with no point or with a number of pressures
  other than its number of points, and the writer writes such strokes if the model holds them (an
  imported `.xoj` can put them there).
- **Change**: state the rule (at least one point, one pressure a point), make a reader repair or leave
  out a stroke that breaks it instead of refusing the file, and hold writer and reader together with a
  test: the writer never writes what the reader refuses.
- **Findings**: F-005.
- **Full text**: `02-untrusted-input.md` FZ-4.

### FF-09 · Pictures and PDFs: formats, sizes, names and places

- **Today**: a picture is "whatever the reader's Qt can decode" (BMP, GIF, XPM, PPM and SVG with the
  packages' plugins; an SVG can read local files); no limit counts pixels; one picture that cannot be
  decoded makes the container refuse the whole file; a name need not be a hash nor lie in `images/`; a
  PDF missing from the archive is taken from a folder `<name>.pdfs/` beside any `.qink`; a picture may
  still stand inside the XML as base64.
- **Change**: write down PNG and JPEG only, told by their signature; the largest picture in pixels; a
  reader leaves out a picture it cannot decode and says so; pictures lie in `images/`, PDFs in `pdfs/`;
  the sidecar folder and the inline form are either part of the description or not read.
- **Findings**: F-016, F-017, F-021, F-040.
- **Full text**: `14-format-freeze.md` candidate 10; `02-untrusted-input.md` FZ-2, FZ-3.

### FF-10 · Markup that is written and means nothing

- **Today**: `<title>` holds a fixed sentence with the project's URL, not the document's title (a later
  real title cannot use the name, since 1.0 rewrites it); `<layer>` is written once a page and never
  read (several layers are merged); `type="solid"` on `<background>` is never read; `tool="pen"` is the
  only value and a stroke with another is dropped silently; `capStyle` is the one attribute in camel case.
- **Change**: drop `title` and `type` in the version step of FF-02, or state in the description that
  they are fixed text; say that a page has exactly one layer in this version.
- **Full text**: `14-format-freeze.md` candidate 8.

### FF-11 · Colours

- **Today**: `#RRGGBBAA` everywhere, which is good; `#ff0000` is read as an invalid colour and drawn
  black; Xournal's eleven colour names are taken; the paper's `style` and `config` are Xournal++'s on
  purpose (ADR 0028).
- **Change**: write the form down; accept `#RRGGBB` as opaque or refuse it; point to Xournal++ for the
  paper's keys, or list them.
- **Full text**: `14-format-freeze.md` candidate 9.

### FF-12 · Which ZIP features a `.qink` may use

- **Today**: QInk writes stored and deflated entries only, but reads whatever its libzip can unpack. The
  release packages' libzip has deflate only; a distribution's has more, so a file with a bzip2 or LZMA
  entry opens in one build of QInk and is refused by another.
- **Change**: say "stored or deflate, no encryption" in the description, and check an entry's method
  in the reader so that every build agrees.
- **Full text**: `14-format-freeze.md` candidate 13 (added by its verifier; checked by nobody else).

### FF-13 · The formats beside `.qink`: clipboard, saved drawings, recovery descriptions

- **Today**: a paste from a newer QInk, and a saved drawing from one, drop what is unknown without the
  notice a file gets; a recovery description with a higher `version` is not read, so its copy is neither
  offered nor ever removed, and the user is not told that unsaved work lies there; pruning deletes every
  old file in `recovery/` whose kind it does not know, so a later version that keeps another kind of file
  there loses it to a 1.0 started on the same data folder. The settings file has no version key.
- **Change**: paste and saved drawings follow FF-01's rule; pruning leaves what it does not know; a
  description from a newer version is told to the user.
- **Full text**: `14-format-freeze.md` candidate 11 (verified by reading only).

### FF-14 · Identification (in good shape; small open points)

- **Today**: `mimetype` first and stored, as ODF and EPUB have it, and the MIME file matches it there;
  the root records the writing version (without `-beta.1`). Open: the root has no XML namespace; the
  MIME file knows the two older forms by extension only and calls `*.moj` a kind of ZIP; a `.qink`
  without `mimetype` is accepted, one whose `mimetype` ends in a line break is refused.
- **Change**: decide on a namespace now (adding one costs today's reader nothing; FF-01's reader must
  then skip elements of other namespaces); correct the MIME file; state what a reader requires of
  `mimetype`.
- **Full text**: `14-format-freeze.md` candidate 12.

## Design notes



### What each area wrote, word for word

#### From `review/areas/01-saving-loading.md`

- **ADR 0031, all or nothing**: one damaged picture or PDF entry refuses the whole file. For
  notes, opening the ink and telling which picture is missing would lose less.
- **ADR 0032, description after the copy**: a copy whose `.json` is missing or unreadable is
  never offered (`Recovery::leftovers` skips it) and is pruned after a week. Offering it under
  the name in its file name would cost little. The crash window exists only at the first copy.
- **ADR 0032, Discard**: see F-014; the ADR and the test `closeDoesNotWaitForACopy` disagree.
- **No single instance, no "changed on disk" check** (F-011): a design gap more than a bug.
- **Writing in place where no temporary file can be made** (was F-029, dropped as a finding
  because ADR 0031, "Saving", and ADR 0041 choose it: "written in place where no file can be
  made beside it"). What the ADRs do not say is what it costs: such a save is not atomic.
  `writeFileSafely` (`src/core/formats/gzip.cpp:141-149`) and Export PDF
  (`src/core/formats/pdfexport.cpp:361-362`) set `QSaveFile::setDirectWriteFallback(true)`;
  Qt 6.8.3 (`qsavefile.cpp:246`) takes the fallback on Unix only, and only when making the
  temporary file fails with EACCES: a folder the user may not write to that holds a file they
  may write (a shared folder with rights per file, a share whose server refuses new files, a
  single file handed into a sandbox or container, a device in `/dev`). Not on a read-only
  mount (EROFS), a full disk (ENOSPC) or FAT, and not on Windows. There the file is truncated
  when it is opened and written in place; if the write stops part way (the share goes away, a
  crash, kill or power cut, or a full disk when the document grew by more than the space the
  truncation freed) the old document is gone and the new one incomplete.
  `review/evidence/F-029/` shows it (folder of mode 0555 with a writable `notes.qink`, the write
  cut at 4096 bytes with `RLIMIT_FSIZE`, which is a fair stand-in for any short write since
  `QSaveFile` treats them alike: `saveQInk` returns false, 547 good bytes became 4096 that
  cannot be opened; re-run by the verifier). After a failed write the document is still in
  memory and modified, so the user can save elsewhere; after a crash what remains is the last
  recovery copy, or nothing if none had been written yet. Proposals: keep the old bytes until
  the in-place write is flushed (in memory, or as a copy in the recovery folder) and put them
  back when it fails; write the recovery copy before an in-place save starts; say in the
  manual and in ADR 0031 that these saves are not atomic. Test to add beside
  `tst_fileformat::failedSaveKeepsTheFile`: the evidence test.
- **`Writer::save` starts a new generation before the save is known to work** (F-015).

#### From `review/areas/02-untrusted-input.md`

- **ADR 0034 and `.xopp` paths**: following a path written in somebody else's file was copied from Xournal++, where it only shows a PDF. Combined with "the PDF is kept inside the document" it copies files (F-004). The ADR should record the rule that replaces it.
- **Refusing a whole file for one bad element** (`document.cpp:405` for a stroke, `:429` for a picture): for a notes program the safer default is to open what can be opened and say what was left out, as the `.xopp` importer already does with its list of losses. Refusal protects the model's invariants at the price of the user's access to everything else in the file. F-005 and F-016 are both cases where QInk itself wrote the file it then refuses; a01's F-025 is a third.
- **ADR 0036 measures bytes, the costs are elsewhere**: the estimate (7 x XML + attachments) is a good model for honest documents and no model for hostile ones: page sizes (F-006) and pixels (F-021) cost memory without costing bytes. A second, cheap line of defence would be hard caps on the few quantities that turn into allocations: page size, pixels a picture, pixels a document.
- **`std::bad_alloc` ends the program**: only PDF export catches it (`pdfexport.cpp`, inside its `try`). Everywhere else an allocation that fails (F-006's dotted page, a huge local file under F-007) is `std::terminate`, in a program whose other windows may hold unsaved work. Opening a file runs on its own thread (ADR 0035): catching `std::bad_alloc` at the top of that thread's work and reporting "not enough memory to open this file" would turn several of these into a message.
- **Picture decoding is the widest untrusted surface (v02)**: documents are decoded by whatever image plugins are installed (F-017), the `qsvg` plugin ships (F-040), and an SVG both reads local files by path (F-040) and is a cheap pixel bomb (F-021). The single rule "a document's pictures are PNG or JPEG, told by signature, and nothing else" (F-017's fix) closes F-017, F-040, and the SVG arm of F-021 at once, and is the most valuable single change in this area.
- **Two parsers for one question** (`pdfBackgroundSize`, F-007; and the byte-level cutting of ADR 0039's `XmlPieces`): wherever raw bytes are searched to predict what the XML reader will see, a crafted file can make the two disagree. The `XmlPieces` cut falls back to the single-thread reader in the cases I tried by reading (`<pdf`, non-UTF-8, content in the head), and a02fuzz compares the two readers by fuzzing; I found no disagreement there, but the pattern deserves a comment in the ADR.

#### From `review/areas/03-threads.md`

- **Let the compiler keep ADR 0040's promise.** The ADR says the compiler makes every change go
  through `edit()`. It does not: a `const Page` gives out elements that are not `const`, and
  two of `Element`'s virtual functions that only read (`toXml`, `containedInPolygon`) are not
  `const`. F-041 is what slipped through. With `const` elements from
  a `const` page, the next such slip is a compile error instead of a race.
- **Exceptions on worker threads.** Only the qpdf part of `PdfExport::write` catches
  (`pdfexport.cpp`, `catch (const std::exception &)`). A `std::bad_alloc` (or anything else)
  thrown in a read-pool task (`ReadThreads::run`: `readPiece`, `notesOf`), in the function
  `BackgroundOpen` runs, in `PdfRenderQueue::run` (a `std::thread`), in `PageDrawQueue::work` or
  in a writer job ends the whole application with `std::terminate`. On the window's thread that
  is no different, but opening, exporting and saving a very large document are exactly where a
  big allocation fails, and there the other windows and their unsaved work go down with it. A
  `try`/`catch` at the top of those jobs that fails the one operation ("not enough memory to open
  this file") would be cheap. Not proven by a test (I did not inject allocation failures).
- **The password prompt is asked while a lock is held.** `readPagePart` (`document.cpp`) holds
  `reading.pdfsLock` across `Pdf::open(..., reading.prompt)`, so while the user types a password
  every other pool thread that needs a PDF waits. No deadlock (the prompt runs on the window's
  thread, which holds no lock), only idle threads; taking the prompt out of the lock would need
  a second look-up after it.
- **`PdfRenderQueue::run` destroys poppler documents under `m_mutex`** (`std::erase_if(readers, ...)`):
  the window's thread can wait in `request()` for as long as closing a large PDF takes.
- **`unshared()` in `text.cpp`** (ADR 0041) makes a font of its own with
  `own.fromString(font.toString())`. If `fromString` fails (I did not find an input that makes
  it fail), `own` stays a default font that shares the application font's data; the ADR's
  reason for the copy would then not hold for that text. Unverified, noted only.

#### From `review/areas/04-model-undo.md`

1. **Redo of a merged move is not bit-exact.** `TransformSelectionCommand::undo` restores a kept
   copy (exact); `redo` applies the product of the merged matrices once, which differs from the
   gestures as first applied by rounding (up to 3.4e-13 measured). Likewise a move that is merged
   away as obsolete leaves the selection within rounding of where it was, and that difference
   has no undo step. Invisible, but "undo back to the saved state" can then differ from the file
   in the last digits. Keeping the transformed selection for redo would make it exact.
2. **The undo history has no limit** (`setUndoLimit` is never called) and each selection step
   keeps a copy of the whole selection: `CreateSelectionCommand`, `TransformSelectionCommand`
   (made for every pen move of a drag, then merged away), `ReleaseSelectionCommand`, each
   `Change...OfSelectionCommand`, `CutCommand`, `DeleteCommand`, `PasteCommand`. Points and
   pictures are implicitly shared until changed, so this is mostly cheap, but a long session on a
   big document only ever grows. A limit, or one stated in an ADR as deliberate, would be good.
3. **Commands keep indexes and trust the history to be linear.** That holds today because every
   change goes through the stack and every page operation calls `Widget::finishEditing()` first.
   The checks behind it are `Q_ASSERT` only (`Page::insertElements`) or missing
   (`pages[pageNum]` in `RemoveElementCommand`'s and `AddPageCommand`'s code, `PageList::insert`,
   `erase`, `move`). A caller that forgets `finishEditing()` gets undefined behaviour, not a
   refusal. State also changes outside the stack in three places, all found harmless:
   `SelectTool::press` overwrites the hidden selection, `selection.finalize()` runs after a turn
   or resize is pushed (`selecttool.cpp:195`, `:204`), and the text being typed lives in the tool.
4. **`Editor::setDocument` clears the history but not the selection** or its shown flag; it relies
   on `Widget::setDocument` having called `finishEditing()`. `Widget::letGoSelection()` goes by
   the canvas state (`SELECTED`), not by `Editor::isSelectionShown()`. `Widget::snapshot()`
   checks the page index for the text being typed but not for the shown selection
   (`PageList::edit` would throw `std::out_of_range`). None is reachable wrongly today; one
   source of truth for "a selection is shown" would be sturdier.
5. **ADR 0016: "selecting and letting go is a change".** I agree it must be honest about the
   order changing. An alternative: when a selection is let go untouched, put its elements back
   at the positions `CreateSelectionCommand` took them from, so that looking at a selection
   neither reorders the page nor makes the document unsaved. The same idea as F-035.
6. **`ReleaseSelectionCommand::redo` reads the page from the editor's selection into a local
   `pageNum` that hides the member** `undo` uses (`commands.cpp:149–182`). Both are equal on every
   path, so it is only confusing.

#### From `review/areas/05-canvas-drawing.md`

Proposals, not bugs.

- **`PageLayout` computes everything from the pages each time.** `pageTop` walks the pages before,
  `pageLeft`, `widestPage`, `pageAt` and `canvasSize` walk all pages, and a `PageLayout` is made
  for nearly every question. That is fine for 50 pages and is the root of F-054 and of the
  O(pages) part of each pen event. A layout that keeps the page tops and the widest width,
  remade when the document's revision or the zoom changes, makes every question O(1) or
  O(log pages) and costs 8 bytes a page.
- **Two paint branches.** `paintEvent` places and copies pages twice, once for `State::DRAWING`
  and once for everything else. F-054 exists only because the drawing branch does it
  differently, and F-053 is worse for it. One function that paints a page with the event's clip,
  used by both, would remove F-054 (the raster engine clips per span, so the small repaint stays
  cheap); for F-053 that function must also put the page's picture on a whole device pixel
  (verifier: without that, Qt itself places a picture at a fractional position differently
  from one paint event to the next).
- **One picture per whole page at zoom x display scale** (ADR 0042, CLAUDE.md). It makes the pen
  path simple, and it makes memory a product of page size, zoom and scale (F-059, F-006). A
  bound on the picture's pixels with stretching beyond it keeps the architecture; tiles or a
  picture of the visible part would be the real answer for zoom 10 on a 200 % display, and need
  the owner's decision.
- **The canvas as one widget as tall as the document** inside a `QScrollArea` (F-057) limits
  pages x zoom. Scrolling handled by the canvas itself would lift that and would also let the
  canvas sit on whole device pixels at fractional scales.
- **The selection's picture** (F-058) is a second, larger copy of the selected ink kept only so
  that dragging is cheap. Drawing the selected elements through a painter transform while they
  are few, and a bounded picture when they are many, would do without the 2 x factor.

#### From `review/areas/06-tools.md`

These are proposals, not findings.

- **One place should decide what an edit action does during a gesture.** `undo()` and `redo()` look at the canvas
  state, `selectAll()` and `pasteSelection()` only refuse while a text is open, `cut()` and `deleteSlot()` check
  nothing (F-044). A single gate in `Widget` ("end the gesture first" or "not now") for every action that changes
  the document or the selection would close the whole class, and new actions would get it for free.
- **"Is a selection shown" is kept twice**: the canvas state `SELECTED` and `Editor::isSelectionShown()`.
  `letGoSelection()` and `paintEvent()` go by the first, `snapshot()` and the commands by the second, and F-044 is
  what happens when they disagree. One of the two should be derived from the other.
- **A selection belongs to a page, the grab test does not ask which** (F-045). The selection's page number should be
  part of every hit test, not only of the commands.
- **A stroke shorter than 1 page unit becomes a dot, whatever the zoom and the pen width** (`Stroke::finalize`).
  Measured: a stroke 7 pixels long drawn at 800 % is stored as one point. ADR 0019 says "a stroke too short to see
  is a dot"; at 800 % with a fine pen such a stroke can be seen, and people zoom in to draw exactly such details.
  A limit relative to the pen width, or in screen pixels at the time of drawing, would keep them.
- **Selecting and letting go are undo steps** that copy the whole selection and mark the document changed (as read,
  see also F-035 for texts). A selection that was only looked at could leave the undo stack and the "changed" mark
  alone.
- **The eraser's size is tied to the zoom twice** (F-050). Whatever the choice (a fixed size on the screen, or a
  fixed size on the paper), the cursor should be drawn from the same number as the hit test.
- **`cancel()` of a selection drag commits it** (as read: `SelectionTransformTool` has no way back to where the
  drag began). Nothing calls it today, because press-and-hold is only armed for the pen and the highlighter.

#### From `review/areas/14-format-freeze.md`

- **ZIP time stamps.** Every entry carries the moment of saving (in the probe's first bytes: DOS
  time 21:57:44, 2026-12-18), so saving an unchanged document twice gives different bytes. A fixed
  stamp would make saves reproducible, which helps sync tools, backups that compare content, and
  byte-for-byte tests. Not a freeze matter: readers ignore the stamps.
- **Pictures keep their metadata.** A dropped JPEG is stored as it came (ADR 0031), with its EXIF
  data: a photo's place and time travel inside the `.qink` to whoever gets it. Worth a line in
  the manual, or a choice when the picture comes in.
- **`application/x-qink`.** The `x-` form is what Krita uses too (`application/x-krita`, from
  memory), and Xournal++ for its file type (`application/x-xopp`, as QInk's own `.desktop` file
  names it; the `mimetype` entry inside a zipped `.xopp` is `application/xournal++`,
  `LoadHandler.cpp`); it is in every file from 1.0 on. If a registered `application/vnd.…+zip` name is ever wanted, now is the last cheap
  moment.
- **ADR 0010's 96/72** assumes the old file was written on Linux or Windows; a MrWriter file from
  macOS (72 DPI) gets its text enlarged by a third. The ADR knows it and says so (lines 34-36:
  "Text in old documents made on macOS grows by a third ... the file does not say where it was
  made"); nothing to change now, but the description should say it.
- **6 significant digits** rather than a fixed number of decimals makes precision depend on
  position. It is enough for any page a person writes on; a fixed 4 decimals would be simpler to
  explain. Can change later without a version step.

## Not covered



### What each area left out, word for word

#### From `review/areas/00-baseline.md`

Nothing of its own; see `review/tools.md` for the builds and runs.

#### From `review/areas/01-saving-loading.md`

- `tests/tst_recovery.cpp` was not read; the recovery tests in `tst_commands.cpp` only in part.
- `pdfreader` beyond `openFile`, and the inside of `pdfexport` beyond `write()` and its file
  handling; Export PDF's in-place fallback (F-029) was read, not run.
- Windows and macOS: behaviour of QSaveFile and of the native Save dialogs (whether they add
  `.qink`, F-009) is from reading and memory of Qt, not from a run. Here Qt's own dialog was run.
- A really full disk, a power cut, FAT and network folders: a write cut short was simulated with
  `RLIMIT_FSIZE`; fsync behaviour is from reading Qt's QSaveFile.
- Xournal++'s source was not fetched by the reviewer; the verifier fetched it (commit 3d18ea0)
  and checked F-031 and F-032 against it. Xournal++ itself was not run, and real Xournal++
  files beyond `tests/data/strokes.xoj` were not tried.
- Saved drawings (`snippetstore`): read only. Clipboard format: read; only the failure of F-008
  follows from it, not run.
- Recovery with two running processes, pruning after a week and the generation logic: read, not
  run beyond the tests above.

- Verifier: the evidence READMEs were checked by reading against `tests/CMakeLists.txt`
  (`qink_add_test`, the library named, no path outside the repository), not by a build from a
  clean checkout; the tests themselves were built with the review's kit, which also adds
  `tests/cursors.qrc`. The GTK, KDE, Windows and macOS Save dialogs (F-009) and PowerPoint's
  and Word's clipboard (F-008) were not run. Three of the claims under "Questions asked" were
  spot-checked (marked there); the others were not checked again.

#### From `review/areas/02-untrusted-input.md`

- **Fuzzing**: none here by design; see `02-untrusted-input-fuzzing.md` (a02fuzz).
- **ZIP edge cases, by reading only**: encrypted entries, entries with bzip2/zstd/other methods, duplicate entry names, a wrong or missing `mimetype`, sizes that lie in either direction, more than 10,000 entries. By the code (`container.cpp`: `ZIP_RDONLY|ZIP_CHECKCONS`, sizes held to while unpacking, entry names never used as paths, nothing unpacked to disk) these end in "not opened" and the promises of ADR 0031 hold. I did not build crafted archives for them.
- **poppler against qpdf**: a PDF that poppler opens and qpdf refuses, or in which the two count pages differently. By the code, Export PDF then fails with "The PDF could not be made: …" and nothing is lost (`pdfexport.cpp`, `try`/`catch` around `processMemoryFile` and `pages.at`). Not proven: it needs a crafted PDF.
- **PDF content**: hostile PDFs inside poppler and qpdf themselves (their CVEs, JavaScript, embedded files, huge page counts) were not examined beyond page size (F-006) and the password prompt (the loop is the user's own: each wrong password asks again until Cancel).
- **SVG** (now tested by v02): an SVG that refers to a local file by absolute path reads and embeds it (F-040); an 8000x8000 SVG canvas is a pixel bomb (244 MiB from 627 bytes). A `file://` URL href was not followed by this Qt's plugin; a remote `http(s)://` href (a possible on-open network callout / SSRF) could not be tested here for lack of network and is the one SVG question left open. Deeply nested `<use>` doubling costs CPU (depth 18 ~ 1.1 s) but the raster is clamped to the picture size, so it is not a memory bomb.
- **Windows and macOS**: nothing here ran on them. The UNC path in F-004 and the clipboard routes in F-016 are reasoning from Qt's sources as I remember them, and are marked so.
- **Settings and recovery descriptions**: `appsettings.cpp`, `penpresets.cpp` and `recovery.cpp` were read; they parse the user's own files in the user's own folders, which I did not treat as hostile. I did not test out-of-range values in the settings file (`mainwindow.cpp:639`, `690`, `1924`, `2553-2568` read them).
- **EXIF**: `loadDropped` takes the orientation from `QImageReader::transformation()`, which only yields Qt's eight values; read, not tested with out-of-range tags.
- **Deep XML nesting and quadratic inputs**: entity expansion is refused by `QXmlStreamReader` (tested: a billion-laughs `.qink` is refused in 54 ms). Deeply nested elements and very long attribute lists were not timed.
- **Not read**: `recoverywriter`, the rest of `mainwindow.cpp` and `widget.cpp` outside the lines listed under "Files read", `docs/line-based-file-format.md` (a01's F-027 covers it).

#### From `review/areas/03-threads.md`

- Read only in part: `src/app/canvas/widget.cpp` (lines 980-2585 not read: the zoom, settle and
  pixel-ratio paths that ask the queues for pages), `src/app/ui/mainwindow.cpp` outside the
  ranges listed, `src/core/formats/recovery.cpp` and `xopp.cpp` outside the ranges listed. Not
  read: `src/app/panels/savedlist.cpp`, `snippetstore.cpp`, `src/core/model/selection.cpp`,
  `strokeoutline.cpp`, `src/core/formats/gzip.cpp`.
- The first TSan run (Qt not instrumented, about 20,000 reports) was not triaged group by group;
  see "TSan triage".
- Stale results, shutdown and deadlocks were judged by reading and by the suite's own tests under
  TSan. I wrote no stress tests of my own for: destroying a `Widget`, `PageDrawQueue` or
  `PdfRenderQueue` with work queued; replacing the document with results in flight; a PDF export
  while the same pages are drawn; two documents sharing pictures, fonts and PDF sources painted
  on several threads. The usage budget ran out before these.
- `tst_commands`, `tst_commands_scaled`, `tst_input` and `tst_input_scaled` under TSan with the
  instrumented Qt were run once by the main session only (I triaged their reports); `tst_fileformat`
  once by me; no ASan runs of lifetime scenarios beyond the F-041 evidence.
- Linux only: nothing was run on macOS or Windows, where thread priorities, the native file
  dialog and the frame clock differ.

Added by the verifier (v03), so that the final report can say it plainly:

- **Nobody read the files listed above as not read or read in part**; the verifier read only
  what the two findings, the triage and the spot-checks needed (listed under "Files read").
- **Nobody triaged the first TSan run** (Qt not instrumented, about 20,000 reports, 76 groups in
  the part that was grouped). It is set aside as noise on the strength of the second run only.
- **Of the four "answered by reading" claims, two were re-checked**: shutdown (found wrong and
  corrected, see "Shutdown" and F-043) and the copy-on-write of `PageList::edit` (holds, by
  reading). "No stale result gets through" and "no deadlock" rest on the reviewer's reading
  alone, with no stress test by anyone.
- **What happens at quit in the application is tested by nothing**: the suite destroys its
  windows, the application never does. A crash at quit while pages are being drawn or a PDF
  page is being rendered is possible by reading and was not reproduced (12 runs of
  `/opt/qink-review/scratch/v03/src/quit_while_drawing.cpp`, a scratch program not kept as
  evidence: no worker was busy when `exec()` returned).
- **F-041**: not shown in a run: garbage actually written into a file (the crash in the next
  write was shown instead), effect (3) on a painting thread, and the two-window case with the
  windows' own timers (the evidence starts both writers in the same instant). The odds per
  write in the application are an estimate, not a measurement.
- **F-043**: the memory kept by a closed window that showed a large PDF was not measured.
- **TSan with the instrumented Qt**: in the suite run `tst_input` was killed after 134 s
  (probably memory) and finished only in its separate run; the verifier re-ran under it only
  the F-041 evidence. Qt's platform and image plugins were not checked for time or environment
  calls.
- Exceptions on worker threads (Design notes) were not tested by anyone.

#### From `review/areas/04-model-undo.md`

**What the claim "undo is exact" rests on, and what it does not** (corrected by the verifier after
reading `a04_fuzz.cpp`):

- It rests on commands pushed on an `Editor` alone. All 17 command classes of `commands.h` are
  reached: 13 pushed directly, `ReleaseSelectionCommand`, `PasteCommand`, `CutCommand` and
  `DeleteCommand` through `Editor::releaseSelection`, `sendSelectionToBack`, `paste`, `cut`,
  `deleteSelection`. The order of the pushes is the one the reviewer read from the tools and the
  canvas; **no tool is driven**. Real gestures on a `Widget` were run only for F-034 (two drags),
  F-035 (a text opened and closed), F-036 (cut, undo, redo, paste) and the mid-gesture probe.
  Lasso geometry, eraser geometry, the select tool's grab zones and pen strokes split at page
  edges were read, not run.
- **Strokes**: 1 to 6 points, random colour, width, solid or dashed, sometimes filled; the cap
  style is always the default. Compared in full (points, pressures, pattern, width, colour, cap,
  fill).
- **Text**: added with `AddElementCommand`, then moved, turned, resized, recoloured and given
  fonts inside selections. The text tool's own "Edit text" macro (remove, add again) is not in the
  random test (the eraser's macro, of the same shape, is); see F-035 for what that macro does.
- **Pictures**: only small pictures made in memory and pasted through `Editor::paste`
  (`Editor::imageSelection`), so always inside a selection first. No picture with file bytes
  (`Image::m_data`, as a picture read from a file or inserted from one has); the comparison
  looks at a picture's size, cache key and matrix, not at its pixels or bytes.
- **The selection**: taken from one page (as in the application), moved within and across pages,
  put back, turned, resized. The comparison covers its page and its elements, **not its box**
  (`m_boxAngle`, the lasso polygon, the buffer): that undoing a turn also puts the drawn frame
  back was not checked by anyone.
- **PDF pages**: none in the reviewer's test. The verifier's `v04_pdf_undo` covers page add,
  remove, move, duplicate and settings, strokes and a selection moved between pages on a
  document with PDF pages (see "How this was checked"). Still read only: Insert PDF's macro as
  `MainWindow` builds it (`mainwindow.cpp:1333`; the project's `insertPdfIsOneUndo` tests one
  undo of it) and Paste Page (`widget.cpp:2150`).
- **Numbers** are compared within 1e-6; states that differ only in the last digits are counted
  (they occur only after merged transforms, largest 3.4e-13), not failed.
- Not in either random test: `Editor::setDocument`, a failed background save
  (`QUndoStack::resetClean`, ADR 0033), undo asked for while a macro is open, the eraser's or
  text tool's macro left open by an interrupted gesture.

Otherwise not covered:

- When copies of unsaved work are written and `Autosave::finishSave` (ADR 0033): read only; the
  random test checks `setSaved()`/`isModified()` on the editor, not the background save.
- What the page buffers show after undo and redo (the renderer), and anything on threads.
- `src/app/panels/pagelist.cpp`, `shapetool.cpp`, `highlightertool.cpp`: searched for pushes on
  the undo stack (the two tools push one `AddElementCommand` at the end of a gesture; the panel
  pushes nothing itself), not read through.
- `geometry.cpp` was read for NaN and zero-length cases (none crashes), not fuzzed.
- No static checker and no TSan run by me (other areas own those).
- By the verifier: F-036's wrong Paste after a Saved-list Copy could not be run, because the
  offscreen platform never reports that QInk owns the clipboard (the Copy Page form was run).
  The files in "Files read" were not all read again; the verifier read the lines each finding
  names, their callers, and the random test.

#### From `review/areas/05-canvas-drawing.md`

- **Other platforms**: every proof ran on the offscreen platform. F-053 depends on the raster
  paint engine, which xcb, Wayland and Windows windows use as well; it was not seen on a real
  screen, and how strongly a 1-pixel step shows on a given panel was not judged by eye.
  F-062 could not be measured at all (it needs xcb); the verifier settled it by reading Qt's
  xcb, Windows and macOS plugins; the Wayland plugin's sources were not on the machine.
- **A change of display scale while running** (`QEvent::DevicePixelRatioChange`, a window moved
  between screens): read only. The handler asks for all pages again and returns early while the
  zoom settles; the offscreen platform has one screen of a fixed scale, so it was not exercised.
  (Verifier, by reading: `Widget::event`, `widget.cpp:1484`, calls `updateAllPageBuffers()`,
  whose `renderSettings()` carry the new ratio, so `PageRenderer::requestPages` drops the
  regions and draws every page in view again; until then both paint branches stretch the old
  picture; `ToolOverlay::fit` compares the ratio too. Nothing wrong seen. The selection's
  picture does not depend on the ratio at all, which is F-058.)
- **Out of memory** (null pixmaps and images, F-059's last part): from reading only, by the
  reviewer and again by the verifier (same conclusion: blank paper and no ink shown, no null
  picture dereferenced; see F-059's Verification).
- **`pagedrawqueue.cpp` and `pdfrenderqueue.cpp`**: their interfaces only (area 03 has them).
  PDF page backgrounds on the canvas, and `pdfPictureReady` arriving while a zoom settles, were
  not tested.
- **Ruler and real-size maths** (`ruler.cpp`, `rulerlayer.cpp`, `realsize.cpp`): read once, no
  defect noted, nothing run beyond the project's own `tst_ruler`.
- **Re-entrancy** (a dialog or the quick menu opened from a press, `setDocument` during a
  gesture, a glide or a text edit): read in the first pass without a defect noted; not exercised
  by tests of mine.
- **Kinetic scrolling, pinch zoom, the hand tool, the scroll position kept across a zoom**: read
  only.
- **`docs/QInkDoc.md`**: its statements about zoom and the canvas were not compared with the code.
- **The tools' own logic** (area 06), **input** (area 07), **thumbnails and panels** (area 08).
- **Debug-build timings**: not used; all times are from the optimized build in the review's
  scratch folder.

#### From `review/areas/06-tools.md`

- **ADRs**: 0011, 0014, 0018, 0019, 0021, 0022, 0023, 0024, 0027, 0040 and 0042 were searched for the statements my
  findings touch (eraser, dot, polygon, selection, press-and-hold), not read in full. A tool that contradicts an ADR
  in a way no test showed may have been missed. (Verifier: the same holds for me. I searched all ADRs and the
  manual for the eraser's size and for Snap to Grid and read ADR 0028's "One grid" paragraph; I did not read the
  tools' ADRs in full either.)
- **Not read by the reviewer**: `handtool.h`, `src/app/canvas/ruler.h`/`.cpp`, `tests/tst_shapes.cpp`,
  `tests/tst_ruler.cpp`, `src/app/input/pointerinput.*`, `src/core/view/pagelayout.*`; `docs/QInkDoc.md` was only
  searched. Read in part: `pagerenderer.cpp` 706-750, `mainwindow.cpp` (the edit actions), `penbuttons.cpp` (which
  tools can be lent).
- **Read by the verifier afterwards**: `handtool.h` (24), `ruler.h` (60), `ruler.cpp` (147), `rulerlayer.h` (31),
  `rulerlayer.cpp` (38): fully; in `widget.cpp` the ruler's code (955-1070, 1226-1250, 1739-1786) and every use of
  Snap to Grid (1825-1831, 1989-1998, 2285, 2354, 2560, with `shapetool.cpp` 82-84, 151, 200 and `selecttool.cpp`
  117-133, 232-378). **Ruler: read, nothing found** (geometry, edge snapping, page insert/remove/move bookkeeping,
  the clipped repaint); it was not driven with touch events by me, `tests/tst_ruler.cpp` was not read.
  **Snap to Grid: read and driven once; one finding, F-067.** Still not read by anyone in this area:
  `tests/tst_shapes.cpp`, `tests/tst_ruler.cpp`, `src/app/input/pointerinput.*`, `src/core/view/pagelayout.*`.
- **Shapes**: only taps were driven (F-046). The points of each shape were not compared with `tst_shapes`, and the
  shape drag was not timed.
- **Polygon tool**: read by the reviewer, driven by the verifier: 16 runs of 400 random actions each on two pages
  (pen taps and drags anywhere on the canvas, taps on an earlier corner, zoom steps, Undo and Redo, Snap to Grid,
  another tool and back, the fill, scrolling, pages added before and removed), under ASan and UBSan, checking after
  every action that each stroke has as many pressures as points, at least two points, only finite values, every
  corner on its page, and at most one undo step for a tap; at the end the document is saved and read back with
  every element. **Nothing found** (the only sanitizer reports are F-060's). The polygon cannot be lent to a pen
  button (`penbuttons.cpp`), so `leave()` on the chosen tool reaches every polygon under way. Read, not tested:
  two corners 12 px or more apart that Snap to Grid puts on the same point at a zoom above 340 % (a stroke of no
  length, the F-046 kind); the corners of a polygon under way are not in a recovery copy (`Widget::snapshot`).
- **Resizing a selection through nothing** (verifier): read and tried once because a text of white space has a box
  0 wide: the selection's box is padded by 10 on each side and `resizeTo` leaves a scale of 0.01 or less alone
  (`selecttool.cpp:357-367`), so no division by zero and no value that is not finite; the resized text was saved and
  read back in both formats. Nothing found.
- **Read, not tested** (each could be a small finding or nothing): a pen tap that jitters by a few points is a
  lasso, not a tap-select; the hand tool after a drag past the end of the scroll range; a zoom during a
  rectangle-select drag (the same code as F-064); a tap on a turn or resize handle pushing
  an undo step that changes nothing; `TextTool::release` opening the lowest of several overlapping texts; a text
  begun in the gap between pages; a selection's width change on highlighter strokes.
- **Performance**: timed on the Debug build and, for F-063, on an optimized build; the eraser over ink, the shape
  drag and the rectangle select were not timed. All times are from a shared machine.
- **Input**: synthetic `QTabletEvent`, `QMouseEvent` and `QInputMethodEvent` only: no real tablet, no real input
  method (F-051 shows the code path, not a given input method's behaviour). `QT_SCALE_FACTOR=1.25` only for F-050.
- **Sanitizers**: ASan and UBSan for everything driven; no TSan run (the tools run on the GUI thread only).

#### From `review/areas/14-format-freeze.md`

- `src/core/formats/xopp.*` and `tests/tst_xopp.cpp`: the Xournal++ mapping was not read (areas 01
  and 02 read it). `gzip.*`, `readthreads.*`, `loadprogress.*`, `recoverywriter.*`, `page.cpp`,
  `pagelist.*`, `selection.*`: not read; `pagebackground.cpp` and `recovery.cpp` only in the
  parts listed above. ADRs 0009, 0024, 0028, 0030, 0033, 0035, 0038, 0039, 0040 were searched,
  not read through.
  The verifier read ADRs 0009, 0024, 0028 and 0038 through, ADR 0030's and 0039's parts about
  files (lines 17-31 and 20-58), and searched 0033, 0035 and 0040 for anything about the format
  (nothing); of `xopp.cpp` only how fonts are read and written (`:139-156`, `:224`, `:646-653`),
  of `gzip.cpp` only how the three forms are told apart (`:153`, `:172`), of `readthreads.cpp`
  and `page.cpp` only that they decide nothing about the format (threads and piece size; a
  page's default size 595 x 842). What changed in the text because of it: F-027 (three items),
  candidates 5 (ADR 0039), 9 (ADR 0028), 3 and 12.
- A QInk built with Qt 6.11 was not run. Since verification, `QFont::toString()` of Qt 6.11.0
  itself was run (F-023), so only the step "QInk passes that string on unchanged" rests on
  reading (`text.cpp:68`).
- The verifier's probes are not evidence of a finding and lie outside the repository
  (`/opt/qink-review/scratch/v14/src/`: `tst_v14_probe.cpp`, `tst_v14_open.cpp`, the reviewer's
  `probe2.cpp`; `rezip/` holds the archives made with Info-ZIP and Python). What they showed is
  written into the candidates' "Verified" lines.
- Archives past 4 GiB or 65,535 entries (ZIP64) were not made: from the code, libzip writes them
  and the reader's entry limit refuses the second kind (F-025).
- What `ZIP_CHECKCONS` refuses of archives rewritten by other tools was not tried beyond the
  project's own test of a re-zipped container.
- Windows and macOS (default fonts, the registry and plist forms of the settings) were not run.
- Krita and OpenRaster practice was not looked up; the EBML and PNG statements are from memory.
- The review was cut off once (usage limit) and restarted from nothing; the time went to the
  questions ranked highest, so the settings file's keys across versions got only a glance
  (no version key; `migrateFromMrWriter` copies every old key).
