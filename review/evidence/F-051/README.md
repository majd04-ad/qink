# F-051: the word being composed by an input method is not in the text

`tst_f051.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse, key and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f051.cpp` into `tests/` and add `qink_add_test(tst_f051 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f051`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f051` (as a normal user, not root)

## Expected wrong output (observed with the Clang ASan+UBSan build)

`composedTextAtFinish` types "hello " into the text tool's editor, then sends the editor a `QInputMethodEvent` whose
preedit (composing) string is "world", as an on-screen keyboard with word suggestions or a CJK input method does while
a word is being composed, and ends the text with a click on the page. The text on the page is "hello ", not
"hello world". The offscreen platform has no input method, so the test stands in for one: on a real platform Qt asks
the input method to commit the composing text when the editor loses the focus (`QWidget::hide()` /
`QWidget::clearFocus()`), which `TextTool::finish()` reaches only after it has read the text and added the element.

The output observed is in `observed.log`. No sanitizer report belongs to this finding.
