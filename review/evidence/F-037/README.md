# F-037: `Page::operator=` empties a page assigned to itself

`tst_f037_page_self_assignment.cpp` is a `Qt6::Test` case (core only; it fits `tests/tst_model.cpp`).
It assigns a `Page`, and a `Selection` (which is a `Page`), to itself.

Wrong at 263abef: both are empty afterwards.

## Rerun from a clean checkout of 263abef

Copy `tst_f037_page_self_assignment.cpp` into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f037_page_self_assignment QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target tst_f037_page_self_assignment
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f037_page_self_assignment
```

Run it as an ordinary user, not as root.

## Output at 263abef

```
PASS   : TestF037::initTestCase()
FAIL!  : TestF037::pageAssignedToItselfKeepsItsElements() Compared values are not the same
   Actual   (page.elements().size()): 0
   Expected (size_t(2))             : 2
   Loc: [tests/tst_f037_page_self_assignment.cpp(46)]
FAIL!  : TestF037::selectionAssignedToItselfKeepsItsElements() Compared values are not the same
   Actual   (selection.elements().size()): 0
   Expected (size_t(1))                  : 1
   Loc: [tests/tst_f037_page_self_assignment.cpp(56)]
PASS   : TestF037::cleanupTestCase()
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 1ms
```
