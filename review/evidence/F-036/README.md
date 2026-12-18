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

## The same on real canvases, with Paste (added by the verifier)

`tst_f036_paste_after_redo.cpp` (two functions that fit `tests/tst_commands.cpp`):

```cmake
qink_add_test(tst_f036_paste_after_redo QInkApp)
target_sources(tst_f036_paste_after_redo PRIVATE cursors.qrc)
```

1. `redoOfACutLeavesBothClipboardsAlike`: one `Widget`; Cut, `Widget::undo()`, a kept drawing of two
   strokes copied as the Saved list's Copy does (`Widget::copyElements`, no undo step),
   `Widget::redo()`. QInk's own clipboard (`Widget::clipboard()`) then holds the cut stroke, the
   system clipboard still the two copied ones. Which of the two `Widget::paste()` takes depends on
   `QClipboard::ownsClipboard()` (`widget.cpp:2253`): its own on a real desktop, where QInk owns the
   system clipboard after copying; the offscreen platform of the tests never reports ownership, so
   there Paste happens to take the right one. The test therefore compares the two clipboards.
2. `redoOfACutBringsNothingBackAfterAPageWasCopied`: two `Widget`s (two windows of one process share
   `Widget::clipboard()`); Cut and Undo in the first, `copyPage(0)` in the second (which empties
   QInk's clipboard: "the clipboard holds a page now, not elements to paste"), Redo in the first,
   then `Widget::paste()` there. Wrong at 263abef, also on the offscreen platform: Paste pastes the
   cut stroke again (one new undo step, a selection shown) although a page was copied last.

Output at 263abef (plain GCC build, offscreen):

```
QINFO  : TestF036Paste::redoOfACutLeavesBothClipboardsAlike() after the redo: QInk's own clipboard holds 1 element(s), the system clipboard 2 - this platform says QInk owns the system clipboard: false
FAIL!  : TestF036Paste::redoOfACutLeavesBothClipboardsAlike() Compared values are not the same
   Actual   (Widget::clipboard().elements().size()): 1
   Expected (elementsOnSystemClipboard())          : 2
QINFO  : TestF036Paste::redoOfACutBringsNothingBackAfterAPageWasCopied() after Copy Page and the redo: QInk's own clipboard holds 1 element(s); Paste added 1 undo step(s), selection shown: true
FAIL!  : TestF036Paste::redoOfACutBringsNothingBackAfterAPageWasCopied() 'Widget::clipboard().empty()' returned FALSE. ()
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 36ms
```
