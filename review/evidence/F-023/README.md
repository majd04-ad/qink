# F-023: a text's font is `QFont::toString()`, which Qt 6.11 changed

`tst_f023_font_string.cpp` is a `Qt6::Test` case that links `QInkCore`. Add it to
`tests/CMakeLists.txt` with `qink_add_test(tst_f023_font_string QInkCore)` (as the other core tests), build
with Qt 6.8 (the Qt of CI and of the release packages), and run it on the offscreen platform:

    cmake --build build && QT_QPA_PLATFORM=offscreen build/bin/tst_f023_font_string

Observed at the reviewed commit with Qt 6.8.3 (`tst_f023_font_string.log`):

    QWARN  : ... QFont::fromString: Invalid description 'DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0'
    QINFO  : ... Qt 6.8.3 reads the 6.8 form as "DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1"
    QINFO  : ... Qt 6.8.3 reads the 6.11 form as "Sans Serif,9,-1,5,400,0,0,0,0,0,0,0,0,0,0,1"
    FAIL!  : TstF023::textFromQInkOnQt611KeepsItsFont() Compared values are not the same
       Actual   (qt611->m_font.family()): "Sans Serif"
       Expected (qt68->m_font.family()) : "DejaVu Serif"
    FAIL!  : TstF023::fontIsWrittenInAFormOfQInksOwn() ... (the font attribute is QFont::toString() of the Qt that QInk was built with)

The first test is a `docversion` 7 document with one text written twice: its `font` as Qt 6.8 writes
it (16 fields) and as Qt 6.11 writes it (19 fields: the style name always, then the count of font
features and the count of variable axes). The 19-field string is not made up: it is what
`QFont::toString()` of qtbase v6.11.0 returns for that font; `qt-qfont-excerpts.txt` holds the two
functions, copied from Qt's public repository, with their URLs. Qt 6.8.3's `QFont::fromString()`
returns false for more than 17 fields, `Text::fromXml` (`src/core/model/text.cpp:85`) does not look at
what it returns, and the text keeps a default `QFont`. Saving then writes the default font
(`Sans Serif,9,...`) into the file.

Not run here: a QInk built with Qt 6.11 (not installed on the review machine). With one, the check is
`QFont("DejaVu Serif", 24).toString()` in any test, or the `font=` attribute of a text in a file it saves.

## Added by the verifier (v14): Qt 6.11.0 was run

`qt611_fontstring.py` prints `QFont::toString()` and the result of `fromString()` for four strings.
It needs only a Qt 6.11 with Python bindings, not QInk:

    python3 -m venv venv && venv/bin/pip install "PySide6-Essentials==6.11.0"
    QT_QPA_PLATFORM=offscreen venv/bin/python qt611_fontstring.py

Observed with PySide6-Essentials 6.11.0, which carries Qt 6.11.0 (`qt611_fontstring.log`):

    Qt 6.11.0
    toString: DejaVu Serif,24,-1,5,700,1,0,0,0,0,0,0,0,0,0,1,,0,0 | fields: 19
    default : Sans Serif,9,-1,5,400,0,0,0,0,0,0,0,0,0,0,1,,0,0 | fields: 19

That is, character for character, the string the C++ test feeds to Qt 6.8.3. So both halves were
run: Qt 6.11.0 writes it, Qt 6.8.3 refuses it. Qt 6.11.0 reads the 10, 11, 16 and 19 field forms.

Read in Qt's sources (github.com/qt/qtbase, `src/gui/text/qfont.cpp` at each tag):

- `toString()` writes 16 fields, or 17 with a style name, in v6.8.3, v6.8.6-lts-lgpl, v6.9.0,
  v6.9.3, v6.10.0 and v6.10.3; it writes 19 or more in v6.11.0, v6.11.3 and v6.12.1.
- `fromString()` has `count > 17` among its reasons to return false, before it sets anything, in
  v6.8.3, v6.8.6-lts-lgpl, v6.9.0, v6.9.3, v6.10.0 and v6.10.3 (so no later patch release of
  these lines reads the new form); from v6.11.0 the test is `count > 2 && count < 10`.
- Qt 6.11.0's release notes list the change as QTBUG-141412, "QFont::toString() doesn't include
  font features and variable axes".

Note by the verifier (v14): copy `tst_f023_font_string.cpp` into `tests/` before adding the line `qink_add_test(tst_f023_font_string QInkCore)` (the function builds `tests/<name>.cpp`), then configure and build as CLAUDE.md section 2 says. Re-run by the verifier at the reviewed commit with Qt 6.8.3: same output as the log here.
