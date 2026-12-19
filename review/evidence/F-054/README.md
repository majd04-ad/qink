# F-054: each repaint while the pen is down costs O(pages^2)

`tst_penpathcost.cpp` is a Qt Test case on a real `Widget` (links `QInkApp`; add with
`qink_add_test(tst_penpathcost QInkApp)` and `target_sources(tst_penpathcost PRIVATE cursors.qrc)`
in `tests/CMakeLists.txt`). It sends synthetic `QTabletEvent`s and measures the GUI thread's CPU
time for each pen move and for the repaint that follows it. Build optimized, to compare with the
figures of ADR 0042:

```
cmake -B build-rel -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo && cmake --build build-rel
QT_QPA_PLATFORM=offscreen build-rel/bin/tst_penpathcost repaintWhileDrawingDoesNotGrowWithThePageCount
QT_QPA_PLATFORM=offscreen build-rel/bin/tst_penpathcost bench      # the whole table, about 25 s
```

Observed (GCC 13 RelWithDebInfo, Qt 6.8.3, 4 cores, blank A4 pages, zoom 1, 800 x 600 window):

```
1 page(s): 0.0076 ms for the repaint after a pen move (200 repaints of 41 px on average)
3000 page(s): 19.1789 ms for the repaint after a pen move (200 repaints of 41 px on average)
FAIL!  : 'perRepaint[1] < 20 * perRepaint[0]' returned FALSE.
```

and from `bench` (`measured-optimized.txt`, column "with repaint" minus "mean"):

| pages | pen event alone | pen event + its repaint |
|---|---|---|
| 1     | 0.006-0.035 ms | 0.026 ms |
| 300   | 0.008-0.036 ms | 0.19 ms |
| 3,000 | 0.027-0.046 ms | 19.5 ms |
| 5,421 | 0.042-0.048 ms | 62.7 ms |

The repainted area is the same 41 px in every row. 10 times the pages cost 100 times the repaint.

## Re-measured by the verifier (v05), with rows for 100, 500, 1,000 and 2,000 pages

Four rows were added to `bench_data()` in `tst_penpathcost.cpp`. Same optimized build, same
machine, another run (`tst_penpathcost bench`, "with repaint" = pen event + the repaint after it):

| pages | pen event + its repaint |
|---|---|
| 1     | 0.026 ms |
| 100   | 0.032 ms |
| 300   | 0.185 ms |
| 500   | 0.55 ms |
| 1,000 | 2.2 ms |
| 2,000 | 8.6 ms |
| 3,000 | 19.6-19.8 ms |
| 5,421 | 65.6 ms |

`repaintWhileDrawingDoesNotGrowWithThePageCount`: 0.0076 ms with 1 page, 20.36 ms with 3,000, FAIL.
`penEventCostDoesNotGrowWithTheStroke` (F-056): first 800 moves 0.0135 ms each, last 800 moves
0.1091 ms each, FAIL.
