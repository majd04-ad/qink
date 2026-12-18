# F-021: many small pictures in a `.qink` decode to gigabytes of pixels

`tst_f021_pixel_bomb.cpp` is a `Qt6::Test` case (core only); its header comment says what it shows.
It builds a `.qink` with four one-colour pictures of 7900 x 7900 pixels, opens it, and adds up the
pixels the document then holds.

## Rerun from a clean checkout of 263abef

Copy the file into `tests/` and add to `tests/CMakeLists.txt`:

```cmake
qink_add_test(tst_f021_pixel_bomb QInkCore)
```

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f021_pixel_bomb
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f021_pixel_bomb
```

Needs about 1.5 GB of memory and 10 to 30 seconds.

## Output at 263abef (wrong)

```
QINFO  : TestF021::aSmallFileDecodesToFewPixels() file: 8925 bytes; pixels held after opening: 952 MiB
FAIL!  : TestF021::aSmallFileDecodesToFewPixels() 'pixels < qint64(512) * 1024 * 1024' returned FALSE. (a file of a few KB was opened into more than 512 MiB of pixels, without a question)
Totals: 2 passed, 1 failed, 0 skipped, 0 blacklisted, 11077ms
```

The sum grows by 238 MiB a picture; an archive may have 10,000 entries. The test stops at four so
that rerunning it is safe. Expected after a fix: the file is refused or asked about, as a
document past the size limits is (the 512 MiB in the test is the reviewer's stand-in for that rule).
