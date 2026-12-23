# 7. Application library, with undo command tests on a real Widget

- Status: Accepted; the names changed with ADR 0008 (`QInkApp`), the folders
  with ADR 0013
- Date: 2026-12-04

## Context

The undo commands (`commands.cpp`) work directly on a `Widget`: its
document, current selection, state, page buffers and repaints. To test them
without the GUI, they would first have to be rewritten against the document
model, a large change to code that had no tests. The application sources
compiled straight into the `MrWriter` executable, so tests could not use them.

## Decision

- Build everything in the application except `main.cpp` and the resources as
  the `MrWriterApp` static library. The `MrWriter` executable links it, so the
  application is made of the same code as before.
- Test the undo commands unchanged, through a real `Widget` inside a
  `QScrollArea`, set up and given a document the way `MainWindow` does it. The
  tests push commands onto the widget's own undo stack and compare the
  document before and after undo and redo.
- `Widget` refers to the clipboard of the running `TabletApplication`, so the
  command tests create one in their own `main()` instead of using
  `QTEST_MAIN`. `QStandardPaths` test mode keeps `QSettings` away from the
  user's configuration.
- The tests bundle only the cursor images `Widget` loads (`tests/cursors.qrc`),
  not the application's whole resource file.

## Consequences

- The undo commands are covered, and a later refactor of them away from
  `Widget` can be checked against these tests.
- The tests depend on `Widget` internals that are public today
  (`m_currentDocument`, `m_currentSelection`, `m_pageBuffer`, `m_undoStack`).
- Input handling (mouse, tablet pressure and tilt) is still untested.
