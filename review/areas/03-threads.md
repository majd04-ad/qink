# Area 03: Threads

Status: DRAFT (unverified) - work in progress, rewritten as the review goes on
Reviewer: a03
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

## Files read

(fully, unless said otherwise; list grows as the review goes on)

- `docs/adr/0032-recovery-copies.md`, `0033-background-save.md`, `0034-pdf-annotation.md`,
  `0035-background-open.md`, `0039-opening-on-threads.md`, `0040-pages-shared-until-changed.md`,
  `0041-exports-on-a-thread-faster.md`, `0042-drawing-without-waiting.md`
- `CLAUDE.md`
- `src/core/model/pagelist.h` (195), `pagelist.cpp` (112), `page.h` (143), `page.cpp` (432),
  `image.h` (71), `image.cpp` (197), `text.h` (41), `text.cpp` (160), `pdfsource.h` (39),
  `pdfsource.cpp` (27), `element.h`, `element.cpp`, `stroke.h` (57), `stroke.cpp` (495),
  `strokeoutline.h` (40), `document.h` (113), `document.cpp` (837)
- `src/app/canvas/pagedrawqueue.h` (121), `pagedrawqueue.cpp` (222), `pagerenderer.h` (228),
  `pagerenderer.cpp` (787), `pdfrenderqueue.h` (125), `pdfrenderqueue.cpp` (309), `widget.h` (608),
  `widget.cpp` lines 1-980 so far

## Findings

(none written up yet; candidates under investigation are listed in "Working notes" below)

## Working notes (to be turned into findings or dropped)

- CANDIDATE A: `Stroke::toXml` (`src/core/model/stroke.cpp:301-354`) is a non-const member and
  reads `this->pressures[k]` (line 329) and `this->points[k]` (lines 347, 349) with QList's
  non-const `operator[]`, which detaches the list when its data is shared (every stroke drawn in
  the session shares its points with the undo command's copy; every page copied by
  `PageList::edit` shares them with the old page). `Document::toQInkXml`
  (`src/core/model/document.cpp:764-777`) calls it on the recovery writer's thread on pages the
  snapshot shares with the window and with `PageDrawQueue` workers. So the writer thread writes
  into Stroke objects that the GUI thread and the draw workers read. ADR 0040 says nothing but the
  dirty rect is written through a shared page. To prove under TSan.

## Format freeze candidates

None seen so far.

## Design notes

(to come)

## Notes for other areas

(to come)

## Not covered

(to come)
