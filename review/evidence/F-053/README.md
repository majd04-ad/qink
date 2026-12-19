# F-053: at fractional display scales the small repaints under the pen do not show what a full repaint shows

`tst_canvasrepaint.cpp` is a Qt Test case on a real `Widget` in a `QScrollArea` (it links
`QInkApp`). It reads the window back from the offscreen platform's backing store
(`QScreen::grabWindow`), so it sees the repaints the window really got.

Build from a clean checkout of 263abef: copy the file to `tests/`, add it to
`tests/CMakeLists.txt` as the other canvas tests are added:
`qink_add_test(tst_canvasrepaint QInkApp)` and, as for `tst_commands`, `target_sources(tst_canvasrepaint PRIVATE cursors.qrc)`), build, then run on the offscreen platform:

```
for s in 1 1.25 1.5 1.75 2 2.5; do
  QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=$s build/bin/tst_canvasrepaint penRepaintsShowWhatAFullRepaintShows
done
```

Observed (GCC Debug build, Qt 6.8.3): screen pixels (of an 800 x 600 window, in device pixels)
that differ from a full repaint after a 120-move pen stroke, pen still down:

| QT_SCALE_FACTOR | differing pixels | test |
|---|---|---|
| 1    | 0      | pass |
| 1.25 | 5,439  | FAIL |
| 1.5  | 61,378 | FAIL |
| 1.75 | 66,216 | FAIL |
| 2    | 0      | pass |
| 2.5  | 74,773 | FAIL |

The largest channel difference is 252 to 255: whole pixels of the thin strokes already on the page
are in another place inside the repainted rects than outside them. After pen-up (full repaint)
the screen is right again. The other two test functions in the file belong to F-055.
