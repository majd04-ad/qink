# 21. Pen button mapping, and press and hold

- Status: Accepted
- Date: 2026-12-06

## Context

What the pen's buttons did was fixed in the canvas:

- The eraser end lent the Eraser.
- The first side button (Qt's right button) opened the quick menu.
- The second side button (Qt's middle button) lent the Hand.

Pens differ. Some have no eraser end, or one side button, or none: many 2-in-1 laptops come with a
pen that only writes. Such a pen could not reach the quick menu at all. The user also wanted to put
other tools on the buttons, such as the lasso.

## Decision

**The mapping.**

- *Tools › Pen Buttons* has an entry for each of four buttons: the eraser end, the first side
  button, the second side button, and Press and Hold.
- Each entry can lend any tool, open the quick menu, undo, or do nothing.
- There is no dialog.
- Defaults are the old behaviour. Press and Hold opens the quick menu.
- `PenButtons` (`src/app/input/penbuttons.*`) holds the choices and needs no widgets.
- The choices are saved under `penButtons/eraserEnd`, `penButtons/first`, `penButtons/second` and
  `penButtons/pressAndHold`. The values are fixed text, such as `tool:select`, `quickmenu`, `undo`
  or `nothing`, so they do not depend on the order of the tools.
- A value this QInk does not know falls back to the button's default. A settings file written by a
  later QInk, with a tool this one lacks, therefore still works.
- As with pressure (ADR 0018), a choice applies to every open window at once and is saved as soon
  as it is made.
- The tool list moved out of `Widget` into `canvastool.h`, so that `PenButtons` can name tools
  without the canvas.
- The menu shows every entry on every system. An entry for a button a pen lacks simply never fires.
- The mouse's right and middle buttons follow the first and second side buttons.

**A side button picks the tool, and the tip draws with it.**

- A side button that lends a tool, pressed with the pen in the air, only lends it. The cursor and
  the toolbar show the tool, and nothing is drawn.
- The tip touching the page starts that tool's gesture, and the tip lifting ends it. So a lasso
  selects as soon as the tip lifts.
- Letting go of the button gives the chosen tool back, or the pen leaving the screen does. If the
  tip is still down then, the tool stays until the tip lifts.
- Some drivers report the button with the tip already on the page. Such a press still draws at
  once.
- The mouse, which has no tip, still acts at the button press.
- The Hand therefore no longer pans with the pen in the air: hold the button and drag with the tip.

**Press and hold.**

- Holding the pen tip still for 600 ms, within 4 logical pixels of where it landed, does what Press
  and Hold is mapped to.
- It applies only to the pen tip, not the mouse or the eraser end.
- With the writing tools, the pen and the highlighter, it happens as soon as the time is over: a still
  pen would only leave a dot.
- With the other tools, a pause to aim before dragging (a selection, a line, a lasso, the Hand) is part
  of the gesture. There it happens when the pen lifts, if it has not moved away since it landed
  (added on 2026-12-24; until then these tools had no press and hold, and a pen without buttons had to
  go to the toolbar to leave them). Only the quick menu and Undo can happen so: a tool lent as the pen
  lifts would have nothing to draw. An eraser that erased something where it landed was meant to, as was
  a tap that closes a polygon: no hold then.
- The gesture is cancelled (`CanvasTool::cancel`). The pen draws the region its stroke painted
  again from the document, and the highlighter clears its overlay. So no dot is left, on the page
  or on the screen.
- A zoom during the hold puts the stroke into the document and stops the hold.
- The timer is started at the press. The pen's moves only compare one distance while it runs, so
  writing is no slower.

**Gestures end when the pen leaves.** A side button held as the pen goes out of reach never reports
its release. Its gesture went on, and every pinch step afterwards drew the pages sharp, until QInk
stopped responding. `PenProximity` now signals the pen leaving, and the canvas ends a gesture the
pen started. A mouse gesture goes on.

**Found while trying it: a smooth pinch close up.** Every zoom step drew the selection's picture
again, at twice the zoom and as large as its page, even for a selection let go long before. A pinch
at zoom 8 took 12 ms a step. The picture is now drawn when the zoom settles, and only for a
selection shown; a pinch step takes about 2.3 ms.

Set aside:

- **Press and hold after the time for every tool:** it threw away a pause before a drag.
- **Firing on lift instead of after the time, with every tool:** you learn only on lifting, and holding
  and then dragging with a lent tool is lost. So the writing tools do not.
- **Lent tools working in the air from the button press,** as the Hand did: a lasso was drawn in the
  air, and the tip's touch was ignored.
- **A dialog for the mapping:** a submenu is enough.

## Consequences

- No change to the `.qink` format; four new keys in the settings file.
- On a driver that reports a side button in the air and then no tip press, the tip would not draw
  with the lent tool. Wayland sends a tip press, as the user's log showed.
- The quick menu opened by a hold appears while the tip is still down. How the tip's release then
  reaches the menu depends on the compositor; the tests send it straight to the canvas.
- `tst_settings` checks the mapping's text, its defaults, unknown values and saving.
- `tst_input` checks:
  - each choice on each button, and the mouse following the side buttons;
  - the lent tool on the toolbar and the cursor;
  - press and hold with the pen and the highlighter, on lifting with every other tool, and no hold
    with the mouse, or when it is set to Nothing;
  - holding and then dragging a selection;
  - a zoom during a hold;
  - side buttons in the air, letting go of one while drawing, and the pen leaving;
  - the menu and that its choices are kept;
  - a pinch leaving the selection's picture alone until the zoom settles.
