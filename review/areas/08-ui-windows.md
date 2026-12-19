# Area 08: UI (main window and settings)

Status: DRAFT (unverified)
Reviewer: a08a
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

The reviewer was cut off twice by a usage limit. Everything under "Findings" was checked by hand;
what could not be finished is listed honestly under "Not covered".

## Files read
- src/app/ui/mainwindow.h (430 lines), fully
- src/app/ui/mainwindow.cpp (2574 lines), fully
- src/main.cpp (41), fully
- src/app/appsettings.h (34), src/app/appsettings.cpp (75), fully
- src/app/penpresets.h (47), src/app/penpresets.cpp (69), fully
- src/app/input/tabletapplication.h (26), tabletapplication.cpp (42), fully
- src/app/input/penbuttons.h (61), penbuttons.cpp (131), fully (the settings of the pen buttons)
- src/app/canvas/realsize.h (40), realsize.cpp (83), fully (the calibration setting)
- src/app/ui/autosave.h (136), autosave.cpp (386), fully
- src/app/ui/backgroundopen.h (53), backgroundopen.cpp (167), fully
- src/app/ui/recoverydialog.h (37), recoverydialog.cpp (85), fully
- src/app/ui/statuslabel.h (38), statuslabel.cpp (55), statustext.h (26), statustext.cpp (114), fully
- src/app/canvas/widget.h (608), fully; of widget.cpp only what the window calls: lines 205-275,
  545-575, 790-835, 1805-1875, 1950-1962, 2195-2400, 2480-2586
- src/app/panels/sidepanel.h (28), sidepanel.cpp (38), fully
- src/app/ui/icons.h fully; icons.cpp lines 127-221 only
- artwork/io.github.majd04_ad.QInk.desktop: the `Exec` and `MimeType` lines
- docs/adr 0008, 0015, 0016, 0021, 0023, 0025, 0026, 0029, 0030, 0032, 0033, 0035, 0036, 0041, fully
- CLAUDE.md fully; docs/QInkDoc.md fully
- tests/tst_settings.cpp fully; tests/tst_commands.cpp lines 1-452 and 3450-3475 (fixtures) and
  the list of its test functions; tests/tst_input.cpp only searched, not read

## Findings

### F-072 · medium · UI · Opening several files at once (as the desktop entry offers) opens none of them, without a word

- **Where**: `src/main.cpp:30` (also `artwork/io.github.majd04_ad.QInk.desktop:6`)
- **Status**: unproven
- **What is wrong**: `main()` opens a file only when exactly one was given. The desktop entry says
  `Exec=qink %F`, which tells file managers that QInk takes a list of files in one call.
- **How it fails**: select two or more `.qink` files (or PDFs) in the file manager and choose
  "Open with QInk", or run `qink a.qink b.qink`. One window opens, showing an empty untitled
  document. No file is opened and nothing says so. The same happens for `qink --some-typo x.qink`
  only in so far as the parser stops at unknown options; the silent case is the list of files.
- **Evidence**: none (the review may not start `qink`). What would prove it: run
  `QT_QPA_PLATFORM=offscreen build/bin/qink tests/data/<any>.qink tests/data/<another>.qink` and see
  the window title `QInk - untitled`; or move the argument handling into a function of
  `MainWindow`/`TabletApplication` and test that.
- **Why it happens**: `if (args.size() == 1) { if (!w->loadFile(args.at(0)) ...` : for 0 and for
  2 or more arguments the block is skipped, with no `else`.
- **Suggested fix**: open the first file in the first window and each further one in a window of
  its own, as `MainWindow::openFromSystem` already does for the system's requests (it also waits
  for a read under way, ADR 0035), and say which files could not be opened. Or, if one file a
  process is wanted, change the desktop entry to `%f` (the launcher then starts QInk once per
  file) and print an error for more than one argument.
- **Test to add**: `tst_commands`: a function taking the positional arguments (new, moved out of
  `main()`) given two files opens two windows showing them; given one unreadable file and one
  good file it opens the good one and names the other.
- **Related**: F-073 (what the failure message says); ADR 0035 (one read at a time).
- **Format impact**: no

### F-068 · low · UI · The pen cursor chosen (Pencil or Dot) is lost whenever the window is minimized and brought back

- **Where**: `src/app/ui/mainwindow.cpp:1923` (written only at `mainwindow.cpp:1965`)
- **Status**: proven (test)
- **What is wrong**: `MainWindow::showEvent` reads the `cursorIcon` setting and applies it at every
  show event, not only the first; the setting is written only when a window closes. Qt sends a
  show event each time a minimized window is restored.
- **How it fails**: Tools › Pen Cursor › Dot Cursor. Minimize the window, restore it: the pen
  cursor is the pencil again and the menu shows Pencil checked. With two windows it goes the
  other way too: closing window B writes B's cursor, and the next restore of window A switches A
  to it.
- **Evidence**: `review/evidence/F-068/`, `tst_a08a penCursorChoiceIsKeptWhenTheWindowIsRestored`
  fails with `Actual (canvas->penCursor()): 0, Expected (Widget::Cursor::DOT): 1`.
- **Why it happens**: in `showEvent`, after the `m_shownBefore` block (which ADR 0026 added so
  that a window shown again keeps its zoom), `Widget::Cursor storedValue =
  static_cast<Widget::Cursor>(settings.value("cursorIcon").toInt()); m_mainWidget->setPenCursor(storedValue);`
  runs unconditionally.
- **Suggested fix**: read the cursor once, in the constructor or inside the `!m_shownBefore`
  block, and save it when it is chosen and apply it to every window, as pressure, the shape fill
  and the pen buttons are (ADR 0018, 0021), so that the last window closed does not decide.
- **Test to add**: the evidence test, in `tst_input` beside the test that a window shown again
  keeps its zoom; and one that a cursor chosen in one window is the cursor of a window made after.
- **Related**: ADR 0026 ("A window shown again keeps its zoom").
- **Format impact**: no

### F-069 · low · UI · After a restart with the toolbars hidden, "show Toolbar" is checked and the first T does nothing

- **Where**: `src/app/ui/mainwindow.cpp:718-723`, `1821-1833` (`toolbar()`), `2027-2041` (`updateGUI`), `2550-2555` (`loadMyState`)
- **Status**: proven (test)
- **What is wrong**: the toolbars' visibility is kept with the window's state and restored, but
  the View › show Toolbar action always starts checked and is never set from what was restored.
- **How it fails**: press T (the toolbars hide), close QInk, start it again. The toolbars are
  hidden, as left, and View › show Toolbar shows a check mark. Pressing T does nothing visible
  (it unchecks the action and "hides" hidden toolbars); only the second T brings the toolbars
  back. A user who hid the toolbars by accident and restarts finds no toolbars and a menu that
  says they are shown.
- **Evidence**: `review/evidence/F-069/`, `tst_a08a toolbarActionFollowsTheRestoredToolbars`:
  `checked while hidden: true visible after one press: false after two: true`.
- **Why it happens**: `m_toolbarAct->setChecked(true);` in `createActions()`; `loadMyState()`
  then calls `restoreState()`, which hides the four toolbars; `updateGUI()` sets
  `m_statusbarAct->setChecked(statusBar()->isVisible())` and the fullscreen action, but not
  `m_toolbarAct`. `toolbar()` sets the visibility from the action's check mark.
- **Suggested fix**: in `updateGUI()` (or after `loadMyState()`), check the action if any of the
  four toolbars is visible. Note that Qt's own toolbar context menu can hide single toolbars,
  which the action does not follow either: connecting to each toolbar's `visibilityChanged` covers
  both.
- **Test to add**: the evidence test, in `tst_commands` beside `toolbarsKeepTheirPlace`.
- **Related**: none.
- **Format impact**: no

### F-071 · low · UI · A file name in a message box is taken as rich text: markup in the name is rendered, and the reason loses its line

- **Where**: `src/app/ui/mainwindow.cpp:1242` (also `1131`/`1145`, `1290`, `1447-1453`, `1523-1528`, `1546`, `269-275`, `2292-2295`; `src/app/ui/backgroundopen.cpp:97-106`)
- **Status**: proven (test)
- **What is wrong**: the message boxes that name a file or a document put the name into the text
  and leave `QMessageBox`'s text format at `Qt::AutoText`. Qt then shows the whole text as HTML
  whenever its first line holds something that looks like a tag, which a file name may.
- **How it fails**: a file called `Notes <b> final.pdf`, `<i>x</i>.qink` or
  `a<img src=pic.png>.qink` (all legal names; a file received from someone else brings its name
  with it). When opening, saving, inserting or exporting it fails, or it is too large, the box
  shows the rest of the text bold or italic, tries to load the picture named, shows `<a href>`
  text as a link, and joins the second line ("... could not be written: No such file or
  directory", or the list of documents that could not be restored) to the first, since a line
  break is white space in HTML. The user cannot read the real file name from the message.
- **Evidence**: `review/evidence/F-071/`, `tst_a08a fileNameInAMessageIsPlainText`: for
  `exportPdfTo("/no-such-folder/<b>notes <img src=x>.pdf")` the box's format is `Qt::AutoText`
  and `Qt::mightBeRichText(box->text())` is true.
- **Why it happens**: `QMessageBox::warning(this, tr("Export PDF"), tr("Could not export %1.\n%2").arg(QDir::toNativeSeparators(fileName), error));`
  and its siblings; no box calls `setTextFormat(Qt::PlainText)` and no name is escaped. Only
  `about()` sets a format, on purpose (`Qt::RichText`).
- **Suggested fix**: one helper that makes the window's message boxes with
  `setTextFormat(Qt::PlainText)` (or escapes what is put into `%1` with `QString::toHtmlEscaped()`
  where rich text is wanted), used for every box whose text holds a file name, a document name or
  an error string from a library.
- **Test to add**: the evidence test, in `tst_commands` beside `failedExportIsTold`; the same for
  the failed-save box (`failedSaveWarnsAndKeepsTheOldName`) with a name holding `<b>`.
- **Related**: F-073 (the boxes that name nothing).
- **Format impact**: no

### F-073 · low · UI · "Couldn't open file" says neither which file nor why, and three of its four boxes belong to no window

- **Where**: `src/app/ui/mainwindow.cpp:1076-1078` (also `1275-1277`, `1358`; `src/main.cpp:32-34`)
- **Status**: unproven
- **What is wrong**: when a file cannot be opened or imported the user gets a box with the text
  "Couldn't open file" only: no file name, no reason (not found, no permission, damaged, not a
  QInk file, unknown extension), no title, not translatable (a plain string literal, three
  times), and made without a parent window (`QMessageBox errMsgBox;`,
  `QMessageBox::warning(nullptr, ...)`).
- **How it fails**: File › Open on a damaged `.qink`, `qink notes.txt`, `qink some-folder`, a file
  on a share that went away: "Couldn't open file". The user cannot tell a damaged document from a
  wrong path. On Wayland a dialog without a parent is a free top-level window the compositor may
  put anywhere, also behind the main window, which meanwhile takes no input (the box is
  application-modal). Compare Export and Insert PDF, which name the file (`mainwindow.cpp:1242`,
  `1290`), and the manual: "If the export fails, QInk says why."
- **Evidence**: none run. What would prove it: in `tst_commands`, answer the next modal after
  triggering File › Open on a damaged file (as `windowKeepsItsDocumentWhenOpeningFails` sets one
  up) and check that the box's text holds the file name and that `box->parentWidget()` is the
  window.
- **Why it happens**: `if (!loadFile(fileName) && !wasCancelled()) { QMessageBox errMsgBox; errMsgBox.setText("Couldn't open file"); errMsgBox.exec(); }`;
  `loadFile()` returns only a `bool`, so no reason reaches the window (`PdfExport::write` has an
  `error` string; the readers have none).
- **Suggested fix**: one function `tellOpenFailed(fileName)` used by all four places:
  `QMessageBox::warning(this, tr("Open File"), tr("%1 could not be opened.").arg(native name))`
  with the window as parent and plain text (F-071); say at least "not found", "cannot be read"
  and "not a file QInk can open (extension)" apart, which the window can find out itself with
  `QFileInfo` before reading.
- **Test to add**: as under Evidence, `tst_commands`.
- **Related**: F-071, F-072; CLAUDE.md section 5 (dialogs parented to an active widget).
- **Format impact**: no

### F-070 · low · UI · A document whose name holds "[*]" shows a wrong window title

- **Where**: `src/app/ui/mainwindow.cpp:321-325`
- **Status**: proven (test)
- **What is wrong**: the title is built as `QInk - <name>[*]`, and Qt takes "[*]" anywhere in a
  window title for the place of the modified mark. A "[*]" in the document's name is therefore
  eaten.
- **How it fails**: save a document as `a[*]b.qink`: the title bar shows `QInk - ab[*]` for the
  saved document, a wrong name and a literal `[*]`.
- **Evidence**: `review/evidence/F-070/`, `tst_a08a titleShowsAFileNameWithThePlaceholder`:
  `title set: "QInk - a[*]b[*]" title shown: "QInk - ab[*]"`.
- **Why it happens**: `title.append(docName); title.append("[*]"); setWindowTitle(title);` with
  the name put in as it is.
- **Suggested fix**: write the name's "[*]" as "[*][*]" (Qt's own escape) before appending the
  placeholder; or use `setWindowFilePath()` and let Qt build the title, which also gives macOS its
  proxy icon.
- **Test to add**: the evidence test, in `tst_commands` beside `windowShowsUnsavedChanges`.
- **Related**: ADR 0016 (the modified mark).
- **Format impact**: no

### F-074 · low · UI · On macOS the first start probably copies the system's global preferences into QInk.conf

- **Where**: `src/app/appsettings.cpp:38-39` and `48-56`
- **Status**: unproven
- **What is wrong**: where no `MrWriter.conf` exists, `migrateFromMrWriter()` opens upstream's
  settings as `QSettings("unruhschuh", "MrWriter")` in the native format with Qt's fallbacks on,
  and `migrateFrom()` copies every key of `allKeys()`. Qt's documentation (QSettings, "Platform
  Limitations") says: "On macOS and iOS, allKeys() will return some extra keys for global
  settings that apply to all applications ... Calling setFallbacksEnabled(false) will hide these
  global settings." So on a Mac that never had MrWriter, `keys.isEmpty()` is false, and the
  user's global preferences (`AppleLanguages`, `NSNavLastRootDirectory`, keyboard and locale
  settings and so on) are written into `~/Library/Preferences/QInk/QInk.conf`, with the log line
  "Moved the settings from ...". On Linux the same call also reads `/etc/xdg/unruhschuh/...` and
  `unruhschuh.conf`, which is harmless.
- **How it fails**: first start of QInk on any Mac: QInk.conf holds dozens of keys that are not
  QInk's. Nothing visible breaks today, as none of QInk's keys is likely to be among them; but a
  later key of QInk's could meet a value it never wrote, and a settings file sent along with a bug
  report carries the user's system preferences.
- **Evidence**: none (no macOS machine in this review). What would prove it: on macOS, run
  `QSettings s("unruhschuh", "MrWriter"); qDebug() << s.allKeys().size();` with no such
  preferences file (expected: not 0), or start QInk once with a fresh account and read QInk.conf.
  `tst_settings` cannot see it: it uses file-based settings in the INI format for "upstream".
- **Why it happens**: `QSettings upstream(QStringLiteral("unruhschuh"), QStringLiteral("MrWriter")); migrateFrom(upstream);`
  then `const QStringList keys = old.allKeys(); if (keys.isEmpty()) return; ... settings.setValue(key, old.value(key));`.
- **Suggested fix**: `upstream.setFallbacksEnabled(false);` before reading, so that only the
  application's own primary location counts on every platform.
- **Test to add**: `tst_settings`: `migrateFrom()` given a `QSettings` whose only keys come from a
  fallback location copies nothing (on Linux: a file `unruhschuh.conf` in test mode's folder beside
  no `unruhschuh/MrWriter.conf`).
- **Related**: ADR 0008; the design note on removing upstream's settings below.
- **Format impact**: no

## Checked and found in order (no finding)

- **Wayland popup rule (CLAUDE.md 5)**, in the files of this half: no `QCursor::pos`, no `Qt::Tool`,
  `Qt::FramelessWindowHint` or `Qt::ToolTip` window anywhere in `src/app` (grep). The quick menu is
  a `Qt::Popup` child of the window placed with `mapToGlobal` of the canvas position
  (`mainwindow.cpp:1751-1760`); the page and saved menus are `QMenu(this)` shown with `popup()`
  (`2347-2388`, `2396-2414`); the drag picture is a child widget; the side panel cannot float
  (`sidepanel.cpp:17`). `restoreGeometry`/`restoreState` are the only geometry restores
  (`2553`, `2568`); on Wayland the position part is ignored by the compositor and nothing depends
  on it.
- **Colours**: `mainwindow.cpp`, `statuslabel.cpp`, `statustext.cpp`, `main.cpp` hold no hex colour,
  no `Qt::white/black/gray`, no `QColor` literal and no `setStyleSheet`. The status bar's swatch is
  the pen's colour (content). `StatusLabel::paintEvent` draws with `palette()` and
  `foregroundRole()`.
- **XDG**: `AppSettings` is an INI file in `AppConfigLocation` (`appsettings.cpp:20`); recovery copies
  and saved drawings are under `AppDataLocation`. Nothing in these files writes into `$HOME` itself;
  `QDir::homePath()` is only the folder file dialogs start in.
- **Damaged settings** (`tst_a08a damagedSettingsAreSurvived`, ASan+UBSan build, passes): for each
  of 15 junk values (text, -1, 99, INT_MAX, INT_MIN, NaN, infinity, 0.0, -3.5, 1e308, 100,000
  bytes of 0xff, an empty byte array, a short binary blob, a string list, a 100,000-letter string)
  written to **every** key the window reads (`cursorIcon`, `shapeFill`, `pressure`,
  `MainWindow/geometry`, `MainWindow/windowState`, `MainWindow/sidePanelTab`, the four
  `penButtons/*`, `realSizeCalibration/<screen>`), a `MainWindow` is made, shown and closed: no
  sanitizer report, the pen cursor is one of the two, the zoom is finite, the status bar shows no
  nan/inf. The same for a settings file that is binary junk and for one without read permission.
  A geometry saved at (50000, 40000) with 9000 x 7000 is brought back onto the screen by Qt
  (`geometryFromAScreenThatIsGone`, passes). The test file is in `review/evidence/F-068/tst_a08a.cpp`.
- **Qt idioms (CLAUDE.md 4)** in these files: no `SIGNAL()`/`SLOT()`; every lambda connection has a
  context object; no `enterEvent` override here. Raw `new` without a parent: `new DropDownButton()`
  (four times, `mainwindow.cpp:957-1014`), `new QWidget()` for the status bar gaps (`230`),
  `new PageList(...)`/`new SavedList(...)` (`181`, `186`): each is handed to a toolbar, the status
  bar or the side panel a line or two later, which the rule allows ("immediately transferred").
- **The Save / Discard / Cancel question**: New (`1033`), Open (`1049`), Import (`1249`) and close
  (`1955`) all call `finishEditing()` then `maybeSave()`; `loadFile()` itself does not ask, and its
  callers are a new window (`main.cpp`, `openFromSystem`) or `openFile()`; `offerRecovery` restores
  into the first window only when it is untitled, unmodified and has no text being typed (`2263`).
  A cancelled Save dialog inside the question keeps the window (`saveFile` returns false).
  The canvas takes dropped pictures only, never documents (`widget.cpp:2488-2585`), and there is no
  recent-files menu, so neither can replace a document.

## Format freeze candidates

None seen in this half: the settings file is not the document format. One note on what 1.0 will
have to keep reading: the settings keys (`cursorIcon` as a bare enum number; `shapeFill` as
-1/128/255; `penButtons/*` as text; `realSizeCalibration/<maker model serial-or-port>`). They are
not versioned. `cursorIcon` is the only one stored as an enum's number; store a word, as the pen
buttons do, before more cursors are added.

## Design notes

- **Taking over upstream MrWriter's settings deletes them** (ADR 0008, `appsettings.cpp:63-73`).
  The upstream program (organization `unruhschuh`) is another application that the user may still
  have installed and use; QInk's first start clears its settings (the registry key on Windows, the
  property list on macOS) and removes its file and folder. Copying without removing, for upstream's
  settings, would cost nothing: `migrateFrom` already does nothing once QInk.conf exists.
- **Quit with several windows closes them one at a time** (`tabletapplication.cpp:33-42`): a Cancel
  in the third window's question leaves the first two already closed (saved or discarded). ADR 0035
  words it as "Quitting stops at that window". Asking every window first and closing only when all
  agreed would make Cancel cancel the whole quit.
- **The title's mark and the status bar can disagree**: `modified()` sets the title's mark from
  `Editor::isModified()` alone (`mainwindow.cpp:1733`), while the status bar says Unsaved also for
  text being typed (`2091`). Typing into a saved document shows "Unsaved" below and no mark above
  until the text is finished. Not proven by a test here.
- **Every new window takes the one stored geometry** (`loadMyGeometry`), so New Window and Clone
  Window open exactly over the window they came from where the platform lets clients place windows
  (X11, Windows, macOS). A small offset, or leaving the position to the window manager for all but
  the first window, would show that a window opened.
- **Save As starts in the home folder** under the name `<date>-Note-<time>.qink` (`1084-1090`), and
  Export for an unsaved document starts with the home folder itself as the name (`1223`).
  `QStandardPaths::DocumentsLocation` and the last folder used would suit better.

## Notes for other areas

- Saving and loading: `askForFileName()` (`mainwindow.cpp:1091`) and `exportPDF()` (`1186`) add no
  suffix when the user types a name without one (`exportXournalpp()` does, `1493`). F-009 covers the
  `.qink` case; a PDF exported as `notes` has the same cause.
- Canvas: `updatePageStatus()` (`mainwindow.cpp:1877-1900`) runs at every scroll step and zoom step
  and each time sets a new `QIcon` on the Page Down action (`setIcon` always emits
  `QAction::changed`, which every toolbar button and menu showing the action answers). Not measured.
- Panels (a08b): the quick menu is a `Qt::Popup` child of the window, so the window's
  single-key shortcuts (Q, W, E, R, S, T, F, 1-8) stay active while it is open; not tested.
- Tests: no test starts from a settings file with unexpected values on a real `MainWindow`
  (`tst_settings` is a GUI-less test and covers the pen buttons' text only); `tst_a08a
  damagedSettingsAreSurvived` can be taken over as it is. No test covers `main()`'s arguments.
- Manual: Save File as is listed as Ctrl+Shift+S; `QKeySequence::SaveAs` has no key on Windows.

## Not covered

- Cut off twice by a usage limit, so the following were **read but not tested**: actions triggered
  twice quickly (double Ctrl+S, Ctrl+O during an open, close during an export) beyond the project's
  own tests (`closeWaitsForTheSaveUnderWay`, `secondOpenWhileOpeningIsRefused`,
  `closingWhileOpeningCancels`, `exportWhileEditingIsRefused`); session-manager logout
  (`commitData`) and macOS Quit, which go through Qt's `closeAllWindows` and each window's
  `closeEvent`; the FileOpen path on macOS (`openFromSystem` makes a second window beside the empty
  first one at start; not verified).
- Use-after-free after nested event loops: read for every `exec()` in `mainwindow.cpp`,
  `autosave.cpp` and `backgroundopen.cpp`. No window sets `WA_DeleteOnClose` (F-043), so `this`
  outlives each loop today; **when F-043 is fixed by deleting closed windows, every one of these
  sites (`mainwindow.cpp:278, 1078, 1277, 1456, 1531, 1818, 1993, 2174, 2259, 2409, 2522` and
  `Autosave::finishSaves`) uses `this` after its loop** and must be looked at again. Not proven.
- A palette or theme change while QInk runs (`PaletteChange`, `ThemeChange`): only read. The icons
  are drawn in the palette of the moment (`icons.h`); whether `Icons::themed()` follows a change of
  the icon theme was not tested.
- Keyboard layouts where digits need Shift (AZERTY): whether the tool shortcuts `Shift+5` and
  `Shift+6` can be typed there was not checked.
- Right-to-left and non-UTF-8 file names in the title and messages: not tested.
- macOS and Windows behaviour (F-074, the native menu bar, Quit): no such machine.
