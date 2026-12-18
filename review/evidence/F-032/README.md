# F-032: Export to Xournal++ changes text and see-through colours and reports no loss

`tst_f032_xopp_silent.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

A see-through stroke (alpha 40) and an underlined, demi-bold, half see-through text are exported with `saveXopp` and imported again. Fits `tst_xopp`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f032_xopp_silent QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f032_xopp_silent
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f032_xopp_silent
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: no loss is reported, yet the stroke's alpha is 0x7f, the text is opaque, bold and not underlined)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF032::exportTellsWhatItChanges() losses told on export: 0
QINFO  : TestF032::exportTellsWhatItChanges() stroke colour "#28ff0000" -> "#7fff0000"
QINFO  : TestF032::exportTellsWhatItChanges() text colour "#800000ff" -> "#ff0000ff" underline true -> false weight QFont::DemiBold -> QFont::Bold
FAIL!  : TestF032::exportTellsWhatItChanges() 'same || !told.empty()' returned FALSE. (the export changed how the document looks and reported no loss)
   Loc: [tst_f032_xopp_silent.cpp(92)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 69ms
```

Expected after a fix: either the values survive or `XoppLosses` names the change so that the user is told.
