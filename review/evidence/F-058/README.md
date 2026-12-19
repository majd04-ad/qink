# F-058: the selection's picture is 2 x zoom whatever the display scale, and has no size limit

The proof is `../F-057/tst_canvaslimits.cpp` (links `QInkApp`; see that folder's README), functions
`selectionPictureIsBounded` and `selectionPictureFollowsTheDisplayScale`:

```
QT_QPA_PLATFORM=offscreen build-rel/bin/tst_canvaslimits selectionPictureIsBounded
for s in 1 2 2.5; do QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=$s build-rel/bin/tst_canvaslimits selectionPictureFollowsTheDisplayScale; done
```

Observed (GCC 13 RelWithDebInfo, Qt 6.8.3):

```
Select All of 10 short strokes at zoom 10: selection picture QSize(10696, 15015) = 642 MB, 1378.85 ms of the GUI thread
FAIL!  : 'picture.sizeInBytes() <= qsizetype(256) * 1024 * 1024' returned FALSE.

display scale 1 : the selection's picture has 3.99948 pixels a point, the screen 2      FAIL
display scale 2 : the selection's picture has 3.99948 pixels a point, the screen 4      pass
display scale 2.5 : the selection's picture has 3.99948 pixels a point, the screen 5    FAIL
```

At zoom 4 the same Select All makes a picture of 4278 x 6006 (102 MB) in 218 ms, beside a page
picture of 32 MB.
