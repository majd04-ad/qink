# F-009: Save writes `<folder>/<name>.qink`, whatever file was opened or chosen

`tst_f009_save_other_file.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

`mojBesideAQinkOfTheSameName`: `notes.moj` (the sample `tests/data/MrWriter.moj`) is opened beside another document `notes.qink`, one stroke is drawn, Save. `saveAsWithoutSuffixThenSave`: Save As with the name `lecture 1.2`, one more stroke, Save, with another document `lecture 1.qink` in the folder. `chapterNamesTypedInTheSaveDialogCollide`: the whole thing through the Save dialog (Qt's own, which the offscreen platform shows as desktops without a native dialog do): a first document is named "Math 1.1" in the dialog, gets five strokes and is saved with Ctrl+S; a second one is named "Math 1.2" and saved with Ctrl+S. All fit `tst_commands`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f009_save_other_file QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f009_save_other_file
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f009_save_other_file
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: all three fail: the other document is replaced and nothing is asked; in the third the five strokes of "Math 1.1" are in no file any more)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF009::mojBesideAQinkOfTheSameName() asked or told: QList() title: "QInk - notes[*]"
QINFO  : TestF009::mojBesideAQinkOfTheSameName() the .moj had 8 elements; notes.qink had 5 and now has 9
FAIL!  : TestF009::mojBesideAQinkOfTheSameName() '!replaced || !told.isEmpty()' returned FALSE. (notes.qink, another document, was replaced without a question)
   Loc: [tst_f009_save_other_file.cpp(289)]
QINFO  : TestF009::saveAsWithoutSuffixThenSave() files: QList("lecture 1.2", "lecture 1.qink") title: "QInk - lecture 1[*]" told: QList()
QINFO  : TestF009::saveAsWithoutSuffixThenSave() the file chosen has 1 elements (the window has 2 ); 'lecture 1.qink' had 7 and now has 2
FAIL!  : TestF009::saveAsWithoutSuffixThenSave() '!replaced || !told.isEmpty()' returned FALSE. ('lecture 1.qink', another document, was replaced without a question)
   Loc: [tst_f009_save_other_file.cpp(317)]
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() Save dialog proposes 2026-12-18-Note-22-21.qink | selected: 2026-12-18-Note-22-21.qink
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() after the first lecture: QList("Math 1.1", "Math 1.qink")
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() Save dialog proposes 2026-12-18-Note-22-21.qink | selected: 2026-12-18-Note-22-21.qink
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() file "Math 1.1": 1 elements
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() file "Math 1.2": 1 elements
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() file "Math 1.qink": 2 elements
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() asked on the second lecture's Ctrl+S: QList()
FAIL!  : TestF009::chapterNamesTypedInTheSaveDialogCollide() 'firstLectureKept || !told.isEmpty()' returned FALSE. (the five strokes of the first lecture are in no file any more, and nothing was asked)
   Loc: [tst_f009_save_other_file.cpp(368)]
Totals: 2 passed, 3 failed, 0 skipped, 0 blacklisted, 712ms
```

Expected after a fix: the other file is untouched (or a question was asked), and Save writes the file that was chosen.

## Changed by the verifier (v01)

The third test used `QFileDialog::selectFile()` to "type" the name. That call leaves the name
field alone when the field has the focus, so the test depended on timing: in the verifier's first
run the second document was saved under the proposed name and the test passed for the wrong
reason. It now types the name with key clicks into the name field, as a user does, and prints
what the dialog proposes and what is selected: Qt's own dialog opens with the whole proposed
name selected, `.qink` included (`QFileDialogPrivate::init` calls `lineEdit()->selectAll()`), so
typing a name removes the suffix. Three runs against the GCC Debug build of 263abef gave the
output above each time (first two tests as before).

Which Save dialogs leave the name without `.qink` (reading of Qt 6.8.3 and of
linuxdeploy-plugin-qt, not run): Qt's own dialog always (it is what the released Linux AppImage
shows, since the AppImage bundles no GTK or KDE platform theme plugin); the GTK dialog and the
GTK portal dialog when the user removes the suffix from the proposed name (GTK selects the name
up to the last dot). The Windows and macOS dialogs and KDE's own dialog add `.qink` to a name
whose ending they do not know as a file type.

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f009_save_other_file PRIVATE cursors.qrc)` after the `qink_add_test` line.
