# 22. The on-screen keyboard, and text by a finger's tap

- Status: Accepted; taps are in `TouchGestures` with ADR 0057
- Date: 2026-12-07

## Context

On a touch screen without a hardware keyboard, text could not be written:
the text tool opened its editor (a `QPlainTextEdit` on the canvas), but the
system's on-screen keyboard did not come up when the editor was opened with
the pen. Fingers could not open text at all: since ADR 0020 one finger
scrolls and two zoom, and touch never reaches the tools.

What brings up an on-screen keyboard is the system's call, and the test
platform has none, so the first step was a try on the user's screen
(Plasma with plasma-keyboard).

## Decision

**The keyboard follows the editor.** The text tool asks Qt's input method for
the keyboard (`QGuiApplication::inputMethod()->show()`) when its editor
opens, for new text or existing text, and lets it go (`hide()`) when editing
ends.

On the user's screen that brought the keyboard up every time but one: the
first time after QInk's window became the active one (at start, or when focus
came back from another window). The pen's tap opened the editor before the
window had the keyboard focus, and the request was lost. So the text tool
asks again when the focus window changes
(`QGuiApplication::focusWindowChanged`) while its editor is shown and has the
focus. With that, the keyboard comes up the first time too.

**A finger's tap writes text, with the Text tool chosen.** A tap is one
finger, down and up within 500 ms, moving less than 8 logical pixels
(`PointerInput::touchTap`). It does what a pen's tap does: the canvas feeds
it to the same pointer handling as a press and a lift
(`Widget::tapText`), so it starts text, opens text it lands on, or ends the
text being written. With any other tool a tap does nothing, and touch still
never draws.

- A tap is ruled out by a second finger, whether Qt sends it in the same
  touch or as a touch of its own; by a cancelled touch; and by a move of 8
  pixels or more.
- A tap that scrolled the view a little opens the text where the finger
  lifted, on the scrolled page.
- ADR 0020's rule holds: a touch begun while the pen is near, or going on when
  it comes, is no tap, even if the pen leaves before the finger lifts.

**A finger or the pen inside the text being written is the editor's.** It
moves the cursor or selects, as in any text field, and does not end the text.
For the pen, the canvas leaves its tablet events unaccepted so that Qt turns
them into the click the editor takes; for a finger, the canvas lets the touch
go to the editor. A tap outside the text ends it, as before.

Set aside:

- Opening text by a finger's tap with any tool: a palm resting while you write
  with the pen away would leave text boxes everywhere. Only the Text tool's
  tap does.
- Ending the text and starting new text with the same tap: the pen ends it
  only, and the finger does as the pen does. The next tap starts new text.

## Consequences

- No change to the `.qink` format.
- Whether a keyboard comes up, and how it makes room, is the system's: on
  Plasma, plasma-keyboard does. On systems without an on-screen keyboard, or
  with one that comes up by itself, the calls do nothing harmful.
- A palm that touches and lifts quickly, with the pen away and the Text tool
  chosen, opens text, as the rule of ADR 0020 allows. The next tap ends it.
- When the Text tool is lent by a pen button (ADR 0021), finger taps do not
  write text: they follow the tool chosen.
- `tst_input` checks:
  - the editor takes the keyboard focus and input-method text;
  - a finger's tap starting text, opening text, ending it, and taps in turn;
  - no text with other tools, from a drag, or from a touch begun near the pen;
  - a tap that scrolled, a pinch lifted one finger at a time, and a second
    finger arriving as a touch of its own;
  - the pen and a finger inside the text moving its cursor.
