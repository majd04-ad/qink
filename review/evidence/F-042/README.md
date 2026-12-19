# F-042: a Xournal++ file whose text holds a control character cannot be imported

`tst_xopp_control_character.cpp` is a `Qt6::Test` probe (core only, links `QInkCore`; it is the
verifier's probe for F-008, `review/evidence/F-008/tst_v01_f008_routes.cpp`, copied). Its rows build a
one-page `.xopp` whose `<text>` holds one character and call `QInkDoc::loadXopp`. The probe prints
what happened and asserts nothing, so it passes; read the `QINFO` lines.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/`, rename the `#include "....moc"` line at its end to match the file name, and
add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_xopp_control_character QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_xopp_control_character
QT_QPA_PLATFORM=offscreen ./build/bin/tst_xopp_control_character
```

## Output at 263abef (run by the verifier v01 and again by the main session)

```
QINFO  : xoppWithCharacter(raw VT) loadXopp: false
QINFO  : xoppWithCharacter(char ref VT, as g_markup_escape_text writes) loadXopp: false
QINFO  : xoppWithCharacter(raw FF) loadXopp: false
QINFO  : xoppWithCharacter(raw U+0001) loadXopp: false
QINFO  : xoppWithCharacter(C1 U+0085) loadXopp: true
QINFO  : xoppWithCharacter(DEL) loadXopp: true
```

Expected after a fix: the first four rows open, the text without the character (or with a line break in
its place for U+000B and U+000C), and the import's list of losses says so.
