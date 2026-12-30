# 59. The side panel and the status bar out of the main window

- Status: Accepted
- Date: 2026-12-31

## Context

ADR 0056 left the side panel and the status bar with the main window, and
`mainwindow.cpp` with about 1,200 lines. The side panel was the largest part
that is about one subject: its two tabs and their menus, drawings dragged out of
it and selections into it.

## Decision

Two classes of their own:

- `PanelController` sets up the side panel, opens the menus of its pages and
  drawings, and takes the drags between it and the canvas. Page Settings goes
  with it: the menu of a page opens it for that page, Page › Page Settings… for
  the one in view. It knows the canvas, the saved drawings and the window as a
  plain `QMainWindow`, which the panel is docked in.
- `StatusDisplay` has the status bar's parts and the words in them. It knows
  neither the canvas nor the session: the window says when something changed, and
  to what.

`PanelController` is not `SidePanel` made larger. That class is the dock and its
tabs, and would have had to know the canvas and the saved drawings.

`PanelController` connects to the canvas in a function of its own, which the
window calls among its own connections, so that all are told in the order they
were. `StatusDisplay` is a member of the window, not a child: its labels go
before the canvas does, and hear nothing of a window that is half gone.

The window keeps `pageSettings()` and `saveToSidePanel()` as short functions, for
the actions and the tests, and still keeps which tab of the panel was open with
its own state.

## Consequences

- Nothing the user sees changes, and window layouts kept by an older QInk still
  load. Tests hold what none did before: the order of the status bar's parts,
  how large the picture of what is dragged is and that it follows the pen, and
  menus whose page or drawing is gone by the time they are used.
- `mainwindow.cpp` has about 900 lines.
- With several canvases in a window, the panel has to be told which is shown, as
  ADR 0056 says of the list of pages.
