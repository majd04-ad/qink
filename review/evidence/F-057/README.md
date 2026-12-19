# F-057: a canvas taller than 16,777,215 px is cut off

`tst_canvaslimits.cpp` is a Qt Test case on a real `Widget` (links `QInkApp`; add with
`qink_add_test(tst_canvaslimits QInkApp)` and `target_sources(tst_canvaslimits PRIVATE cursors.qrc)`
in `tests/CMakeLists.txt`). It also holds the tests of F-058 and F-059.

```
QT_QPA_PLATFORM=offscreen build/bin/tst_canvaslimits lastPageCanBeReached
```

Observed (Qt 6.8.3), 6,000 blank A4 pages at zoom 3.4:

```
the canvas should be 17237990 px high, the widget is 16777215 ; after Last Page the page shown is number 5840 of 6000
FAIL!  : TestCanvasLimits::lastPageCanBeReached() Compared values are not the same
   Actual   (canvas.widget->height()): 16777215
   Expected (wanted)                 : 17237990
```

The last 160 pages cannot be scrolled to at this zoom. For A4 pages the canvas passes the limit
when `pages x (842 x zoom + 10) > 16,777,225`: 19,692 pages at zoom 1, 5,421 pages (the stress
file of ADRs 0039-0041) from zoom 3.67, 1,991 pages at zoom 10.

Verifier (v05): re-run on the optimized build, same result (widget 16,777,215 px, scroll bar ends
at 16,776,631, Last Page shows page 5,840 of 6,000). First page count that is cut, A4 pages:
19,692 at zoom 1; about 8,800 / 6,400 / 4,700 at fit-width in a view 1,340 / 1,850 / 2,500 px
wide (zoom 2.25 / 3.1 / 4.2); 1,991 at zoom 10, the largest zoom the interface gives. F-058 was
re-run at zoom 4 (102 MB, 217 ms) and 5 (160 MB, 338 ms), F-059 at scale 1 zoom 10 and scale 2
zoom 5 (200 MB each); the larger settings follow by arithmetic and were not run.
