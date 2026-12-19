# F-070: a document whose name holds [*] shows a wrong window title

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_a08a.cpp` is a standalone `Qt6::Test` program on a real `MainWindow` (it links `QInkApp`,
as `tst_commands` does). The test function for this finding is `TestA08a::titleShowsAFileNameWithThePlaceholder`; it can be
dropped as it is into `tests/tst_commands.cpp` (it needs only `actionNamed`, a few lines, from the
same file). The other functions in the file belong to F-068 to F-071 and to the settings checks
described in `review/areas/08-ui-windows.md`.

## Rerun

Add to `tests/CMakeLists.txt`: `qink_add_test(tst_a08a)` with the file copied to `tests/`
(link it as `tst_commands` is linked: `QInkApp`, `Qt6::Test`), build, then

    QT_QPA_PLATFORM=offscreen build/bin/tst_a08a titleShowsAFileNameWithThePlaceholder

Run it as an ordinary user: test mode keeps the settings in `~/.qttest`.

## Observed (Qt 6.8.3, Clang 18, ASan+UBSan build, offscreen)

    QINFO  : TestA08a::titleShowsAFileNameWithThePlaceholder() title set: "QInk - a[*]b[*]" title shown: "QInk - ab[*]"
    FAIL!  : TestA08a::titleShowsAFileNameWithThePlaceholder() 'window.windowHandle()->title().contains(QStringLiteral("a[*]b"))' returned FALSE. (QInk - ab[*])
       Loc: [tst_a08a.cpp(128)]

The document saved as `a[*]b.qink` shows the title `QInk - ab[*]`: the name is wrong and a
literal `[*]` stands in the title bar of a saved document.
