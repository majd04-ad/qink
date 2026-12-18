# F-017: pictures are decoded by any image plugin installed

`tst_f017_picture_formats.cpp` is a `Qt6::Test` case; its header comment says what it shows.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f017_picture_formats QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f017_picture_formats
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f017_picture_formats
```

## Output at 263abef (wrong)

```
QINFO  : TestF017::onlyPngAndJpegAreDecoded(PNG) decoded: true
PASS   : TestF017::onlyPngAndJpegAreDecoded(PNG)
QINFO  : TestF017::onlyPngAndJpegAreDecoded(JPG) decoded: true
PASS   : TestF017::onlyPngAndJpegAreDecoded(JPG)
QINFO  : TestF017::onlyPngAndJpegAreDecoded(BMP) decoded: true
FAIL!  : TestF017::onlyPngAndJpegAreDecoded(BMP) Compared values are not the same
   Actual   (decoded): 1
   Expected (wanted) : 0
QINFO  : TestF017::onlyPngAndJpegAreDecoded(PPM) decoded: true
FAIL!  : TestF017::onlyPngAndJpegAreDecoded(PPM) Compared values are not the same
   Actual   (decoded): 1
   Expected (wanted) : 0
QINFO  : TestF017::onlyPngAndJpegAreDecoded(XPM) decoded: true
FAIL!  : TestF017::onlyPngAndJpegAreDecoded(XPM) Compared values are not the same
   Actual   (decoded): 1
   Expected (wanted) : 0
QINFO  : TestF017::onlyPngAndJpegAreDecoded(SVG) decoded: true
FAIL!  : TestF017::onlyPngAndJpegAreDecoded(SVG) Compared values are not the same
   Actual   (decoded): 1
   Expected (wanted) : 0
Totals: 4 passed, 4 failed, 0 skipped, 0 blacklisted, 13ms
```

Expected after a fix: PNG and JPG decoded, every other row not (the file refused, or opened without that picture, as the project decides). The SVG row is a plain blue rectangle; it runs only where Qt has its SVG image plugin, as QInk's own dependencies (Qt6::Svg) bring it. The function pair can be pasted into `tests/tst_fileformat.cpp`.
