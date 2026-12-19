# F-052: a text of only spaces and line breaks becomes an element

`tst_f052.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic mouse, key and tablet events on the offscreen platform.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f052.cpp` into `tests/` and add `qink_add_test(tst_f052 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f052`
3. `QT_QPA_PLATFORM=offscreen ./build/bin/tst_f052` (as a normal user, not root)

## Expected wrong output (observed with the Clang ASan+UBSan build)

`whitespaceText` types two spaces and Return, then switches to the pen: the page has one text element "  \\n" whose
box is 0 wide, and one undo step. (The second `finishEditing()` adds nothing more: the text is committed once.)

The output observed is in `observed.log`. No sanitizer report belongs to this finding.
