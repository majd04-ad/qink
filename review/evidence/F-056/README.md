# F-056: a pen event costs more the longer the stroke already is

The proof is `../F-054/tst_penpathcost.cpp` (links `QInkApp`; see that folder's README for how to
add and build it, optimized):

```
QT_QPA_PLATFORM=offscreen build-rel/bin/tst_penpathcost penEventCostDoesNotGrowWithTheStroke
```

Observed (GCC 13 RelWithDebInfo, Qt 6.8.3):

```
one stroke of 8000 pen moves: first 800 moves 0.0115 ms each, last 800 moves 0.1078 ms each
FAIL!  : 'r.last < 3 * r.first' returned FALSE.
```

and from `bench` (`../F-054/measured-optimized.txt`), strokes of 2,000 moves: first 200 moves
0.006 ms each, last 200 moves 0.034 ms each, mean 0.021 ms, the same on a blank page and on a page
with 3,000 strokes. The mean of a 2,000-move stroke is the upper figure of ADR 0042's
"0.009-0.022 ms"; the cost is not constant, it is about 0.006 ms + 0.013 ms per 1,000 points.
