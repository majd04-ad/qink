# F-008: a text with a control character makes the whole document impossible to save

`tst_f008_control_character.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

Core rows (`textWithControlCharacterCanBeSaved`, fit for `tst_fileformat`): a document with three strokes and one text holding the character; `toQInkXml`, `saveQInk` and `saveXopp` must work. Window test (`pastedVerticalTabDoesNotStopSaving`, fit for `tst_commands`): a saved document, then "first line\vsecond line" pasted into a text box, two more strokes, then Save.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f008_control_character QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f008_control_character
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f008_control_character
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: every row but "plain" fails; in the window test no recovery copy exists, Save shows "Couldn't save ...", and the file keeps 1 of the 4 elements)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF008::textWithControlCharacterCanBeSaved(plain (passes)) toQInkXml gives XML: true saveQInk: true saveXopp: true
PASS   : TestF008::textWithControlCharacterCanBeSaved(plain (passes))
QINFO  : TestF008::textWithControlCharacterCanBeSaved(form feed) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(form feed) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(vertical tab) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(vertical tab) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(U+0001) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(U+0001) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(escape) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(escape) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(NUL) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(NUL) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(U+FFFE) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(U+FFFE) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(U+FFFF) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(U+FFFF) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::textWithControlCharacterCanBeSaved(lone surrogate) toQInkXml gives XML: false saveQInk: false saveXopp: false
FAIL!  : TestF008::textWithControlCharacterCanBeSaved(lone surrogate) 'hasXml' returned FALSE. (toQInkXml() returns nothing: the whole document cannot be written)
   Loc: [tst_f008_control_character.cpp(274)]
QINFO  : TestF008::pastedVerticalTabDoesNotStopSaving() text on the page: "first line\u000Bsecond line"
QINFO  : TestF008::pastedVerticalTabDoesNotStopSaving() recovery copies: QList() Autosave::failed emitted: 1 status bar: "Could not keep a copy of unsaved changes in /tmp/tst_f008_control_character-YNUVsv"
QINFO  : TestF008::pastedVerticalTabDoesNotStopSaving() told on Save: QList("Couldn't save /tmp/tst_f008_control_character-Hdfitn/notes.qink.") elements in the file after Save: 1 of 4
FAIL!  : TestF008::pastedVerticalTabDoesNotStopSaving() '!copies.isEmpty()' returned FALSE. (no copy of the unsaved work could be written)
   Loc: [tst_f008_control_character.cpp(326)]
Totals: 3 passed, 9 failed, 0 skipped, 0 blacklisted, 1139ms
```

Expected after a fix: all rows pass (the character is replaced or dropped), a recovery copy is written and Save writes 4 elements.
