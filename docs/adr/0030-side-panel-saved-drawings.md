# 30. Side panel: saved drawings

- Status: Accepted; the drawings are kept as `.qink` containers since ADR 0031
- Date: 2026-12-07

## Context

Some drawings are drawn again and again: a coordinate graph, a formula, a
signature. The user wants them kept once and dropped onto any page as
ordinary ink, in every document and window, after restarts. QInk is often
started once per file from a file manager, so several QInk processes run
at once and must agree on what is kept. Copying between QInk processes
gave only a picture until now.

## Decision

**Kept as one file per drawing** (`SnippetStore`,
`src/app/panels/snippetstore.{h,cpp}`): a gzipped one-page `.qink`
document in `AppDataLocation/snippets/`, its elements moved to the top
left. Each can be opened as a document too. Names are a 15-digit
millisecond time and 8 random hex digits, so they sort oldest to newest;
the time is later than every name in the folder, so the order holds when
the clock has not moved on (Windows' moves every 15 ms or so) or was set
back.
Files are written whole (`writeGzipFile`, through `QSaveFile`) and never
changed, only added or removed, so a reload keeps the drawings it read and
does not read again a file found not to be a drawing. Every process
watches the folder (`QFileSystemWatcher`; the folder is made at start so
it is watched before the first drawing), and all windows of a process
share one store, so a drawing kept or deleted anywhere shows everywhere.
Damaged or foreign files are skipped.

**The Saved tab** (`SavedList`): a grid of thumbnails, newest first, each
drawn to fit its cell (a small drawing at most twice its size) on the base
colour, not drawn while the canvas is busy. Its menu (right-click, a pen
button, a finger's hold lifted in place): **Copy**, after which Paste
pastes it, and **Delete…**, which asks, as it cannot be undone.

**Using one.** Dragged onto a page (pen and mouse at once, a finger after
a hold), a copy lands at its own size in page units, whatever the zoom,
centred where it is let go, selected, as one undo step
(`Widget::pasteSelectionAt`). Let go beside a page, it lands with its
centre on the nearest page's edge; anywhere but the view, nothing happens.
While it is dragged, a picture of it at the canvas's zoom follows the pen
(`DragPicture`, a child widget of the window, never a window of its own).

**Keeping one.** A selection moved out of the canvas's view becomes a drag
over the window: it goes back where it was at once, with no undo step (what
a gesture does is only shown until the pen is lifted, ADR 0048; each gesture
is then one undo step, and one that ends where it began is none). Let go
over the Saved list or the Saved tab's name, it is kept; resting 500 ms on
the tab while Pages shows opens it; brought back over the view, the move
goes on. **Edit › Save to Side Panel** keeps the selection without
dragging and opens the dock on Saved. A failure shows in the status bar.
The dock never opens by itself during a drag.

**Copying between QInk processes.** Every copy (Ctrl+C, Cut, a saved
drawing's Copy) also puts QInk's elements on the system clipboard
(`application/x-qink-elements`: a one-page `.qink` document the size of the
elements), beside a picture for other applications. Paste in any QInk
reads them as editable strokes, text and pictures; a QInk that still owns
the clipboard pastes its own copy. Edit › Paste follows the system
clipboard. Copy Page empties the elements copied before.

Set aside:

- Dragging to other windows and applications (`QDrag`): as ADR 0029.
  Saved drawings are in every window anyway, and copying covers the rest.
- Names, folders and reordering of saved drawings.
- One file holding the whole collection: two processes writing it would
  have to lock or merge.
- Storing thumbnails: they are drawn from the drawings.

## Consequences

- No change to the `.qink` format.
- Ctrl+C in one QInk and Ctrl+V in another now gives editable elements,
  not a picture.
- Saved drawings are read when QInk starts.
- Moving a selection past the view's edge no longer moves it off view: it
  goes back, as a drag out.
- Tests: `tst_settings` (the store: newest first, removing, two stores in
  one folder, a missing, damaged or unwritable folder, a drawing opened as
  a document), `tst_fileformat` (elements on the clipboard), `tst_commands`
  (copy and paste between processes and from the menu, the Saved tab, Copy
  and Delete…, Save to Side Panel with strokes, text and a picture, a
  failure shown, thumbnails waiting for the canvas), `tst_input` (the menu
  by every button but the eraser end, dragging drawings onto pages at two
  zooms, the desk, outside the view, while writing text; dragging a
  selection out onto the list, the tab and its rest, out and back, with
  the dock closed, back to the same points).
