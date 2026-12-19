# F-025: more than 9,998 pictures: the file is saved and cannot be opened

`tst_f025_entry_limit.cpp` is a `Qt6::Test` case that links `QInkCore`
(`qink_add_test(tst_f025_entry_limit QInkCore)` in `tests/CMakeLists.txt`), run on the offscreen platform:

    QT_QPA_PLATFORM=offscreen build/bin/tst_f025_entry_limit

It makes a document of 100 pages with 9,998 and then 9,999 different 2x2 pictures (3.7 MB as a file),
saves it with `Document::saveQInk` and opens it with `Document::loadQInk`. Observed at the reviewed
commit (`tst_f025_entry_limit.log`):

    QINFO  : TstF025::whatIsSavedCanBeOpened(9,998 pictures) 9998 pictures: saved true 3685593 bytes
    PASS   : TstF025::whatIsSavedCanBeOpened(9,998 pictures)
    QINFO  : TstF025::whatIsSavedCanBeOpened(9,999 pictures) 9999 pictures: saved true 3685964 bytes
    QWARN  : TstF025::whatIsSavedCanBeOpened(9,999 pictures) qink.document: A ZIP archive with more than 10000 entries is not read
    FAIL!  : TstF025::whatIsSavedCanBeOpened(9,999 pictures) 'opened.loadQInk(file)' returned FALSE. (QInk saved this file and cannot open it)

The refusal is QInk's own check (`src/core/formats/container.cpp:149`), as the log line says; with 9,998
pictures (10,000 entries) the same kind of file opens. The test
takes about 1.5 s; the file is not kept here (3.7 MB), the test makes it.

Note by the verifier (v14): copy `tst_f025_entry_limit.cpp` into `tests/` before adding the line `qink_add_test(tst_f025_entry_limit QInkCore)` (the function builds `tests/<name>.cpp`), then configure and build as CLAUDE.md section 2 says. Re-run by the verifier at the reviewed commit with Qt 6.8.3: same output as the log here.
