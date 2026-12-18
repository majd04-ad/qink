# Area 01: Saving and loading

Status: DRAFT (unverified)
Reviewer: a01
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

(Work in progress: this file is rewritten as the review goes on. The review was interrupted once
by the usage limit; what is below is what has been established so far.)

## Files read
- `/opt/qink-review/BRIEF.md`, `CLAUDE.md`: fully
- `docs/adr/` 0009, 0010, 0016, 0031, 0032, 0033, 0034, 0035, 0036, 0038, 0039, 0040, 0041: fully
- `src/core/formats/`: `qinkdoc`, `gzip`, `container`, `sizelimit`, `loadprogress`, `numbertext`,
  `readthreads`, `xmlpieces`, `clipboardformat`, `recovery`, `recoverywriter`, `xopp`, `pdfexport`
  (`.h`, `.cpp`, `pdfexport_p.h`): fully. `pdfreader.cpp`: `openFile` only.
- `src/core/model/`: `document`, `text`, `image`, `pdfsource`, `stroke.h`, `page.h`,
  `pagebackground.h`: fully. `stroke.cpp`: 1-140 and 296-495. `page.cpp`, `pagebackground.cpp`: the
  setters and the Xournal++ style names only.
- `src/core/geometry.cpp`: `transformToString`, `stringToTransform`
- `src/app/ui/`: `autosave`, `backgroundopen`, `recoverydialog`: fully. `mainwindow.cpp`: 1-330,
  1030-1610, 1950-2330, 2536-2574 (open, save, export, import, close, recovery).
- `src/app/panels/snippetstore.{h,cpp}`, `src/main.cpp`, `src/version.h`,
  `src/app/input/tabletapplication.cpp`: fully. `src/app/canvas/tools/texttool.cpp`: 1-200.
  `src/app/canvas/widget.cpp`: `cloneFrom`, `snapshot`, `newFile`, `setDocument` only.
- `docs/line-based-file-format.md` (an old MrWriter draft, not the real format): fully.
  `docs/QInkDoc.md`: the parts on saving and recovery (lines 133-165), the rest by search.
- `tests/tst_commands.cpp`: the helpers and the tests on Save, Discard and recovery that the
  findings below refer to.

## Findings

(most severe first; each has its evidence under `review/evidence/F-NNN/`)

### F-008 · critical · Saving and loading · One pasted control character in a text box makes the whole document impossible to save, and its recovery copies fail too

- **Where**: `src/core/model/document.cpp:786` (also `src/core/model/text.cpp:69`,
  `src/app/canvas/tools/texttool.cpp:33` and `:140`, `src/core/formats/xopp.cpp:661` and `:987`,
  `src/app/ui/mainwindow.cpp:252-257`)
- **Status**: proven (test)
- **What is wrong**: a text element may hold any character the text box accepts, but
  `QXmlStreamWriter` refuses characters XML 1.0 cannot hold (U+0001-U+0008, U+000B vertical tab,
  U+000C form feed, U+000E-U+001F, U+FFFE, U+FFFF, a lone surrogate). One such character anywhere
  makes `toQInkXml()` return nothing, so Save, Save As, every recovery copy, Export to Xournal++,
  the clipboard XML and "save drawing" all fail for the whole document, from then on.
- **How it fails**: copy text from a slide (PowerPoint and Word put U+000B on the clipboard for a
  line break inside a paragraph) or from an old PDF (form feeds, ligature bytes), paste it into a
  text box, go on writing. Ctrl+S answers "Couldn't save <file>." with no reason; the file on disk
  keeps its old contents. The recovery copy fails as well: the only sign is one status bar line
  ("Could not keep a copy of unsaved changes in ..."), and no copy exists. Everything written
  after the paste exists only in memory; a crash, a power cut or closing the window loses it. The
  user has no way to know that the text box is the cause.
- **Evidence**: `review/evidence/F-008/` (`tst_f008_control_character.cpp`). Core rows: each of
  `\f`, `\v`, U+0001, ESC, NUL, U+FFFE, U+FFFF and a lone surrogate makes `toQInkXml()` empty and
  `saveQInk` and `saveXopp` false. Window test: paste "first line\vsecond line", draw two more
  strokes, Save: warning box, file unchanged, `Autosave::failed` emitted, no recovery copy.
- **Why it happens**: `Text::toXml` does `writer.writeCharacters(m_text)`; Qt's writer sets its
  error flag for a character it cannot encode; `Document::toQInkXml` ends with
  `if (writer.hasError() || ...) return QByteArray();` and `saveQInk`/`Copy::write` report plain
  failure. Nothing between the text box (`m_text.m_text = m_edit->toPlainText()`) and the writer
  removes such characters, and nothing names the cause.
- **Suggested fix**: never let one text fail the document. (1) Clean the text where it enters the
  model (text tool, clipboard paste, `.xopp`/`.xoj` import, old files): drop or replace what XML
  1.0 cannot hold, turning U+000B/U+000C into a line break. (2) Clean again in `Text::toXml` and
  `writeText` of `xopp.cpp` as the last line of defence, so a document that somehow holds one
  still saves. (3) When writing does fail, say why. Other option: escape them in a QInk-specific
  way (an attribute with the text base64-coded), which changes the format.
- **Test to add**: `tst_fileformat`: a data-driven test, one row per character class, that a
  document with such a text saves and reads back (with the character replaced). `tst_commands`:
  paste into the text box, Save succeeds, a recovery copy is written.
- **Related**: F-015 (the copy is not asked for again), ADR 0032 ("a copy of unsaved work"),
  ADR 0031. Note for the reader side: `\r` and `\r\n` in a text are written and come back as
  `\n` (XML line-end rule); harmless, but it means a text is not byte-stable.
- **Format impact**: no (cleaning); yes only if the characters were to be kept by escaping.

### F-009 · high · Saving and loading · Save silently overwrites a different document `X.qink` when the open file is `X.moj`, or when Save As was given a name not ending in `.qink`

- **Where**: `src/app/ui/mainwindow.cpp:1162-1181` (`saveFile`), `:1096-1112` (`saveAs`),
  `:1082-1094` (`askForFileName`), `src/core/model/document.cpp:805-820` (`setFileName`)
- **Status**: proven (test)
- **What is wrong**: a document remembers only a folder and a name without its extension, and
  Save always writes `<folder>/<name>.qink`. The file it writes is therefore not always the file
  that was opened or chosen, and when another file of that name exists it is replaced without a
  question.
- **How it fails**: (a) A folder holds `notes.moj` (an old MrWriter file, which CLAUDE.md says is
  still read) and `notes.qink`, different documents. Open `notes.moj`, draw, Ctrl+S: `notes.qink`
  is overwritten with the `.moj`'s contents, no question, no message; the title says "notes".
  (b) Save As, type `lecture 1.2` (no `.qink`; the dialog has no default suffix, so Qt's own and
  the GTK dialog keep the name as typed): the file `lecture 1.2` is written, the document is
  now called `lecture 1`, and the next Ctrl+S writes `lecture 1.qink`, replacing an existing
  document of that name (7 strokes became 2 in the proof). The file the user chose is never
  written again, though the window says "Saved".
- **Evidence**: `review/evidence/F-009/` (`tst_f009_save_other_file.cpp`, two tests).
- **Why it happens**: `Document::setFileName` keeps `absolutePath()` and `completeBaseName()`;
  `MainWindow::saveFile` builds `path + '/' + docName + ".qink"`; `saveAs` writes the name as
  given but then calls `setFileName`, which drops whatever came after the last dot.
- **Suggested fix**: keep the full file name in the document (or in the window) and write that.
  A file that was not opened as `.qink` (`.moj`, and any name without the suffix) should make the
  first Save a Save As, with the usual "replace?" question of the file dialog. Give the dialog
  `.qink` as default suffix (`QFileDialog::setDefaultSuffix`) so a typed name gets it.
- **Test to add**: `tst_commands`: the two tests in the evidence (open `.moj` beside a `.qink`;
  Save As without suffix, then Save), asserting that the other file is untouched.
- **Related**: F-010 (same overwrite through a restored copy), CLAUDE.md rule 6.4 (`.moj` stays
  readable).
- **Format impact**: no.

### F-010 · high · Saving and loading · After a crash, the restored copy of an imported `X.xopp` is named `X`, and Save silently overwrites an existing `X.qink`

- **Where**: `src/app/ui/mainwindow.cpp:2158-2223` (`loadFile` passes the `.xopp`/`.xoj` name to
  `showDocument`), `src/app/ui/autosave.cpp:60-61` (`begin` records it as the original),
  `src/app/ui/mainwindow.cpp:2225-2245` (`restore`), `:1162-1181` (`saveFile`)
- **Status**: proven (test)
- **What is wrong**: a `.xopp` or `.xoj` opened from the command line or "Open with" becomes an
  untitled document, so that the first Save asks for a name. Its recovery copy however records
  the `.xopp` as the original file, and restoring that copy names the document after it. Save
  then writes `<folder>/X.qink` without asking.
- **How it fails**: `maths.qink` holds the user's notes (perhaps an earlier import of
  `maths.xopp`). The user opens `maths.xopp` again, writes, QInk crashes. At the next start the
  copy is offered and restored; the title is "maths". Ctrl+S replaces `maths.qink` (9 elements
  became 2 in the proof) with no question and no message.
- **Evidence**: `review/evidence/F-010/` (`tst_f010_restored_import.cpp`). The description of the
  copy shows `"original": ".../maths.xopp"` although the document was untitled.
- **Why it happens**: the name given to `showDocument` is meant for the recovery check only, but
  `Autosave::begin` stores it as `original`, and `restore` binds the document to the original
  when its fingerprint still matches. The `.xopp` has not changed, so it matches.
- **Suggested fix**: record no original (or a separate "imported from" field) for documents that
  were imported, so that a restored import is untitled like the import itself. With the fix of
  F-009 (keep the whole file name, Save As for anything not opened as `.qink`) this goes too.
- **Test to add**: `tst_commands`: import a `.xopp` beside a `.qink` of the same name, write a
  copy, restore it in a new window, check that the document is untitled and that Save asks.
- **Related**: F-009, ADR 0032 ("a restored copy is never bound to a file that has changed").
- **Format impact**: no (the recovery description may gain a field).

### F-011 · high · Saving and loading · With one file open in two windows (or changed on disk by another program), the later Save silently throws away what the other saved

- **Where**: `src/app/ui/mainwindow.cpp:1162-1181` (`saveFile`), `src/main.cpp` (no check for a
  running instance), `src/core/formats/recoverywriter.cpp:159-188` (`save`)
- **Status**: proven (test)
- **What is wrong**: nothing notices that the file on disk is no longer the one that was opened.
  QInk has several windows, every start from the file manager is a new process, and a note file
  in a synced folder changes under the app; in each case Save replaces the newer file.
- **How it fails**: open `shared.qink` in window A and again in window B (double-click twice, or
  File > Open in a second window). Draw three strokes in A, save: the file has 4 elements. Draw
  one in B, save: the file has 2. No question in B, and A still shows "Saved" for work that is
  no longer on disk; closing A does not ask. The same happens when Syncthing/Nextcloud brings a
  newer version of the file while it is open.
- **Evidence**: `review/evidence/F-011/` (`tst_f011_two_windows.cpp`).
- **Why it happens**: the writer already keeps a fingerprint of the original (size, time and
  SHA-256, `Recovery::fingerprint`, used only to decide whether a restored copy may be bound to
  its file). `saveFile` never compares it with the file before replacing it, and opening a file
  that another window shows neither raises that window nor warns.
- **Suggested fix**: before replacing an existing file, compare its size and time (then its
  hash) with what was read or last written; if they differ ask "The file has changed since it
  was opened: overwrite / save as / cancel". Refresh the fingerprint after each save. Separately,
  opening a file that a window of this process already shows should raise that window; across
  processes the recovery lock (or a lock beside the file) can tell that it is open elsewhere.
- **Test to add**: `tst_commands`: the evidence test (two windows, one file); a second one that
  rewrites the file behind the window and expects the question.
- **Related**: ADR 0032 (fingerprint), ADR 0035/0036 (saving on the writer thread).
- **Format impact**: no.

### F-012 · medium · Saving and loading · A file from a newer QInk is saved over without a question at save time, what this version does not know is stripped, and the format has no rule for it

- **Where**: `src/app/ui/mainwindow.cpp:2313-2319` (`warnAboutNewerVersion`), `:1162-1181`
  (`saveFile`), `src/core/model/document.cpp:328-456` (`readPagePart`), `:565-643`
  (`fromQInkXml`)
- **Status**: proven (test)
- **What is wrong**: the only protection for a file written by a later version is one message at
  open ("... saving it with this version may remove them"). After it, Ctrl+S (a reflex) replaces
  the file; unknown elements, unknown attributes, extra layers, strokes whose `tool` is not
  `pen`, and unknown ZIP entries are gone, and the file is stamped with this version's
  `docversion`, so nothing tells later that something was removed.
- **How it fails**: a `docversion="8"` file with an `<audio>` element, a second `<layer>` and a
  `tool="marker"` stroke: one box at open, then Save rewrites it; read again it has 2 elements
  and `isFromNewerVersion()` is false. Once 1.1 exists, anyone with 1.0 on a second machine will
  do this to their own notes.
- **Evidence**: `review/evidence/F-012/` (`tst_f012_newer_version.cpp`).
- **Why it happens**: `readPagePart` skips what it does not know (and drops `stroke` elements
  with another `tool` without a word), the model keeps nothing of it, and `saveFile` does not
  look at `isFromNewerVersion()`.
- **Suggested fix**: (1) Make Save on such a document a Save As (or ask each time), so the
  original stays. (2) Decide the rule before the freeze, see FF-1 below: either keep unknown
  elements and ZIP entries and write them back, or give the format a "written by / needs at
  least" pair so that a later version can mark a file that 1.0 must not rewrite.
- **Test to add**: `tst_commands`: open a `docversion` 8 file, Save does not replace it without
  a question; `tst_fileformat`: unknown elements survive load and save, if that rule is chosen.
- **Related**: CLAUDE.md 6.4 ("any schema extension must increment an explicit version
  attribute"), ADR 0031, FF-1.
- **Format impact**: yes (if the forward-compatibility rule is added).

### F-013 · medium · Saving and loading · Custom dash patterns are saved as solid lines in `.qink`

- **Where**: `src/core/model/stroke.cpp:306-318` (`toXml`), `src/core/formats/xopp.cpp:115-136`
  (`linePattern` builds them on import)
- **Status**: proven (test)
- **What is wrong**: a stroke's pattern is a free list of dash lengths in the model (and the
  Xournal++ import fills it from `style="cust: ..."`), but `.qink` can name only `solid`, `dash`,
  `dashdot` and `dot`; any other pattern is written as `solid`.
- **How it fails**: import a `.xopp` with a custom dash style; it shows dashed. Save as `.qink`
  and open again: the line is solid. Nothing is said. Exporting back to `.xopp` after that also
  gives a solid line.
- **Evidence**: `review/evidence/F-013/` (`tst_f013_custom_dash.cpp`): pattern `{3, 1.5}` comes
  back as `{1, 0}`.
- **Why it happens**: `Stroke::toXml` compares the pattern with the four known ones and falls
  back to `"solid"`.
- **Suggested fix**: write an unknown pattern as its numbers (`style="custom"` plus
  `dashes="3 1.5"`, or `style="3 1.5"`), and read it; raise `docversion`. This is the moment for
  it, see FF-2.
- **Test to add**: `tst_fileformat`: a stroke with a custom pattern survives save and load;
  `tst_xopp`: a `cust:` style survives `.xopp` → `.qink` → `.xopp`.
- **Related**: FF-2, ADR 0009 (Xournal++ exchange).
- **Format impact**: yes.

### F-014 · low · Saving and loading · Discard does not bring the copy up to date as ADR 0032 and the manual say: a just restored copy, or the last seconds of work, are not in `discarded/`

- **Where**: `src/core/formats/recoverywriter.cpp:142-150` (`Writer::discard`),
  `src/app/ui/autosave.cpp:73-83` (`Autosave::discard`), `src/app/ui/mainwindow.cpp:2018-2025`
  (`forgetRestored`), `tests/tst_commands.cpp:5386` (`closeDoesNotWaitForACopy` pins it)
- **Status**: proven (test)
- **What is wrong**: ADR 0032 says "Discard moves it, brought up to date, to
  `recovery/discarded/`" and "Closing with Discard waits for one write"; the manual
  (`docs/QInkDoc.md:159`) says "if you discarded something by mistake, open it from there". The
  code moves whatever copy exists and cancels the one waiting or under way, and it deletes a
  restored leftover outright.
- **How it fails**: (a) restore a copy offered at start, then close the window with Discard
  before the window's own copy is written (within the idle delay, or while the writer is busy
  with a large document): the leftover is removed, the own copy was cancelled, `discarded/` is
  empty: recovered work is gone with no way back. (b) Close with Discard right after a stroke:
  the copy in `discarded/` lacks what was drawn since the last copy, or does not exist if none
  had been written yet.
- **Evidence**: `review/evidence/F-014/` (`tst_f014_discard.cpp`).
- **Why it happens**: `Writer::discard()` starts with `newGeneration()`, which drops the waiting
  copy and cancels the one under way, then moves `m_copy` if there is one;
  `MainWindow::forgetRestored` calls `Recovery::removeLeftover` for the restored copy instead of
  `moveToDiscarded`.
- **Suggested fix**: either do what the ADR says (on Discard write one last copy from the
  snapshot, then move it; move a restored leftover to `discarded/` when no own copy holds it), or
  change ADR 0032 and the manual to say what a discarded copy holds. The first is what a user who
  clicks the wrong button needs.
- **Test to add**: `tst_commands`: restore then Discard leaves the work in `discarded/`; draw,
  Discard at once, the discarded copy holds the stroke. `closeDoesNotWaitForACopy` has to change.
- **Related**: ADR 0032, `docs/QInkDoc.md:159`.
- **Format impact**: no.

### F-015 · low · Saving and loading · After a failed save, the recovery copy that was waiting is not written until the next edit

- **Where**: `src/core/formats/recoverywriter.cpp:159-161` (`save` begins a new generation),
  `src/app/ui/autosave.cpp:281-303` (`finishSave`), `:355-364` (`writeIfDue`)
- **Status**: proven (test)
- **What is wrong**: asking for a save drops the copy that was waiting (rightly, if the save
  works). When the save fails, the copy is not asked for again: `m_asked == m_changes`, so
  `writeIfDue` has nothing to do until the document changes once more.
- **How it fails**: draw, press Ctrl+S while the copy of the last strokes is still waiting; the
  save fails (stick pulled, full disk, folder gone). The user reads the warning and goes to free
  space. Until the next stroke there is no copy of the strokes drawn since the last written
  copy; a crash in that time loses them. In the proof, 1.5 s after the failure (delays 50 ms and
  500 ms) the document is modified, not protected, and the recovery folder is empty.
- **Evidence**: `review/evidence/F-015/` (`tst_f015_failed_save_copy.cpp`).
- **Why it happens**: `Writer::save` calls `newGeneration()` before it knows how the save ends;
  `Autosave::finishSave` with `ok == false` restores the name but does not mark the copy as due.
- **Suggested fix**: in `finishSave`, when the save failed or was cancelled for its size and the
  document is still modified, set `m_asked` back (or call `write()`), so the copy is written at
  once.
- **Test to add**: `tst_commands`: block the writer, draw, ask a copy, fail a save, release:
  `isProtected()` becomes true without another edit.
- **Related**: F-008 (there the copy itself cannot be written), ADR 0032 ("a late write never
  counts newer work as kept" holds; the opposite case is what fails here).
- **Format impact**: no.

## Format freeze candidates

(being written; IDs FF-n are local to this file until the main session numbers them)

- **FF-1 · forward compatibility rule** (see F-012): 1.0 readers ignore unknown elements,
  attributes and ZIP entries and rewrite the file without them. Before the freeze decide what a
  1.0 reader must do with a file from 1.x: keep-and-write-back, or refuse to overwrite. Without a
  rule in 1.0, no later version can add anything safely.
- **FF-2 · dash patterns** (F-013): only four named styles can be written.
- **FF-3 · the `font` attribute of `<text>` is `QFont::toString()`**: an opaque, Qt-version
  dependent list (16 or 17 fields in Qt 6.8, 10 or 11 in Qt 5; Qt 6.8 rejects 18 or more fields
  and then keeps the default font). A file written by a QInk built with a later Qt that adds a
  field shows every text in the default font on 1.0. Write family, size, weight, italic as
  attributes of their own.
- **FF-4 · numbers**: `nan`, `inf` and `-inf` are accepted on reading and written back
  (`NumberText`, `toDouble`); matrices are written with 6 significant digits
  (`geometry.cpp:109-151`), coordinates with 6 decimals. Decide the allowed range and precision
  now. The locale does not affect any number (checked with a German default locale).

## Design notes

(being written)

## Notes for other areas

(being written)

## Not covered

(being written)
