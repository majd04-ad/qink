# F-068: the pen cursor chosen is lost when the window is minimized and restored

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_a08a.cpp` is a standalone `Qt6::Test` program on a real `MainWindow` (it links `QInkApp`,
as `tst_commands` does). The test function for this finding is `TestA08a::penCursorChoiceIsKeptWhenTheWindowIsRestored`; it can be
dropped as it is into `tests/tst_commands.cpp` (it needs only `actionNamed`, a few lines, from the
same file). The other functions in the file belong to F-068 to F-071 and to the settings checks
described in `review/areas/08-ui-windows.md`.

## Rerun

Add to `tests/CMakeLists.txt`: `qink_add_test(tst_a08a)` with the file copied to `tests/`
(link it as `tst_commands` is linked: `QInkApp`, `Qt6::Test`), build, then

    QT_QPA_PLATFORM=offscreen build/bin/tst_a08a penCursorChoiceIsKeptWhenTheWindowIsRestored

Run it as an ordinary user: test mode keeps the settings in `~/.qttest`.

## Observed (Qt 6.8.3, Clang 18, ASan+UBSan build, offscreen)

    FAIL!  : TestA08a::penCursorChoiceIsKeptWhenTheWindowIsRestored() Compared values are not the same
       Actual   (canvas->penCursor()): 0
       Expected (Widget::Cursor::DOT): 1
       Loc: [tst_a08a.cpp(81)]

The Dot cursor chosen in Tools > Pen Cursor is the Pencil again after `showMinimized()` and
`showNormal()`: `MainWindow::showEvent` read `cursorIcon` from the settings file again.
