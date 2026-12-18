# F-036: redoing a cut writes QInk's clipboard again

`tst_f036_cut_redo_clipboard.cpp` is a `Qt6::Test` case (core only; it fits `tests/tst_editor.cpp`).
It cuts a selection, undoes the cut, puts something else on the clipboard object (as Copy in another
window or in the Saved list does, through `Widget::copyElements`), and redoes the cut.

Wrong at 263abef: after the redo the clipboard holds the cut elements again, not what was copied last.
In the application the system clipboard is not written by the redo (`Widget::cut` does that, once),
so QInk's own Paste and other programs then paste different things (`Widget::paste`,
`widget.cpp:2253`: QInk pastes its own copy while it owns the system clipboard).

## Rerun from a clean checkout of 263abef

Copy `tst_f036_cut_redo_clipboard.cpp` into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f036_cut_redo_clipboard QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build --target tst_f036_cut_redo_clipboard
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f036_cut_redo_clipboard
```

Run it as an ordinary user, not as root.

## Output at 263abef

```
PASS   : TestF036::initTestCase()
QINFO  : TestF036::redoOfACutLeavesTheClipboardAlone() elements on the clipboard after redoing the cut: 1 (2 were copied last)
FAIL!  : TestF036::redoOfACutLeavesTheClipboardAlone() Compared values are not the same
   Actual   (clipboard.elements().size()): 1
   Expected (size_t(2))                  : 2
   Loc: [tests/tst_f036_cut_redo_clipboard.cpp(67)]
PASS   : TestF036::cleanupTestCase()
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 4ms
```
