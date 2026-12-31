# 20. Zoom gestures, and no touch while the pen is near

- Status: Accepted; the zoom has left the canvas for `ViewZoom` with ADR 0061, where `setZoom()` is `set()` and
  `settleZoom()` is `settle()`
- Date: 2026-12-06

## Context

QInk zoomed only with keys and menus. One finger scrolled the canvas, and two
fingers scrolled it through Qt's pan gesture on the scroll area. The user
asked to zoom with two fingers, as on a phone, and the mouse wheel and the
touchpad were to zoom too.

The zoom groundwork was already there:

- `Widget::setZoom(zoom, anchor, preview)` keeps the page point under the
  anchor in place.
- A preview stretches the page buffers already drawn.
- `settleZoom()` draws them sharp, 150 ms after the last step or as soon as a
  gesture ends.

A hand writing with the pen rests on the screen, and one finger scrolled even
then.

## Decision

The gestures:

- **Two fingers on the touchscreen** zoom around the point between them and
  move the page with it. The zoom is the distance between the fingers now,
  divided by the distance when the pinch began, times the zoom then. Each move
  puts the page point that was between the fingers when the pinch began back
  between them. So nothing a move rounds off adds up over a long, slow pinch.
- **One finger** scrolls. The part of a pixel the view cannot move by is kept
  for the next move, so a slow finger moves the view all the way.
- **A third finger** stops the pinch while it is down. When it lifts, the two
  fingers left pinch again from where they are.
- **Ctrl and the mouse wheel** zoom one step (`ZoomStep`) per notch around
  the pointer. Smaller turns, from a fine wheel or a touchpad, are part of a
  step. The zoom uses the wheel's values as the system sends them. With
  natural scrolling the system has already turned them round
  (`QWheelEvent::inverted()`), so the zoom turns with the scroll on every
  system.
- **A touchpad pinch** (`QNativeGestureEvent`, where the system sends one)
  zooms around where it is.
- While fingers move, the pages are stretched. They are drawn sharp as soon
  as the fingers lift, and at the zoom limits a pinch stops zooming.

All of these work in the grey margins beside the pages too. Touch belongs to
the scroll area's viewport, not to the canvas. The canvas watches the
viewport's touch, wheel and gesture events through an event filter and
handles them in one place (`Widget::viewEvent`). The canvas no longer accepts
touch itself, and Qt's pan gesture is turned off, so two fingers move the page
once, not twice.

QInk keeps the last screen position of each finger (`PointerInput`). Qt's own
last position lagged one event behind when a finger lifted, and the view moved
again.

**Touch near the pen (the user's choice).** While the pen is near the screen
or on it, touch does nothing:

- A touch that begins then is ignored until its fingers lift, even if the pen
  goes away first.
- A touch already under way stops when the pen comes near, and stays stopped
  until its fingers lift.
- A finger that joins an ignored touch is ignored with it.

This makes a palm unable to scroll or zoom while you write.

Set aside:

- Keeping Qt's pan gesture for two-finger scrolling beside a pinch of QInk's
  own: the page moved twice, and pan and zoom were not one movement.
- Telling a palm from a finger by the size of the touch. The user chose the
  simpler rule, no touch near the pen, before trying sizes on the screen. The
  canvas logs each touch's size in debug builds, should sizes be needed later.
- Adding up each move's zoom and scroll: rounding moved the page from under
  slow fingers.

## Consequences

- No change to the `.qink` format.
- With the pen hovering, the other hand cannot scroll either. That is the
  rule's price.
- If the system loses the pen's leave event, touch stays off until the pen
  comes near again and leaves. The mouse has had the same rule already.
- Whether a touchpad pinch reaches QInk depends on the desktop and the
  system. Where none arrives, Ctrl and the wheel still zoom.
- `tst_input` checks:
  - pinching in and out;
  - the page point staying between the fingers, also when the pinch is slow;
  - the zoom limits;
  - a third finger;
  - drawing sharp when the fingers lift;
  - one finger scrolling after a pinch;
  - one and two fingers scrolling exactly as far as they move, also slowly;
  - Ctrl and the wheel, also with natural scrolling;
  - the touchpad pinch;
  - all of it beside the pages;
  - touch ignored while the pen is near or down, stopping when the pen comes,
    and staying ignored for a finger that joins.
