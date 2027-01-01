# 56. The document's file work and the actions out of the main window

- Status: Accepted; the side panel and the status bar have left the window too, with
  ADR 0059; Undo and Redo follow the tab shown since ADR 0063
- Date: 2026-12-28

## Context

`MainWindow` did everything around the canvas: it made each action, menu and
toolbar, opened, saved, imported and exported the document, kept its recovery
copy, and showed the state of all of it. `mainwindow.cpp` had 2,997 lines. Tabs
come next: a window will have several documents, but one set of actions.

## Decision

Two classes of their own take what does not have to be the window's:

- `DocumentSession` has the file work of the document on one canvas: opening,
  saving, importing, exporting and restoring it, its recovery copy, and what is
  asked and told about them. It knows the canvas, and the window as a plain
  `QWidget`: the parent of its message boxes, which it closes if that was asked
  while a file was read. The window hears of changes by its signals.
- `WindowActions` makes the actions, menus and toolbars, and shows in them what
  the canvas and the window are set to. It asks the window for the canvas each
  time an action is chosen and keeps no pointer to it, so that the canvas can be
  another one later. Undo and Redo are the exception: their text and enabled
  state come from the undo stack of the canvas they were made with.

The window keeps what concerns several windows (which of them shows a file,
opening others, offering recovery at the start, quitting), the side panel, the
status bar and the view. It connects the canvas's signals in one function,
`connectCanvas()`; the session and the list of pages connect to the canvas they
are made for by themselves. The window keeps short functions such as
`saveFile()` and `toolAction()`, so that the quick menu, `TabletApplication` and
the tests need not know of the two classes.

## Consequences

- Nothing the user sees changes: texts, shortcuts, the order of the actions and
  the names by which the toolbars' places are kept are as they were.
- `mainwindow.cpp` has about 1,200 lines, and each of the two classes about
  1,100.
- The session is a child of the window and outlives the canvas. A window that
  goes without being closed has its unsaved work written to the recovery copy as
  its canvas is hidden, which needs the session still there.
- The session is made after the window's own connections to the canvas, so that
  on a change the window shows it before a message box can open.
- The actions stay children of the window: while a file is read, a shortcut is
  held back by finding the window among its action's parents.
- With several canvases in a window, Undo and Redo, the list of pages, where
  selections are dropped and the closing of the window by the session still have
  to be taken from the one canvas of today.
