# F-016: a picture past the image reader's limit is saved into a file that cannot be opened

`tst_f016_big_picture.cpp` is a `Qt6::Test` case; its header comment says what it shows.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f016_big_picture QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f016_big_picture
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f016_big_picture
```

## Output at 263abef (wrong)

```
QINFO  : TestF016::aDocumentWithALargePictureOpensAgain() saved: 217187 bytes
QWARN  : TestF016::aDocumentWithALargePictureOpensAgain() qt.gui.imageio: QImageIOHandler: Rejecting image as it exceeds the current allocation limit of 256 megabytes
FAIL!  : TestF016::aDocumentWithALargePictureOpensAgain() 'reopened.loadQInk(name)' returned FALSE. (QInk refuses to open the .qink file it has just saved)
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 2331ms
```

Expected after a fix: the test passes (the file opens, with its picture). The test needs about 600 MB of memory. The function can be pasted into `tests/tst_fileformat.cpp` as it is.
