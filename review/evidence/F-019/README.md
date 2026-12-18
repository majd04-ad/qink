# F-019: the clipboard has no size limit

`tst_f019_clipboard_limit.cpp` is a `Qt6::Test` case; its header comment says what it shows.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f019_clipboard_limit QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f019_clipboard_limit
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f019_clipboard_limit
```

## Output at 263abef (wrong)

```
QINFO  : TestF019::theClipboardStaysWithinTheLimit() clipboard XML of 12390 bytes, limit 1024 bytes: read = true
FAIL!  : TestF019::theClipboardStaysWithinTheLimit() '!read' returned FALSE. (the clipboard was read past the limit)
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 8ms
```

Expected after a fix: the test passes (`Clipboard::elements` and `Clipboard::page` refuse XML past `SizeLimit::askAbove()`), or ADR 0036 is corrected to say that the clipboard is not limited.
