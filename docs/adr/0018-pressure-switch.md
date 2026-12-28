# 18. A switch for pen pressure

- Status: Accepted; the pressure is worked out in `PenGestures` with ADR 0057
- Date: 2026-12-06

## Context

The pen's pressure always set the width of what it drew: the canvas
(`Widget::handlePointer`) maps a tablet's pressure, 0 to 1, into a width
factor of 0 to 1.25. The user asked for a switch that turns pressure off, so
that new strokes have the full width of the pen chosen, and that can be
flipped with the pen in hand.

## Decision

- The canvas has a pressure setting (`Widget::setPressureEnabled`, on by
  default). Off, every tablet point gets a pressure of 1, the mouse's: the
  pen's own width. That is less than the 1.25 that pressing hard gives with
  pressure on, so a line drawn without pressure is as wide as one drawn with
  the mouse.
- The setting is applied to each point as it comes in. Strokes already drawn
  keep their widths, and are saved as they were drawn; a stroke under way
  takes the new setting from its next point.
- It is one choice for the application: switching it in one window switches
  it in every open window. It is saved (`"pressure"` in the settings file) as
  soon as it is switched, not when a window closes, so that another window
  closing later cannot undo it. A window takes the saved choice once, when it
  is made, not each time it is shown.
- It is offered as a checkable *Pressure* action (Breeze's `draw-brush`
  icon, whose strokes vary in width), in three places: on the toolbar after
  the pen widths, in *Tools › Pen Width*, and in the quick menu, so that it
  can be switched with the pen. It has no keyboard shortcut.
- The quick menu is now placed by its Pen button under the pen, not by its
  middle. The Pressure button's extra row had moved the Pen button 18 pixels
  off the pen.

Set aside: a choice for each window, as the first version had. Switching
pressure in one window left the others drawing as before, which was more
surprising than useful.

## Consequences

- No change to the `.qink` format: a stroke drawn without pressure has a
  pressure of 1 at each point, as a mouse stroke always had. Xournal++ export
  writes it with one width, as it does a mouse stroke.
- The eraser and the shapes, which never used pressure, are unchanged.
- The toolbar has one more button. Everything else is in menus.
- `tst_input` checks the switch on the canvas, the action, the quick menu
  button, that it applies to every window, that it is remembered and outlives
  another window closing, and that showing a window again keeps it.
