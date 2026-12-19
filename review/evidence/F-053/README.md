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

## Added by the verifier (v05): compared with the idle picture, and a control without QInk code

The table above compares the small repaints with an `update()` made **while the pen is down**.
That reference goes through the same `State::DRAWING` branch and is itself one pixel off at 1.5,
1.75 and 2.5 when the view is scrolled to an odd position, so most of those pixels are the
reference, not what a writer sees. `tst_repaintvsidle.cpp` compares with the window as it was
before the gesture, on the pixels the gesture does not touch, for the pen and the shape tools,
and has a control (`plainQt`) with no QInk code. Build it the same way
(`qink_add_test(tst_repaintvsidle QInkApp)` plus `cursors.qrc`), then:

```
for s in 1 1.25 1.5 1.75; do
  V05_SX=114 QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=$s build/bin/tst_repaintvsidle
done
```

Observed (GCC Debug, Qt 6.8.3). `qink`: pixels the gesture does not touch that differ from the
idle picture after 120 moves (in brackets: by 96 or more in a channel); the function fails when
the bracket is not 0:

| scale | pen z1.7 | pen z1.0 | pen z1.7, 3 moves a paint | highlighter | line | rectangle | ellipse z1.7 | ellipse z1.0 |
|---|---|---|---|---|---|---|---|---|
| 1    | 114 (0)     | 69 (0)      | 114 (0)       | 0       | 0              | 0              | 0              | 0 |
| 1.25 | 2,100 (658) | 1,454 (471) | 3,043 (1,060) | 1 (0)   | 10,763 (2,178) | 11,070 (2,673) | 8,863 (1,883)  | 0 |
| 1.5  | 1,861 (829) | 121 (0)     | 1,449 (633)   | 64 (30) | 8,576 (4,786)  | 8,576 (4,786)  | 6,294 (3,514)  | 0 |
| 1.75 | 1,778 (749) | 73 (0)      | 2,245 (751)   | 1 (0)   | 12,356 (2,422) | 12,461 (2,530) | 10,007 (1,996) | 0 |

`plainQt` (a 7 x 5 pixel grid picture in a plain widget, scrolled to 114/87; pixels that differ
from the picture painted at once, after 120 small `update(QRect)`):

| scale | whole picture, 1 rect an event | whole, 3 rects an event | cut-out copy (as QInk's pen branch) | whole, top left on a whole device pixel (1 and 3 rects) |
|---|---|---|---|---|
| 1.25 | 0   | 36,943 | 14,599 | 0 |
| 1.5  | 744 | 25,820 | 49,989 | 0 |
| 1.75 | 0   | 54,151 | 54,283 | 0 |
| 2.5  | 0   | 34,874 | 56,464 | 0 |

Note: on the offscreen platform `QScreen::grabWindow` returns the top left 800 x 600 **device**
pixels of the window at any scale (its backing store keeps the window's area in logical units),
so at 1.5 the counts are of the top left 533 x 400 logical pixels.
