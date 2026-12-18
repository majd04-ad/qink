# F-034: one Undo takes back every move, turn and resize of a selection

`tst_f034_merged_gestures.cpp` is a `Qt6::Test` case (core only, no window; it fits `tests/tst_editor.cpp`
as it is). It selects a stroke and pushes what the select tool pushes for three separate gestures:
a drag (two pen moves), a turn, a resize (`selecttool.cpp:194`, `:272`, `:375`; nothing else is
pushed between gestures). It expects three undo steps, and one Undo to take back the resize only.

Wrong at 263abef: the three gestures are **one** undo step, and one Undo puts the stroke back where
it was before the first drag.

## Rerun from a clean checkout of 263abef

Copy `tst_f034_merged_gestures.cpp` into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f034_merged_gestures QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target tst_f034_merged_gestures
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f034_merged_gestures
```

Run it as an ordinary user, not as root.

## Output at 263abef

```
PASS   : TestF034::initTestCase()
QINFO  : TestF034::separateGesturesAreSeparateUndoSteps() undo steps for the three gestures: 1
QINFO  : TestF034::separateGesturesAreSeparateUndoSteps() after one Undo the stroke starts at QPointF(100,100) - (300,100) is moved and turned, (100,100) is where it began
FAIL!  : TestF034::separateGesturesAreSeparateUndoSteps() Compared values are not the same
   Actual   (first())          : QPointF(100,100)
   Expected (QPointF(300, 100)): QPointF(300,100)
   Loc: [tests/tst_f034_merged_gestures.cpp(77)]
PASS   : TestF034::cleanupTestCase()
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 2ms
```
