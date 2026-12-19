# F-026: a `docversion` that is missing or not a whole number is read as 0

`tst_f026_docversion.cpp` is a `Qt6::Test` case that links `QInkCore`
(`qink_add_test(tst_f026_docversion QInkCore)` in `tests/CMakeLists.txt`), run on the offscreen platform:

    QT_QPA_PLATFORM=offscreen build/bin/tst_f026_docversion

The same page with a 12 point text, under six root elements. Observed at the reviewed commit
(`tst_f026_docversion.log`):

    docversion="7"       size 12   newer: false   PASS
    docversion="8"       size 12   newer: true    PASS
    docversion=" 8 "     size 12   newer: true    PASS
    docversion="7.1"     size 16   newer: false   FAIL  (the text's size changed and nothing says so)
    docversion="8-beta"  size 16   newer: false   FAIL
    (no docversion)      size 16   newer: false   FAIL

16 is 12 x 96/72: the file was taken for one older than docversion 3 (`document.cpp:450`).

Note by the verifier (v14): copy `tst_f026_docversion.cpp` into `tests/` before adding the line `qink_add_test(tst_f026_docversion QInkCore)` (the function builds `tests/<name>.cpp`), then configure and build as CLAUDE.md section 2 says. Re-run by the verifier at the reviewed commit with Qt 6.8.3: same output as the log here.
