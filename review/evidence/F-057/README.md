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
