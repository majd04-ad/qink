# 37. Scrolling that glides and speeds up

- Status: Accepted
- Date: 2026-12-13

## Context

QInk scrolled 1:1 and stopped dead: a finger, the Hand tool and the
touchpad moved the view only while they moved, and each wheel notch
jumped the scroll area's fixed step. Next to Okular and Xournal++, which
the user knows, that felt wrong: "It is accelerated, it is momentous, it
just feels natural." The user scrolls mostly with a finger on the
screen, sometimes with the wheel to get somewhere quickly.

## Decision

**QInk's own glide, not `QScroller`.** QScroller would take the touch
events before QInk's palm rejection sees them, and runs on Qt's own
~60 Hz animation clock. `Glide` (`app/input/glide`) is fed with how far
a drag moved the view and when; it answers whether the lift starts a
glide and how far the glide has moved by any time after it. Time is
given, never read: the view is placed from the time since the lift, so a
glide covers the same distance at any frame rate, and the tests need no
clock.

**How a glide goes, measured against Okular.** The speed is the drag's
over its last 100 ms. No glide if the finger rested 50 ms before
lifting, or below 150 px/s. The glide slows evenly, by 2000 px/s each
second, until it stops: it goes speed² / 4000 pixels, so twice as quick
goes four times as far. A slow drag hardly glides; a quick flick goes
far. The first build slowed exponentially (τ = 325 ms), going in
proportion to speed; measured on the user's screen with the same
synthetic gestures in both programs, Okular glided 40 px after a 400 px/s
drag where QInk slid 135, and 2,226 px after a 3,750 px/s flick where
QInk went about 1,140. Okular's slowdown measured 2000 px/s² across all
speeds.

**Catching and repeated flicks.** A finger landing during a glide stops
it, then drags as any one-finger scroll; that touch never taps or starts
text. A flick the same way within 300 ms of catching adds the speed the
glide still had, so a few flicks get far. The total is capped at
6000 px/s, a glide of 9,000 px; three quick flicks in Okular went
11,000 px.

**Who glides.** One finger (not a palm, not a touch that had two fingers
down, not the ruler), the pen with the Hand tool, and a touchpad whose
events have phases (Wayland, macOS). When the system sends its own glide
(`Qt::ScrollMomentum`, macOS) it moves the view and QInk's is dropped.

**The wheel speeds up.** A whole notch (`angleDelta` a multiple of 120,
no phase, no modifier) moves the scroll area's step (single step × the
system's wheel lines), eased over 100 ms with a cubic ease-out instead of
jumping. A notch within 100 ms of the last one grows the step by half,
up to six times; a pause of 300 ms starts again from one. A notch comes
with pixels on Wayland (KDE: 15 a notch) and is a notch all the same:
the first build required no pixels, and so animated no notch on Wayland,
which only the real display showed. Notches with Shift or Alt, which Qt
gives their own meaning, and wheels turning in parts of a notch stay the
scroll area's: a device that sent a part of a notch counts as such a
wheel for 2 s.

**The touchpad moves as the scroll area moved it**, by its `angleDelta`
× the wheel's step / 120, now on both axes at once rather than the
stronger one only. Its glide starts at `ScrollEnd`.

**What stops a glide or a notch's move:** any touch, the pen pressing (it
then writes as ever) or coming near, a notch, a touchpad scroll, a zoom,
another document, a jump to a page, the scroll bars used, the window
hidden or losing focus, and the document's end on that axis (the other
goes on).

**The clock: Qt's frame clock.** Ticks come from
`QWindow::requestUpdate()`, caught by an event filter on the window's
handle (`app/canvas/frameclock`), so they follow the screen's frames on
Wayland and macOS and stop while the window is hidden. The filter takes
the `UpdateRequest`s it asked for: passed on, Qt's `QWidgetWindow`
repaints the whole window for each. Ticks come at most at the screen's
reported refresh rate (30 to 480 Hz): where Qt's frame clock is a timer
of its own (X11, Windows) the tick of a frame that comes early waits on
a precise timer, until the screen's frame is due. Requested only while
something moves, never in the pen's drawing path.

Set aside:

- `QScroller` fed by QInk's own input: Okular's physics, but its 60 Hz
  clock and overshoot, and a touch would have to stop it from outside.
- Leaving the wheel to the scroll area: it never speeds up.
- A precise timer at the screen's rate as the only clock: it drifts
  against the screen.
- Okular's uncapped build-up of repeated flicks.

## Consequences

- Without phases QInk cannot tell a touchpad's lift from a pause, so on
  Windows and X11 the touchpad does not glide; Windows may send its own.
- A screen that reports too low a refresh rate glides less smoothly.
- QInk reads a little more speed at the lift than Okular for gentle
  flicks, so they glide further than Okular's. The values (in
  `GlideTuning` and `WheelTuning`) are for the user to tune.
- Tests: `tst_input` (glide, wheel acceleration and frame clock alone;
  finger, Hand tool, touchpad and wheel on a real window; catching,
  stopping, ends, the frame clock repainting nothing), and again at
  `QT_SCALE_FACTOR=1.25`.
