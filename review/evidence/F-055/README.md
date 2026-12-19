# F-055: the rect repainted for a pen move is too small

The proof is the test file of F-053, `../F-053/tst_canvasrepaint.cpp` (links `QInkApp`; see that
folder's README for how to add and run it). Two of its functions fail at every display scale:

```
QT_QPA_PLATFORM=offscreen build/bin/tst_canvasrepaint veryThickPenAtHighZoomIsRepaintedWhole strokePartEndedAtThePageEdgeIsRepainted
```

Observed at scale 1 (GCC Debug build, Qt 6.8.3), screen pixels that differ from a full repaint
while the pen is still down, after 120 pen moves:

- `veryThickPenAtHighZoomIsRepaintedWhole` (Very Thick pen 5.67 pt, zoom 10, full pressure):
  2,874 pixels, largest channel difference 255: the outer 5 device pixels of the 71 px wide
  stroke are missing on the screen wherever the stroke's edge reaches past the repainted rect
  (flat cuts at the outside of curves).
- `strokePartEndedAtThePageEdgeIsRepainted` (Medium pen, zoom 1, the pen leaves the page on the
  right and comes back): 2,249 pixels, largest channel difference 160: the part of the stroke that
  ended at the page edge was painted again whole into the page's picture, the screen still shows
  it as it was drawn segment by segment (thinner and lighter).

At 1.25, 1.5, 1.75, 2 and 2.5 both fail too (5,700 / 6,071 / 7,303 / 5,957 / 5,850 and
3,993 / 2,764 / 2,322 / 1,974 / 1,441 pixels). Both are right again after pen-up.
