# Area 01: Saving and loading

Status: VERIFIED
Reviewer: a01
Verifier: v01
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

12 findings: 2 critical (F-008, F-009), 2 high (F-010, F-011), 2 medium (F-012, F-013),
6 low (F-014, F-015, F-030, F-031, F-032, F-033). One more, F-029 (medium), was dropped by the
verifier as a recorded decision and is under "Design notes". All are proven by a test under
`review/evidence/F-NNN/`; the reviewer built every test against the Clang ASan+UBSan build of
the reviewed commit, the verifier rebuilt and re-ran every one against the GCC Debug build,
as an unprivileged user on the offscreen platform. No severity was changed.

Twins in other files, for the main session to merge (not merged here): F-013 is F-028 in
`02-untrusted-input.md`; F-012 and F-024 in `14-format-freeze.md` are two sides of one gap;
F-022 was taken for F-008's defect and left unused. F-023 (the `font` attribute) is FF-3 below,
F-018 (numbers not checked) is FF-4.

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
- `tests/tst_commands.cpp`: the helpers and the tests on Save, Discard and recovery named in the
  findings. `tests/tst_fileformat.cpp`: the list of tests, and the round-trip tests (378-440,
  581-640). `tests/tst_xopp.cpp`: the list of tests only. `tests/tst_recovery.cpp`: not read.

## Findings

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

## Questions asked, and what holds

Checked and found right (by test where a test is named, otherwise by reading):

- **Is every save atomic?** Yes for Save, Save As, recovery copies, their descriptions, saved
  drawings and `.xopp` export, where a temporary file can be made beside the target: old file
  intact and no temporary file left after a write that fails part way
  (`tst_f029_in_place_write.cpp`, first test, with `RLIMIT_FSIZE`). QSaveFile flushes the data to
  disk before the rename (it ignores an fsync error) and does not sync the folder: after a power
  cut the file is the old or the new one. The exception is the in-place write of ADR 0031 (was
  F-029, see "Design notes"). *Spot-checked by the verifier*: that first test re-run, old file
  intact and only `notes.qink` in the folder.
- **Symlinks, read-only files, folders, devices**: QSaveFile follows a symlink and replaces its
  target (the link stays); an existing read-only file and a folder as target are refused with
  "Couldn't save". Network and FAT folders were not tried.
- **Does a failed save mark the document clean, drop the copy, or rename the document?** It
  stays modified, the name is given back (`m_goodFile`), the recovery copy on disk stays. Only
  the copy that was waiting is lost (F-015).
- **Older files**: `docversion` 0-6, gzip and plain XML, `.moj`, and the 96/72 text conversion
  below version 3 are read and covered by `qinkDocumentVersion`, `qinkLoadScalesTextOfOlderVersions`,
  `qinkOlderFilesArePlain`. Every sample in `tests/data` (`MrWriter.moj`, `pen_button_menu.moj`,
  `strokes.xoj`) gives the same XML from the model, after save and load, and after a second save
  and load (my probe). A document with every element type (dash-dot stroke with fill, square
  caps and see-through colour; text with font, spaces, tabs and a turned, scaled matrix; picture
  with a matrix) comes back equal to 6 significant digits and is stable from the first save on.
- **Locale, NaN, inf**: no number depends on the locale (checked with a German default locale).
  *Spot-checked by the verifier*: with `QLocale::setDefault(German)` a stroke and a turned text
  are written with points (`width="1.25"`, `10.5 20.25`) and read back to the same XML. The C
  library has no German locale on this machine, so `LC_NUMERIC` could not be set by either of
  us; by reading, `src/core` (PDF export aside) turns numbers into text and back only with
  `QString::number`, `toDouble()` and `QLocale::c()`, none of which follows it.
  `nan`, `inf`, `-inf` are written and read as such (see FF-4, F-018).
- **Recovery**: a copy is never bound to a file that changed (fingerprint); locks of a crashed
  process are judged by QLockFile (PID, host, boot), with the Flatpak limit ADR 0032 names;
  copies and descriptions are written atomically; a write carries its stamp, so a late write
  does not count newer work as kept (read, and `tst_commands`). What does not hold: F-010,
  F-014, F-015, F-030, F-033. *Spot-checked by the verifier* with a test of its own: a copy of
  `notes.qink` restored after the file was rewritten, after one byte of it was changed with size
  and time kept, and after it was deleted gives an untitled document each time, and Save asks
  for a name; unchanged, it is "notes" again. The promise has the gap of F-010 and F-009 (b):
  the file checked (`X.xopp`, `X.moj`) is not the file Save writes (`X.qink`).
- **Export to `.xopp` and `<file>.bg.pdf`**: the PDF is written first and put back if the
  `.xopp` fails (`failedExportLeavesThePdfBesideAsItWas`). A crash between the two leaves the new
  PDF beside the old `.xopp`.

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

## Format freeze candidates

(local numbers; the main session gives the final IDs)

- **FF-1 · forward compatibility rule** (F-012, F-024): 1.0 readers ignore unknown elements,
  attributes, layers, stroke tools and ZIP entries, and rewrite the file without them. Decide
  now what a 1.0 reader does with a 1.x file: keep and write back, or refuse to overwrite on a
  "needs at least" mark. Without a rule in 1.0 no later version can add anything safely.
- **FF-2 · dash patterns** (F-013, F-028): only four named styles can be written.
- **FF-3 · the `font` attribute of `<text>` is `QFont::toString()`** (F-023): an opaque,
  Qt-version dependent list (16 or 17 fields in Qt 6.8, 10 or 11 in Qt 5; Qt 6.8's `fromString`
  rejects 18 or more fields and the text keeps the default font; a family holding a comma is cut
  at it). Write family, size, weight, italic, underline as attributes of their own.
- **FF-4 · numbers** (F-018): `nan` and `inf` are accepted and written back; matrices and pen
  widths have 6 significant digits (`geometry.cpp:109-151`), so a text at 12345.678 moves by
  0.02 pt on the first save; coordinates have 6 decimals. Fix the range and precision now.
- **FF-5 · the document does not know its own file name** (F-009): not in the file, but the
  rule "the file is `<name>.qink`" is what a frozen 1.0 teaches users and scripts.
- **FF-6 · text content**: decide what a `<text>` may hold (F-008) and that line ends are `\n`.

## Design notes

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

## Notes for other areas

- Untrusted input (a02), found by the verifier and not numbered: a `.xopp` whose text holds a
  control character (U+000B, U+000C, U+0001 ...) cannot be opened at all. Xournal++ writes such
  characters raw (`XmlTextNode::writeOut` replaces only `&`, `<`, `>`) and reads them back;
  QInk's reader refuses the file. Proof: `review/evidence/F-008/tst_v01_f008_routes.cpp`,
  rows "raw VT", "raw FF", "raw U+0001" (`loadXopp: false`). Low: nothing is lost, the import
  is refused. The fix of F-008 (clean the text) should cover reading too.
- Release (a09 or whoever owns packaging): the AppImage bundles no GTK or KDE platform theme
  plugin (`release.yml` does not set `DEPLOY_PLATFORM_THEMES`), so it shows Qt's own file
  dialogs on every desktop; see F-009 for why that matters.
- Untrusted input (a02): `readPagePart` drops `stroke` elements whose `tool` is not `pen`
  without a word; `.xopp` import drops strokes with fewer than two points or an odd number of
  coordinates silently.
- Model (a04): `Stroke::transform` takes `sqrt` of the matrix determinant; a mirroring matrix
  (negative determinant) gives a NaN pen width, which is then saved (not run, read only).
- UI (a08): the "Couldn't open/save" boxes give no reason (errno, full disk, read-only);
  `main.cpp` opens a file only when exactly one argument is given, so two files selected in a
  file manager open none; the recovery lock is per host, so a home folder on NFS used from two
  machines never sees the other's copies as stale.
- Manual (a11): `docs/QInkDoc.md:159` on Discard (F-014); nothing in the manual says that Save
  writes `<name>.qink` (F-009) or that a `.moj` is saved as `.qink`.
- Threads (a03): `writeWaiting` is posted before `setOriginal` after Save As; a copy written in
  between may record the old original (read only, not proven).

## Not covered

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

## Dropped after verification

- F-029 · Where no temporary file can be made beside the document, a save that fails part way
  destroys the document on disk · true as described and reproduced, but the in-place write is
  a recorded decision (ADR 0031 "Saving", ADR 0041), not a defect; the reviewer had found no
  ADR for it. Its substance and proposals are in "Design notes".
