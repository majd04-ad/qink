# F-069: after a restart with hidden toolbars, show Toolbar is checked and the first T does nothing

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_a08a.cpp` is a standalone `Qt6::Test` program on a real `MainWindow` (it links `QInkApp`,
as `tst_commands` does). The test function for this finding is `TestA08a::toolbarActionFollowsTheRestoredToolbars`; it can be
dropped as it is into `tests/tst_commands.cpp` (it needs only `actionNamed`, a few lines, from the
same file). The other functions in the file belong to F-068 to F-071 and to the settings checks
described in `review/areas/08-ui-windows.md`.

## Rerun

Add to `tests/CMakeLists.txt`: `qink_add_test(tst_a08a)` with the file copied to `tests/`
(link it as `tst_commands` is linked: `QInkApp`, `Qt6::Test`), build, then

    QT_QPA_PLATFORM=offscreen build/bin/tst_a08a toolbarActionFollowsTheRestoredToolbars

Run it as an ordinary user: test mode keeps the settings in `~/.qttest`.

## Observed (Qt 6.8.3, Clang 18, ASan+UBSan build, offscreen)

    QINFO  : TestA08a::toolbarActionFollowsTheRestoredToolbars() checked while hidden: true visible after one press: false after two: true
    FAIL!  : TestA08a::toolbarActionFollowsTheRestoredToolbars() '!checkedWhileHidden' returned FALSE. (View > show Toolbar is checked although the toolbars are hidden)
       Loc: [tst_a08a.cpp(113)]

The second window restores the toolbars hidden (`restoreState`), yet View > show Toolbar is
checked; the first trigger (the T key) only unchecks it, the second shows the toolbars.
