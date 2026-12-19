# F-063: a lasso round a full page stops the window when the pen is lifted

`tst_f063.cpp` is a `Qt6::Test` program that drives a real `Widget` (in a `QScrollArea`, as
`tests/tst_commands.cpp` does) with synthetic tablet events on the offscreen platform. It puts 500,
2,000 and 4,000 strokes of 40 points each on a page, draws a lasso of 800 points round the page,
drags the selection by 200 pen moves and lets it go, and times each part with `QElapsedTimer`.

## Rerun from a clean checkout of 263abef932ac753fbeb21389aef1dc2c8160c7e4

1. Copy `tst_f063.cpp` into `tests/` and add `qink_add_test(tst_f063 QInkApp)` to `tests/CMakeLists.txt`
   (as `tst_input` is added; the test links `QInkApp`, which brings `QInkCore`).
2. `cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build-rel --target tst_f063`
   (or `-DCMAKE_BUILD_TYPE=Debug` in a folder of its own for the Debug numbers)
3. `QT_QPA_PLATFORM=offscreen ./build-rel/bin/tst_f063` (as a normal user, not root)

## Expected wrong output

The test fails where lifting the pen takes more than 100 ms or a pen move of the drag more than
1 ms. Observed on a 4-core machine that other work was sharing, so the times are on the high side;
what matters is that they grow with the ink selected:

| strokes | build | one search of the page | pen-up | pen move of the drag | letting go |
|--------:|-------|-----------------------:|-------:|---------------------:|-----------:|
|     500 | GCC RelWithDebInfo |  45 ms |  119 ms | 0.135 ms |  34 ms |
|   2,000 | GCC RelWithDebInfo | 186 ms |  510 ms | 0.877 ms | 141 ms |
|   4,000 | GCC RelWithDebInfo | 391 ms |  941 ms | 1.507 ms | 255 ms |
|     500 | GCC Debug          | 235 ms |  527 ms | 0.331 ms |  84 ms |
|   2,000 | GCC Debug          | 975 ms | 2209 ms | 2.471 ms | 334 ms |
|   4,000 | GCC Debug          | 2097 ms | 5071 ms | 4.367 ms | 527 ms |

A pen move of the lasso itself costs 0.001 ms (0.010 ms in Debug) whatever is on the page: that part
is as it should be.

`observed-optimized.log` is the RelWithDebInfo run, `observed.log` the Debug run. No sanitizer was
used and none is needed.
