# F-020: dropping a file that cannot be decoded adds an empty picture

`tst_f020_drop_undecodable.cpp` is a `Qt6::Test` case; its header comment says what it shows.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f020_drop_undecodable QInkApp)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f020_drop_undecodable
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f020_drop_undecodable
```

## Output at 263abef (wrong)

```
QINFO  : TestF020::aFileThatIsNoPictureAddsNothing() undo steps: 1 "Drop image"
QINFO  : TestF020::aFileThatIsNoPictureAddsNothing() selection holds 1 element(s), bounds QRectF(176.402,176.402 10x10)
QINFO  : TestF020::aFileThatIsNoPictureAddsNothing() elements on the page: 0 (before: 0 )
FAIL!  : TestF020::aFileThatIsNoPictureAddsNothing() Compared values are not the same
   Actual   (canvas->editor().undoStack().count()): 1
   Expected (0)                                   : 0
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 64ms
```

(`tst_commands` also has `target_sources(... PRIVATE cursors.qrc)`; add the same line for this test.) Expected after a fix: no undo step, no selection, and a message that the file could not be read as a picture.
