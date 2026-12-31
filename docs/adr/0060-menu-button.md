# 60. A button for the menus where the window has no menu bar

- Status: Accepted
- Date: 2026-12-31

## Context

Where Plasma's Global Menu runs, Qt hands it the menu bar and takes it out of
the window. That is one choice for the whole desktop, made when QInk starts: a
Global Menu on one screen takes the menus out of the windows on every screen,
also those that show none. KDE's own applications keep a menu button in the
window for this. In full screen QInk hides its menu bar, and its menus could not
be reached at all.

## Decision

- While the menu bar is not in the window, a button at the end of the top toolbar
  row opens the same menus. There is one rule, with no question about the
  desktop, the system or full screen: Qt says whether the menu bar was handed
  over (`QMenuBar::isNativeMenuBar`), and the menu bar whether it is hidden.
- While the menu bar is in the window there is no button, and nothing changes.
- The button shows `application-menu`, as KDE's applications do.
- It goes away with the toolbars (`T`), so that a page can still have the whole
  screen.
- `MenuButton` is a toolbar of its own that cannot be moved. As the last button
  of the View toolbar it would be the first to go into the overflow of a narrow
  window, such as an upright tablet's.
- It is put at its place each time a window is made, after the layout the user
  left is loaded. A layout kept by an older QInk does not know the button, and Qt
  would leave it in the last row.

## Consequences

- On macOS, where the menu bar is always at the top of the screen, the button is
  there too. It is not needed there; leaving it out would take a rule of its own.
- Whether the desktop takes the menus is known when QInk starts. A Global Menu
  added or removed later counts from the next start.
- Tests hide the menu bar, as Qt does for such a desktop: their display platform
  cannot hand one over.
- A toolbar the user drags behind the button stays there until the next window.
