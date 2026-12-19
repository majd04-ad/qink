# F-059: the picture of a visible page has no size limit

The proof is `../F-057/tst_canvaslimits.cpp` (links `QInkApp`; see that folder's README), function
`visiblePagePictureIsBounded`. It needs about 1.3 GB of memory at `QT_SCALE_FACTOR=2.5`.

```
for s in 1 2 2.5; do QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=$s build-rel/bin/tst_canvaslimits visiblePagePictureIsBounded; done
```

Observed (Qt 6.8.3), one blank A4 page at zoom 10 (the largest zoom of the zoom actions):

```
display scale 1 , A4 page at zoom 10: page picture QSize(5950, 8420) = 200 MB; most memory held by the process so far: 227 MB
display scale 2 , A4 page at zoom 10: page picture QSize(11900, 16840) = 801 MB; most memory held by the process so far: 810 MB      FAIL
display scale 2.5 , A4 page at zoom 10: page picture QSize(14875, 21050) = 1252 MB; most memory held by the process so far: 1248 MB  FAIL
```

The test draws on the GUI thread (`PageDrawQueue::setThreaded(false)`) and the page is blank, so
this is the page's picture alone: with threads a worker holds an image of the same size while it
draws, and the highlighter and shape tools add an overlay of the same size (from reading
`pagerenderer.cpp` and `tooloverlay.cpp`, not measured).
