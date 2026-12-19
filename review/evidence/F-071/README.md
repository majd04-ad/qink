# F-071: file names in message boxes are rendered as rich text

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_a08a.cpp` is a standalone `Qt6::Test` program on a real `MainWindow` (it links `QInkApp`,
as `tst_commands` does). The test function for this finding is `TestA08a::fileNameInAMessageIsPlainText`; it can be
dropped as it is into `tests/tst_commands.cpp` (it needs only `actionNamed`, a few lines, from the
same file). The other functions in the file belong to F-068 to F-071 and to the settings checks
described in `review/areas/08-ui-windows.md`.

## Rerun

Add to `tests/CMakeLists.txt`: `qink_add_test(tst_a08a)` with the file copied to `tests/`
(link it as `tst_commands` is linked: `QInkApp`, `Qt6::Test`), build, then

    QT_QPA_PLATFORM=offscreen build/bin/tst_a08a fileNameInAMessageIsPlainText

Run it as an ordinary user: test mode keeps the settings in `~/.qttest`.

## Observed (Qt 6.8.3, Clang 18, ASan+UBSan build, offscreen)

    QINFO  : TestA08a::fileNameInAMessageIsPlainText() text of the box: Could not export /no-such-folder/<b>notes <img src=x>.pdf.
    /no-such-folder/<b>notes <img src=x>.pdf could not be written: No such file or directory
    FAIL!  : TestA08a::fileNameInAMessageIsPlainText() 'format == Qt::PlainText || !Qt::mightBeRichText(text)' returned FALSE. (a file name is shown as rich text)
       Loc: [tst_a08a.cpp(156)]

The box keeps `QMessageBox`'s default `Qt::AutoText`, and `Qt::mightBeRichText()` is true for the
text because the file name holds `<b>`: the label renders it as HTML (the rest of the name bold,
`<img src=x>` taken as a picture to load, the line break before the reason gone).
