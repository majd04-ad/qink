# F-048: Export Xournal++ draws a squeezed, turned picture with far more pixels than it has

Reviewed commit 263abef932ac753fbeb21389aef1dc2c8160c7e4.

`tst_f048_xopp_export_pixels.cpp` is a `Qt6::Test` case that links `QInkCore` only. It puts one
picture of 100 x 100 pixels on a page, shown `stretch` times as wide and `1/stretch` as high and
turned, exports the document with `QInkDoc::saveXopp`, imports the `.xopp` again and counts the
pixels of the picture that was written.

## Run it

From a clean checkout, add to `tests/CMakeLists.txt`

    qink_add_test(tst_f048_xopp_export_pixels QInkCore)

copy the file into `tests/`, then

    cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f048_xopp_export_pixels
    QT_QPA_PLATFORM=offscreen build/bin/tst_f048_xopp_export_pixels

(run as an ordinary user). No sanitizer is needed.

## Expected wrong output (`observed.log`, ASan build, 2026-12-19)

    picture of 10000 pixels exported as QSize(715, 715)   = 511225 pixels,  51 times   (100:1 strip, turned 45)
    picture of 10000 pixels exported as QSize(2831, 2831) = 8014561 pixels, 801 times  (1600:1 strip, turned 45)
    picture of 10000 pixels exported as QSize(3985, 352)  = 1402720 pixels, 140 times  (1600:1 strip, turned 5)
    Totals: 4 passed, 3 failed

The two rows that pass (not squeezed, and 4:1) show what is reasonable: a turned picture needs its
box, two to three times its own pixels.

## Larger cases (not run here: they take the machine's memory)

The size is `box of the shown picture, in points` x `1 / sqrt(|determinant|)` each way, so the
pixel count is `box area / |determinant|`:

- a phone photo of 4000 x 3000 pixels shown as a strip of 400 x 10 points, turned 45 degrees:
  15,880 x 15,880 pixels, 252 megapixels, 1.0 GB as ARGB32, before it is encoded as PNG and base64;
- from a file, `matrix` is free: a picture of 100 x 100 pixels with the test's matrix at stretch
  300 and 45 degrees (`matrix="212.132 212.132 0 -0.00235702 0.00235702 0 300 300 1"`) asks for
  21,214 x 21,214 pixels, 1.8 GB; at stretch 1000 for 70,711 x 70,711 pixels, 20 GB, which
  `QImage` either refuses (then the picture is written with no data and is missing from the
  export, with no word) or is given and cannot fill.

## The same lines with a matrix that flattens the picture (the fuzzer's case)

`fuzz_roundtrip_qink` reported these lines first, seven times, as UBSan
`-nan (or inf) is outside the range of representable values of type 'int'` in `drawingOf`
(`xopp.cpp:691`, through `qCeil`): a picture whose `matrix` in the file has determinant 0, `nan`
or `inf`. `flat_matrix.qink` (231 bytes, written by hand: one 2 x 2 picture with
`matrix="1 1 0 1 1 0 10 10 1"`) is the smallest such file; the fuzzer's own inputs were 2 to 3 KB
and the same case.

`tst_f048_flat_matrix.cpp` opens it and exports it. Add
`qink_add_test(tst_f048_flat_matrix QInkCore)` to `tests/CMakeLists.txt`, copy both files into
`tests/` (the test finds `flat_matrix.qink` beside its source), build with
`-DCMAKE_CXX_FLAGS=-fsanitize=address,undefined -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address,undefined`
(Clang), run `QT_QPA_PLATFORM=offscreen build/bin/tst_f048_flat_matrix`.

Expected wrong output (`observed-flat.log`):

    <Qt>/include/qt6/QtCore/qmath.h:39:16: runtime error: inf is outside the range of representable values of type 'int'
    QWARN  : ... QPainter::begin: Paint device returned engine == 0, type: 3
    FAIL!  : TstF048Flat::exportingAFlattenedPicture() ... (the picture is not in the exported file, and the export reported no loss)

Without a sanitizer the test fails the same way, without the first line. Such a picture shows
nothing on the page either, so what is lost here is little; the point is the conversion, and
that the export does not notice an image it could not make.
