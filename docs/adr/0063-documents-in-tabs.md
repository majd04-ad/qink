# 63. Documents in tabs

- Status: Accepted; tabs move between windows since ADR 0064
- Date: 2027-01-01

## Context

A window held one document. Working with several, such as the notes of a
lecture beside its script, took as many windows, and opening a file replaced
the document in the window after asking whether to save it.

The canvas, `Widget`, is made for one document: it holds the pages, the zoom,
the undo stack, the selection and the pictures drawn of them. So is
`DocumentSession`, with the file and the recovery copy. The window, the side
panel and the actions show one canvas.

## Decision

- Each open document has a canvas and a session of its own. `DocumentTabs`
  holds them as the window's central widget, under a `QTabBar` that is hidden
  while there is one document, and opens, closes and switches them. The other
  way, one canvas that takes another document's state at each switch, would
  have to carry over the undo stack, a selection, the ruler, the place in the
  view and a save under way, and lose one that is forgotten.
- `MainWindow` connects to every canvas and session once, as it is made, and
  follows only the one shown. Undo and Redo go by a `QUndoGroup`. The side
  panel has one list of pages, which is pointed at the canvas shown.
- A canvas out of sight rests: it lets go of the pictures of its pages, its
  selection and its PDFs, up to tens of megabytes each, and draws those in view anew
  when it is shown. Its document stays in memory.
- The tool, the pen, its buttons and snapping to the grid are the window's: the
  canvas shown takes them over from the one before, without changing what is
  selected in it. The ruler lies on a page and stays with its document.
- A new tab opens at the zoom of the one shown before, not fitted to the width:
  the same pen would draw lines of another width on the screen there, which
  looked like a fault. A page wider than the view has to be fitted by hand. The
  only document of a window is fitted as before.
- New File, Open File and Import open a tab, and so ask nothing about the
  document before. A new document without anything in it is replaced. A file
  that cannot be opened leaves no tab: its tab is added once it has its
  document. A file that is open already is shown where it is, in any window; the one
  shown is read again, after asking about its changes.
- The system's keys to close (Ctrl+W) close a tab, and the window with the last
  one. Close Window is Ctrl+Shift+W.
- Closing a window or QInk asks about each document with changes, showing it,
  and discards nothing until all have an answer.
- Files given at the start of QInk or opened from the system, and documents
  restored after a crash, come in windows of their own as before.

## Consequences

- Each document has its own recovery copy, written as its tab is left.
- Showing a tab draws its pages in view: 12 to 15 ms until it is painted, with
  300 strokes a page in a view of 2560 × 1440 (Release build), about as long as
  after a zoom (11 to 13 ms).
- PDFs are drawn anew for a tab shown again; until then the page shows without.
- Each canvas has its own threads for drawing, which wait while it rests.
- What a document out of sight has to tell, such as a save that failed, waits
  for the pen in the tab shown.
- Tabs could not be moved to another window; since ADR 0064 they can.
