# F-060: `Widget`'s event filter calls into the scroll area while the scroll area is being destroyed

`tst_canvasteardown.cpp` is a Qt Test case (links `QInkApp`; add with
`qink_add_test(tst_canvasteardown QInkApp)` and `target_sources(tst_canvasteardown PRIVATE cursors.qrc)`).
Build with Clang and `-fsanitize=address,undefined` (as the review's `build-asan`), then run each
function in a process of its own, because UBSan reports a source line only once per process:

```
export QT_QPA_PLATFORM=offscreen ASAN_OPTIONS=detect_leaks=0 UBSAN_OPTIONS=print_stacktrace=1
build-asan/bin/tst_canvasteardown scrollAreaIsTheWindow
build-asan/bin/tst_canvasteardown scrollAreaIsTheCentralWidget
```

Observed (Clang 18, Qt 6.8.3). Both functions pass. `scrollAreaIsTheWindow`, which owns the
scroll area as the tests' `Canvas` fixture does, prints:

```
src/app/canvas/widget.cpp:1495:34: runtime error: member call on address 0x... which does not point to an object of type 'QAbstractScrollArea'
0x...: note: object is of type 'QWidget'
    #0 Widget::eventFilter(QObject*, QEvent*) src/app/canvas/widget.cpp:1495:34
    #1 QCoreApplicationPrivate::sendThroughObjectEventFilters(QObject*, QEvent*)
    ...
    #7 QApplicationPrivate::setActiveWindow(QWidget*)
    #8 QWidgetPrivate::deactivateWidgetCleanup()
    #9 QWidgetPrivate::hide_sys()
    #10 QWidgetPrivate::hide_helper()
src/app/canvas/widget.cpp:1499:34: runtime error: member call on address 0x... which does not point to an object of type 'QAbstractScrollArea'
src/app/canvas/widget.cpp:1552:39: runtime error: member call on address 0x... which does not point to an object of type 'QAbstractScrollArea'
```

`scrollAreaIsTheCentralWidget`, which owns it as `MainWindow` does (child of a window that is
closed and then destroyed, and also a window destroyed while shown), prints no report.
