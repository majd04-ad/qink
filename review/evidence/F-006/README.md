# F-006: a page takes any size a file gives it

Two `Qt6::Test` cases.

## 1. `tst_f006_page_size_core.cpp` (core only)

Opens a one-page `.qink`, `.xoj` and `.xopp` whose page height is `inf`, `1e300`, `1e999` or
`300000`, and checks that the page QInk holds afterwards is of a usable size.

Copy into `tests/`, add `qink_add_test(tst_f006_page_size_core QInkCore)` to
`tests/CMakeLists.txt`, then:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug && cmake --build build --target tst_f006_page_size_core
QT_QPA_PLATFORM=offscreen ./build/bin/tst_f006_page_size_core
```

Output at 263abef (wrong: all 10 rows fail; the first two lines appear only in a build with
`-fsanitize=undefined`, here Clang 18):

```
/home/user/qink/src/core/model/page.cpp:105:29: runtime error: inf is outside the range of representable values of type 'int'
SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior /home/user/qink/src/core/model/page.cpp:105:29
QINFO  : TestF006Core::pageSizeFromAFileIsUsable(qink inf) page of 595 x inf points; pixelHeight(1, 1) = -2147483648
FAIL!  : TestF006Core::pageSizeFromAFileIsUsable(qink inf) 'first.height() <= SanePoints' returned FALSE. (the file's page height was taken as it is)
QINFO  : TestF006Core::pageSizeFromAFileIsUsable(qink 1e300) page of 595 x 1e+300 points; pixelHeight(1, 1) = -2147483648
QINFO  : TestF006Core::pageSizeFromAFileIsUsable(qink 300000) page of 595 x 300000 points; pixelHeight(1, 1) = 300000
QINFO  : TestF006Core::pageSizeFromAFileIsUsable(xoj inf) page of 595 x inf points; pixelHeight(1, 1) = -2147483648
QINFO  : TestF006Core::pageSizeFromAFileIsUsable(xopp 1e300) page of 595 x 1e+300 points; pixelHeight(1, 1) = -2147483648
QINFO  : TestF006Core::pageSizeFromAFileIsUsable(xopp 300000) page of 595 x 300000 points; pixelHeight(1, 1) = 300000
Totals: 2 passed, 10 failed, 0 skipped, 0 blacklisted, 49ms
```

(`SanePoints` in the test is 14400 points, 200 inches: the reviewer's choice of a bound, not the
project's. Change it to whatever bound the fix takes.)

## 2. `tst_f006_page_size_app.cpp` (a real `MainWindow`, offscreen)

Opens a 188-byte `.qink` and a 677-byte PDF whose one page is 595 x 60000 points, and measures the
most memory the process held while the window showed it (Linux only: `VmHWM`).

Copy into `tests/`, add `qink_add_test(tst_f006_page_size_app QInkApp qink_pdffixtures)` and
`target_sources(tst_f006_page_size_app PRIVATE cursors.qrc)`, then:

```bash
cmake --build build --target tst_f006_page_size_app
( ulimit -v 6000000; QT_QPA_PLATFORM=offscreen ./build/bin/tst_f006_page_size_app )
```

Output at 263abef (wrong: both rows fail; plain GCC Debug build, window of 1200 x 900):

```
QINFO  : TestF006App::aSmallFileNeedsLittleMemory(tall page in a .qink) file of 188 bytes; opened: true zoom: 1.98992 canvas: QSize(1184, 119395)
QINFO  : TestF006App::aSmallFileNeedsLittleMemory(tall page in a .qink) peak memory before: 27 MiB, after: 1123 MiB
FAIL!  : TestF006App::aSmallFileNeedsLittleMemory(tall page in a .qink) 'after - before < 512' returned FALSE. (a file of a few hundred bytes made the window take more than 512 MiB)
QINFO  : TestF006App::aSmallFileNeedsLittleMemory(tall page in a PDF) file of 677 bytes; opened: true zoom: 1.98992 canvas: QSize(1184, 119395)
QINFO  : TestF006App::aSmallFileNeedsLittleMemory(tall page in a PDF) peak memory before: 45 MiB, after: 1210 MiB
FAIL!  : TestF006App::aSmallFileNeedsLittleMemory(tall page in a PDF) 'after - before < 512' returned FALSE. (a file of a few hundred bytes made the window take more than 512 MiB)
Totals: 2 passed, 2 failed, 0 skipped, 0 blacklisted, 3709ms
```

The memory grows with the page's height. The reviewer measured the same `.qink` with
`height="300000"` in a scratch program: `loadFile` returned true after 2990 ms, canvas
1184 x 596975, **peak RSS 5436 MB**. The test uses 60000 so that rerunning it is safe.

### The dotted page (ends the program: run it only with a memory cap)

```bash
( ulimit -v 5000000; F006_RUN_DOTTED=1 QT_QPA_PLATFORM=offscreen ./build/bin/tst_f006_page_size_app )
```

adds a row that opens a 200-byte `.qink` whose page is 60000 x 60000 points of dotted paper with
dots 1 point apart. `PageBackground` lists every dot (3.6e9 points of 16 bytes) before it draws.
Observed by the reviewer with this page in the scratch program, under `ulimit -v 5000000`:

```
terminate called after throwing an instance of 'std::bad_alloc'
  what():  std::bad_alloc
```

exit status 134 (SIGABRT) after about 10 s, peak RSS 2372 MB. Without the cap the list grows
until the machine has no memory left: do not run it that way.
