# F-035: a text opened and closed unchanged moves to the top, adds an undo step and marks the document changed

`tst_f035_text_reopened.cpp` is a `Qt6::Test` case on a real canvas (`Widget` in a `QScrollArea`, as
`tests/tst_commands.cpp` does; the test function fits there as it is). It writes a text, draws a
stroke over it, marks the document saved, then taps the text with the text tool and taps beside it,
typing nothing.

Wrong at 263abef: the text is now above the stroke (order `ST` instead of `TS`), there is one more
undo step ("Edit text"), and the document counts as changed.

## Rerun from a clean checkout of 263abef

Copy `tst_f035_text_reopened.cpp` into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f035_text_reopened QInkApp)
target_sources(tst_f035_text_reopened PRIVATE cursors.qrc)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target tst_f035_text_reopened
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f035_text_reopened
```

Run it as an ordinary user, not as root. A sanitizer build also prints the known `widget.cpp:1495` report of `Widget::eventFilter`, which is not this finding.

## Output at 263abef

```
PASS   : TestF035::initTestCase()
QINFO  : TestF035::openingATextAndClosingItChangesNothing() order "ST" undo steps 2 -> 3 changed true
FAIL!  : TestF035::openingATextAndClosingItChangesNothing() Compared values are not the same
   Actual   (order())             : "ST"
   Expected (QStringLiteral("TS")): "TS"
   Loc: [tests/tst_f035_text_reopened.cpp(81)]
PASS   : TestF035::cleanupTestCase()
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 42ms
```
