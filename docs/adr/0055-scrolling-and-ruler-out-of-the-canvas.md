# 55. Scrolling and the ruler out of the canvas

- Status: Accepted
- Date: 2026-12-28

## Context

After ADR 0013 and 0014 the canvas `Widget` was down to its input, its view and
its painting. The features since then went back into it: gliding, eased wheel
notches, touchpad scrolling, the ruler. `widget.cpp` had grown to 2,790 lines
again, and every function in it could reach the state of all the others. Tabs
come next, and each will have a canvas of its own.

## Decision

Two of its jobs that keep to themselves are classes of their own:

- `ViewScroller` scrolls the view by its scroll bars after a finger, the Hand
  tool, a touchpad or the mouse wheel, and lets it glide on. It gets the bars
  and a clock from the canvas, whose zoom steps and taps keep to the same one.
- `RulerController` knows where the ruler lies, the fingers that move and turn
  it, and the edge a stroke is drawn along. It asks the canvas for the page
  positions. `Ruler`, which computes and paints, and `RulerLayer`, which shows
  it over the view, are as they were.

The canvas still says who gets a touch, a wheel or a pen event, and hands it on.
It keeps short functions such as `isGliding()` and `rulerPlace()`, so that the
main window, the ruler's layer and the tests need not know of the two classes.

Not done: splitting `widget.cpp` into several files of the same class. The files
would be smaller, and everything could still reach everything.

## Consequences

- Nothing the user sees changes, nor how long a pen move, a scroll, a ruler move
  or a zoom step takes (measured against the version before, in turn).
- `widget.cpp` has 2,489 lines. Most of what is left to move is pointer input:
  pen, touch, press and hold, and lent tools, which act on each other. It is a
  change of its own.
- The scroller's frame clock is a child of the canvas, and the ruler's layer is
  deleted before the canvas's members are: it paints from them.
