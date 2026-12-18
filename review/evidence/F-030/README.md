# F-030: no recovery copy for a document with a long name

`tst_f030_long_name.cpp` is a `Qt6::Test` case that states what should hold; it fails at the reviewed commit.

A document named with 75 CJK characters (225 bytes) is saved (works) and a `Recovery::Copy` is written for it. Fits `tst_recovery`.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add one line to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f030_long_name QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f030_long_name
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f030_long_name
```

(The test functions can also be pasted into the `tst_*` file named above; the helpers at the top
of the file are those of `tests/tst_commands.cpp` or trivial.)

## Output at 263abef (wrong: `Copy::write` fails ("Could not lock ..."): the names of the copy, its lock and its description are longer than 255 bytes)

Run here against the Clang AddressSanitizer + UBSan build of 263abef (no sanitizer report; the failures are plain test failures).

```
QINFO  : TestF030::longNamedDocumentGetsARecoveryCopy() name of 225 bytes; recovery copy written: false ; its file name would have 259 bytes
FAIL!  : TestF030::longNamedDocumentGetsARecoveryCopy() 'copied' returned FALSE. (no copy of unsaved work can be written for this document)
   Loc: [tst_f030_long_name.cpp(74)]
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 7ms
```

Expected after a fix: the copy is written (its name shortened).
