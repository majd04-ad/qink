# 64. Tabs move between windows

- Status: Accepted
- Date: 2027-01-01

## Context

Documents open in tabs (ADR 0063) stayed in the window they were opened in. To
see two of them side by side, one had to be closed and opened again in another
window, which lost its undo steps.

On Wayland a program knows neither where its windows are nor where the pointer
is outside them, so a tab cannot follow the pointer from window to window as the
drawings of the side panel do within one (ADR 0029).

## Decision

- The canvas and the session of a document go to the other window as they are,
  with the undo steps, the zoom, the place, the selection, and a save or a
  recovery copy under way. The other way, a new canvas there that is given the
  document, would have to carry each of these over and wait for the saves.
  `DocumentTabs::moveTab()` does it; the window left disconnects from both, and
  the other connects to them as to new ones.
- The tool, the pen and its buttons stay with the window, as between tabs.
- A tab pulled off the bar is dragged by `QDrag`, the system's drag and drop,
  which works across windows everywhere. Dropped anywhere on another window of
  this QInk it goes there: on the bar where it is dropped, elsewhere after the
  tab shown. Dropped on its own window it stays. `TabMover` does this.
- Dropped where nothing takes it, it gets a window of its own.
- File > Move Tab to New Window and Move Tab to Window do the same, and so does
  a tab's own menu. A window with one document has no bar to drag from.
- A new document without anything in it makes room for the tab, as for a file
  that is opened. A window whose last tab went closes, asking nothing.
- No tab moves while either window reads a file.

## Consequences

- Qt does not tell a drag given up with Esc from one dropped outside: the tab
  then gets a window of its own too, and can be dragged back.
- Where the system starts no drag for a pen, a tab pulled off with it gets a
  window of its own at once; the menus move it to another.
- A QInk started separately is another program: its windows take no tab.
- The tests replace the run of the drag; the system's part is tried by hand.
