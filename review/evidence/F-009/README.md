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
   Loc: [tst_f009_save_other_file.cpp(278)]
QINFO  : TestF009::saveAsWithoutSuffixThenSave() files: QList("lecture 1.2", "lecture 1.qink") title: "QInk - lecture 1[*]" told: QList()
QINFO  : TestF009::saveAsWithoutSuffixThenSave() the file chosen has 1 elements (the window has 2 ); 'lecture 1.qink' had 7 and now has 2
FAIL!  : TestF009::saveAsWithoutSuffixThenSave() '!replaced || !told.isEmpty()' returned FALSE. ('lecture 1.qink', another document, was replaced without a question)
   Loc: [tst_f009_save_other_file.cpp(306)]
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() after the first lecture: QList("Math 1.1", "Math 1.qink")
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() file "Math 1.1": 1 elements
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() file "Math 1.2": 1 elements
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() file "Math 1.qink": 2 elements
QINFO  : TestF009::chapterNamesTypedInTheSaveDialogCollide() asked on the second lecture's Ctrl+S: QList()
FAIL!  : TestF009::chapterNamesTypedInTheSaveDialogCollide() 'firstLectureKept || !told.isEmpty()' returned FALSE. (the five strokes of the first lecture are in no file any more, and nothing was asked)
   Loc: [tst_f009_save_other_file.cpp(357)]
Totals: 2 passed, 3 failed, 0 skipped, 0 blacklisted, 712ms
```

Expected after a fix: the other file is untouched (or a question was asked), and Save writes the file that was chosen.
