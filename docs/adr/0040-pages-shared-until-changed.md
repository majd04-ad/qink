# 40. Pages shared until changed

- Status: Accepted
- Date: 2026-12-16

## Context

A save, and each recovery copy, starts from a snapshot of the document
as the window shows it (`Widget::snapshot`), which is then written on
another thread while the user goes on working. The snapshot was a deep
copy of every page: 188 ms on the stress file A (5,421 pages, 1.17
million strokes), on the GUI thread, while the pen waits, and the
memory of a second document until it was written.

## Decision

**`PageList`** (`core/model/pagelist`) holds a document's pages as
`std::shared_ptr<Page>`. Copying the list copies no page. Reading gives
only `const Page &`. A page is changed through `edit(i)`, which first
copies it if a copy of the list still shares it. `Document::pages` is a
`PageList`. The compiler makes every change go through `edit`: a page's
elements come as an `ElementList`, which gives none that can be changed,
and writing them (`Element::toXml`) is `const`.

**Painting is const** (`Element::paint`, `Page::paint`), so pages are
drawn, exported and selected from without copying them. Nothing is
`const_cast`. The only `mutable` is a page's dirty rect: it is the
renderer's note of what to redraw, not part of the page, and it is
cleared without copying a shared page. No other thread reads it.

**A snapshot shares every page** but the one a shown selection or the
text being typed is put back on.

**Threads.** Copies are read on other threads (the save and the
recovery writer), while the window edits the pages they came from. This
is safe because page counts change on the GUI thread only. The writers
hand their snapshots back to the GUI thread to be freed. So a page
counted once is held by the window alone, and it is changed in place.

**`edit(i)` may make page i a new object.** A `Page &`, or an element
read from the page before the change, still refers to the copy's page.
Code that changes a page in a loop reads it again after each change, as
the eraser does.

## Measured

| | Before | After |
|---|---|---|
| Snapshot of A (copy, one page changed, free) | 188 ms | 0 ms |

## Set aside

- Copy-on-write inside `Page`, of its elements: finer, but every
  element access would go through it. Pages are the unit edits touch.
- `QSharedDataPointer` / `QExplicitlySharedDataPointer`: `Page` is not
  a Qt value class, and a `shared_ptr` per page does what is needed.
- Writing the snapshot on the GUI thread instead: the very wait this
  removes.

## Consequences

- Saving and recovery copies no longer pause the window to copy the
  document, or need memory for a second copy of it.
- A page's address changes when it is first changed after a snapshot.
  Code must not keep a page or element reference across a change.
- Tests: `tst_model` (`copiedPagesAreShared`, `editingCopiesThatPageOnly`,
  `editingAnUnsharedPageDoesNotCopy`, `copyTakenWhileEditingKeepsItsPages`,
  `copyFreedOnAnotherThreadWhileEditing`), `tst_commands`
  (`snapshotSharesThePages`, `eraserSplitsWhileASaveHoldsThePage`).
