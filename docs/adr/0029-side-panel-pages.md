# 29. Side panel: pages

- Status: Accepted
- Date: 2026-12-07

## Context

Long documents need an overview: every page in sight, a jump to any of
them, and pages reordered, added, duplicated and removed without hunting
through the Page menu. Xournal++ has a page sidebar; QInk had none. The
panel is also where kept drawings go (ADR 0030), so it is built as a dock
with tabs. It must not slow writing (thumbnails are drawn from the
document), and on a touch screen a hand resting on it must not move or
delete anything.

## Decision

**A dock with tabs** (`SidePanel`, `src/app/panels/sidepanel.{h,cpp}`):
**Pages** and **Saved**, each a list in a scroll area. Hidden at first,
docked left, movable to the right, never floating (a window of its own,
which Wayland places where it likes, would put drags and menus elsewhere
than the pen). Its place, width and whether it is open are kept with the
window's state, its tab in the settings. Toggled by its own
`toggleViewAction()`: the first button of the top toolbar,
View › Side Panel and F9, icon `sidebar-expand-left` (Breeze's, bundled).

**QInk's own lists, not Qt's item views.** `PanelList` reads the pen, the
mouse and fingers as the canvas does, through `ListGesture`, in screen
positions (a list scrolled under a finger does not change how far it
moved):

- the pen's tip and the mouse drag at once, after 8 px; a tap is a click;
- a finger scrolls when it moves at once, and after a 500 ms hold (the
  item is framed) drags, or opens the menu if lifted in place;
- a pen side button or the right mouse button opens the menu at once;
- the eraser end does nothing; fingers do nothing while the pen is near
  (ADR 0020), and a touch refused then ends only a finger's own gesture,
  so a palm leaves the pen's drag alone;
- a release Wayland never delivers is covered: a new press, a release
  with no button down, or the pen leaving ends the drag.

`QListView`'s drag and drop knows only the mouse; patching the pen and
finger rules around it with event filters was the alternative.

**Pages tab** (`PageList`): one column of thumbnails as wide as the list,
numbers beneath, the page in view framed and kept in sight. A tap jumps to
the page. A drag shows a line where the page will land, scrolls on while
held at the top or bottom, and moves the page when let go in the list
(outside it, the page stays). The page menu has Add Page Before/After,
Duplicate, Delete (not the only page), Copy Page, Paste Page Before/After
and Page Settings…; each entry checks its page still exists.

**Editing model.** `Editor::movePage` with a `pageMoved` signal, and
`MovePageCommand` and `InsertPageCommand`: each change is one undo. The
canvas keeps its page buffers and the ruler with their pages when pages
move.

**Thumbnails cost the pen nothing.** `Page::revision()`, one process-wide
counter bumped by every change to a page (copies keep theirs), tells a
stale thumbnail. Thumbnails are drawn from the page's own painting, only
for pages in sight, one per event loop turn, 300 ms after the last change,
and never while the canvas is busy (`Widget::busy()`: a gesture, fingers
on it, a zoom settling, text being written). While busy no timer runs: the
canvas emits `settled()` and the list starts its delay then. A selection
shown is drawn on its page's thumbnail. Thumbnails more than three views
from sight are let go; another pixel ratio draws them again.

**Pages between QInk processes.** Copy Page puts the page on the system
clipboard as a one-page `.qink` document (`application/x-qink-page`, the
same XML as the file, `Document::toQInkXml`/`fromQInkXml`), with a picture
for other applications (at most 4096 px a side). Paste Page reads it in
any QInk: strokes, text, pictures, paper, size and colour. A damaged page
pastes nothing.

Set aside:

- Qt's system drag and drop (`QDrag`): started by a pen or a finger it is
  uncertain on Wayland, cannot be driven by the tests, and bypasses QInk's
  hand rules. Copying carries pages between windows instead.
- Several pages selected at once, and thumbnails for file browsers.

## Consequences

- No change to the `.qink` format; the clipboard format is the file's XML.
- A page dragged out of the list is not moved, so a drop on the canvas does
  nothing.
- Thumbnails lag edits by at least 300 ms, and wait for the pen to lift.
- Tests: `tst_model` (revisions), `tst_editor` (moving and inserting pages
  with undo), `tst_fileformat` (the page on the clipboard, its picture's
  cap), `tst_commands` (page actions by number, buffers and ruler following
  a move, the panel and its toggle, thumbnails only in sight, after a
  change, while idle, with the selection, let go far away), `tst_input`
  (`ListGesture` and `PanelList` alone; pen, mouse and finger drags; the
  menu by every button; the eraser end, the pen near, a palm, lost
  releases; drops outside the list; scrolling at the edge), and their
  scaled runs at 1.25.
