_Draft: groups are added as areas are verified; the order and the text are settled at the end._

Fix one group on one small branch at a time, in this order. Inside a group, fix in the order given.
"after" names what must be merged first.

| Group | What | Findings, in order | After |
|---|---|---|---|
| G-01 | Characters a text may hold: a pasted control character must never make a document impossible to save | F-008, F-042 | |
| G-02 | Which file Save writes, and what it may overwrite | F-009, F-010, F-012, F-011 | F-012 after G-05's F-024 |
| G-03 | What a document may pull in: local files by path, picture formats and sizes | F-004, F-017, F-040, F-016, F-021, F-020 | |
| G-04 | Bounds on numbers and sizes read from files and the clipboard | F-006, F-018, F-005, F-007, F-019 | |
| G-05 | The format step before the freeze (`docversion` 8): strict reader and rule for newer files, font attributes, line patterns, entry limit, description and golden files | F-024, F-026, F-023, F-013, F-025, F-027 | G-01, G-03 and G-04 decide rules the description states |
| G-06 | Recovery copies: gaps and silent failures | F-014, F-015, F-030, F-033 | |
| G-07 | Xournal++ export fidelity | F-031, F-032 | |
| G-08 | Undo steps and the model's traps | F-034, F-035, F-036, F-037, F-038 | |
| G-09 | Threads and the life of a window: writing a file must not change shared pages; a closed window is deleted | F-041, F-043 | |
| G-10 | What is painted while the pen is down: page pictures on whole device pixels at fractional scales, repaint rects large enough | F-053, F-055 | |
| G-11 | Cost of the pen path in long documents and long strokes; the canvas height limit | F-054, F-056, F-062, F-057 | |
| G-12 | Pixel budgets on the canvas (page pictures and the selection picture at high zoom); the canvas half of F-006's cure | F-059, F-058, F-063 | best together with G-04's F-006 |
| G-13 | An action that meets a gesture under way (Select All, Paste, a drop, a zoom): end the gesture first; one selection, one page | F-044, F-064, F-045 | |
| G-14 | Taps: pen dots that leave ghosts, shapes of no size | F-047, F-046 | |
| G-15 | Ending a text: the word being composed, texts of only white space | F-051, F-052 | |
| G-16 | The size the user is shown is the size that acts: eraser reach at any zoom, the grid step | F-050, F-067 | |
| G-20 | The tests themselves | F-001, F-003, F-002, F-060 | |
