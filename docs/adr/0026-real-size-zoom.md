# 26. Real-size zoom

- Status: Accepted
- Date: 2026-12-07

## Context

The canvas zoom is logical pixels per point, and the status bar showed it as
the percentage: at 100% a page was 96/72 of a point per pixel off its paper,
about three quarters of its real size on a usual screen. The user asked why
100% was not real size.

## Decision

**100% is the paper at its real size** on the screen the window is on. The
raw zoom, its steps, fit width and height, strokes and files are unchanged;
only what the percentage means, and a way to reach 100%, are new.

**From the screen's report, with a calibration** (`RealSize`, in
`src/app/canvas/realsize.{h,cpp}`):

- Real size = pixels per inch × calibration / 72.
- Pixels per inch: `QScreen::physicalDotsPerInch()`, logical pixels per
  physical inch on every platform (points on macOS). Not finite or outside
  50–500, it is the usual 96.
- The calibration is a factor, 1 by default, kept in the settings group
  `realSizeCalibration` under the monitor's key: maker, model, then serial
  number or, where there is none (Wayland), the port. A value from the file
  is kept within 0.5–2.

**View › Calibrate Real Size…** shows a 10 cm line, with a tick at each
centimetre, and a slider (a step is 0.1 mm) to match it to a ruler held
against the screen:

- It calibrates the screen the dialog is on, and switches to another screen's
  line and calibration when moved there.
- From half to twice the report, as far as the line fits on the screen.
- Restore Defaults goes back to the report; Cancel keeps nothing.
- OK updates the zoom shown in every window.

**View › Real Size** (Ctrl+0) zooms to 100%. No icon. Where real size lies
above the largest zoom (on a very dense screen), the limit rises to it.

**The zoom shown follows the screen.** Moved to another screen, or its
resolution or scale changed, the page keeps its size on the screen and the
percentage changes. Each window keeps its real size, worked out again only
then and after a calibration, not at each scroll step.

**A window shown again keeps its zoom.** Only a new window fits the page's
width, not one restored from minimized.

Set aside:

- Changing the raw zoom to real size: every zoom in the code, its limits and
  the tests would change for no gain to the user.
- The report alone: often a few per cent off, and some systems report
  nothing.
- A calibration for all screens: monitors differ.
- An icon for Real Size: one more bundled Breeze icon.

## Consequences

- The percentage of a zoom changes: at 96 pixels per inch, the old 100% shows
  as 75%. The largest zoom is still ten times the raw zoom.
- A screen reporting a wrong size more than twice off cannot be fully
  corrected.
- Two monitors of one model without serial numbers are told apart by their
  ports.
- Tests (`tst_input`): the report's fallback, keys, the calibration kept,
  reset and clamped, Real Size at 100%, the zoom shown following the screen
  and its density, the dialog (line length, OK, Cancel, Restore Defaults,
  its own screen), every window after a calibration, the zoom kept when shown
  again, no settings read when scrolling, and the raised limit.
