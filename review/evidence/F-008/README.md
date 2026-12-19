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

## Added by the verifier (v01)

Both tests were rebuilt against the GCC Debug build of 263abef and run again: the same output
(3 passed, 9 failed).

`tst_v01_f008_routes.cpp` (links `QInkCore`; `qink_add_test(tst_v01_f008_routes QInkCore)`) is a
probe, not a test to add: it prints by which routes such a character can reach a text. It
passes; read its output:

```
xoppWithCharacter(raw VT) loadXopp: false
xoppWithCharacter(char ref VT, as g_markup_escape_text writes) loadXopp: false
xoppWithCharacter(raw FF) loadXopp: false
xoppWithCharacter(raw U+0001) loadXopp: false
xoppWithCharacter(C1 U+0085) loadXopp: true
xoppWithCharacter(C1 U+0085) text: "a\u0085b" toQInkXml empty: false saveQInk: true
xoppWithCharacter(DEL) loadXopp: true
xoppWithCharacter(DEL) text: "a\u007Fb" toQInkXml empty: false saveQInk: true
pasteTextRoute() toQInkXml empty: true
```

So: the characters come in by paste only (Ctrl+V in the text box, and Edit > Paste Text, which
makes a text of `QMimeData::text()` unchanged). They do not come in through a file: Qt's XML
reader refuses a file that holds one, raw or as `&#xb;`. That is a defect of its own on the
import side: Xournal++ writes a text's control characters raw (`XmlTextNode::writeOut` replaces
only `&`, `<`, `>`) and reads them back, QInk cannot open such a `.xopp` at all. U+007F to
U+009F are written and read without trouble.

Note (verifier v01): the proof was built with `tests/cursors.qrc` among the sources, as `tst_commands` has it; if the cursor images are reported missing, add `target_sources(tst_f008_control_character PRIVATE cursors.qrc)` after the `qink_add_test` line.
