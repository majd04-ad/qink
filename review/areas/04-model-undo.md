# Area 04: Document model and undo

Status: VERIFIED
Reviewer: a04
Verifier: v04
Reviewed commit: 263abef932ac753fbeb21389aef1dc2c8160c7e4

## Summary for the owner's questions

*"Does every command undo and redo exactly? What about undo after a page is deleted, after a
selection moves across pages, or when commands are merged?"*

- **Undo is exact for every command class, as far as a random test on the editing model can show.**
  A random test (see "How this was checked") ran 32,000 steps under ASan and UBSan, and 64,000
  more on the plain build, reaching all 17 commands of `commands.h`, pushed on an `Editor` alone
  in the order the reviewer read from the canvas and its tools (not by the tools themselves), with
  random undo and redo depth: after every undo and redo the document and the shown selection were
  compared with the state recorded when the stack was last at that index. No mismatch, no crash, no
  sanitizer report. Without selection transforms every state was bit-identical. The verifier ran it
  again with other seeds, with the same result. **What the claim does not rest on** is listed
  under "Not covered": real tool gestures, pictures with file bytes, the selection's box, and
  (in the reviewer's test) PDF pages.
- **Undo after a page is deleted, added, moved, duplicated or resized**: exact. The commands keep
  page and element indexes, which is safe because every page operation first calls
  `Widget::finishEditing()` and the history is linear; a removed page is kept whole
  (`RemovePageCommand`) and comes back with its elements, size, colour, paper and PDF page. (The
  PDF part was from reading only; the verifier added a random test on a document with PDF pages
  of two sources, see "How this was checked": no mismatch.)
- **A selection moved across pages**: exact, undo and redo, also merged with other moves.
- **Merged commands**: the merge itself is sound (undo restores the selection as it was before
  the first merged transform; a move that ends where it began is dropped, as ADR 0030 says; Qt
  does not merge across the saved state, so "unsaved changes" stays right). Two things are less
  good: it merges **too much** (F-034: separate gestures become one undo step), and **redo** of a
  merged transform applies the product of the matrices once, which lands within rounding of
  where the gestures ended (largest difference measured 3.4e-13 page units), not bit-exactly.
- **Unsaved changes (ADR 0016)**: in the random test, whenever `Editor::isModified()` was false
  the state equalled the state at the last `setSaved()` (to the rounding above).
- **Copies of the document (ADR 0040)**: copies held while editing went on never changed.
- `Page::appendedSince()` never claimed "only appended" for a page that had changed otherwise.

## Files read

Read in full: `src/core/editing/commands.{h,cpp}`, `editor.{h,cpp}`; `src/core/model/pagelist.{h,cpp}`,
`page.{h,cpp}`, `selection.{h,cpp}`, `document.{h,cpp}`, `element.{h,cpp}`, `stroke.{h,cpp}`,
`strokeoutline.{h,cpp}`, `text.{h,cpp}`, `image.{h,cpp}`, `pagebackground.{h,cpp}`,
`pdfsource.{h,cpp}`; `src/core/geometry.{h,cpp}`; `src/core/view/pagelayout.{h,cpp}`;
`src/app/canvas/tools/erasertool.{h,cpp}`, `selecttool.{h,cpp}`, `texttool.{h,cpp}`,
`pentool.cpp`, `canvastool.h`; `src/app/canvas/widget.cpp`; `src/app/ui/autosave.cpp`.

Read in part: `src/app/ui/mainwindow.cpp` (385–430, 1020–1350, 1424–1500, 1680–1750, 1955–2312,
2495–2574), `src/app/canvas/pagerenderer.cpp` (660–787), `tests/tst_editor.cpp`,
`tests/tst_commands.cpp` (fixtures, text and merge tests), `tests/pagesummary.h`.
Searched only (for pushes on the undo stack): `src/app/panels/*.cpp`, `shapetool.cpp`,
`highlightertool.cpp`, `handtool.cpp`.

ADRs: 0006, 0010, 0011, 0016, 0024, 0028, 0029, 0030 (the part on merged moves), 0033, 0034, 0040.
`CLAUDE.md`. The manual only for what it says about undo.

## How this was checked

- `tst_editor` (31 passed) and `tst_model` (144 passed) from the sanitizer build: no report.
- A random test on `QInkDoc::Editor` (`QInkCore` only), built against the ASan+UBSan build. It is
  not evidence of a finding, so it is not under `review/evidence/`; it is kept at
  `/opt/qink-review/scratch/a04/src/a04_fuzz.cpp` (about 690 lines) and would make a good
  `tst_editor` case. Operations: add stroke, text, picture; an eraser gesture (macro of
  remove + two inserts at the index, and removals); lasso select (both directions), select all;
  drags of several merged moves, onto other pages, put back (obsolete); turn, resize; colour,
  pen width, pattern, font of the selection; let go, send to back; cut, delete, paste; add,
  remove, move, duplicate page, page settings (one or all pages, macro); undo and redo of random
  depth; `setSaved()`; copies of the document held for a while. Checks after every step: state
  at each undo index (exact dump with 17 digits, numbers compared within 1e-6), kept element
  bounds equal real bounds, strokes have as many pressures as points and a finite positive
  width, a shown selection is not empty and is on an existing page, unmodified means equal to
  the saved state, held copies unchanged, `Page::appendedSince` truthful.
  Runs under ASan+UBSan: 30 seeds x 400 steps, 40 seeds x 500 steps (14,780 operations after
  skips), and 15 seeds x 500 steps without transforms (0 states not bit-exact). On the plain
  build: 80 further seeds x 800 steps (47,521 operations). All passed, no sanitizer report;
  largest difference between a state and its record 3.4e-13. (The `appendedSince` check was
  added after the first run of 30 seeds; the later runs have it.)
- A probe on a real `Widget` with pen events (`/opt/qink-review/scratch/a04/src/a04_midgesture.cpp`,
  ASan build): `Widget::undo()` called in the middle of a pen stroke, of a lasso and of a drag of
  the selection is refused each time (the stack index does not move), and after undoing and
  redoing everything the canvas state follows the editor's (selected or idle).
- Seven small tests for the six findings below, in `review/evidence/F-034` to `F-039`.
- **Verifier (v04)**: read the random test (`a04_fuzz.cpp`, 725 lines) critically; what it does
  and does not exercise is under "Not covered". Built it against the ASan+UBSan build and ran it
  with seeds the reviewer did not use: seeds 770001–770020 x 500 steps (7,303 operations after
  skips): 0 failed, no sanitizer report, 343 states not bit-exact, largest difference 1.1e-13;
  seeds 880001–880010 x 500 steps without transforms (3,288 operations): 0 failed, 0 states not
  bit-exact. That the comparison is live shows in the non-zero count of states that differ in
  the last digits when transforms merge.
- **Verifier (v04)**: a second random test for what the first leaves out,
  `/opt/qink-review/scratch/v04/src/v04_pdf_undo.cpp` (`QInkCore` only, ASan+UBSan build): a
  document of six pages, five of them showing pages of two PDF sources (one with a password),
  with add, remove, move and duplicate page, Page Settings for one or all pages (macro), strokes,
  select all and a move of the selection to another page, undo and redo of random depth, the
  state compared at every undo index including which PDF source and which of its pages each page
  shows. 30 seeds x 300 steps (9,000 operations, 416 PDF pages removed and brought back): no
  mismatch, no sanitizer report.
- Both random tests live outside the repository (`/opt/qink-review/scratch/a04/src/` and
  `.../v04/src/`), so a session that has only the review branch does not have them; the main
  session would have to copy them in if they are to become `tst_editor` cases.

## Findings

### F-034 · medium · Document model and undo · One Undo takes back every move, turn and resize of a selection, not only the last one

- **Where**: `src/core/editing/commands.cpp:209` (`TransformSelectionCommand::mergeWith`), `src/core/editing/commands.h:90` (`id()` is always 1); pushed from `src/app/canvas/tools/selecttool.cpp:194`, `:272`, `:375` and `src/app/canvas/widget.cpp:2481`
- **Status**: proven (test)
- **What is wrong**: every `TransformSelectionCommand` merges with the one before it, whatever it does and whichever gesture it belongs to. All moves, turns and resizes of a selection made one after another therefore become a single undo step.
- **How it fails**: select some writing, drag it into place, lift the pen, then turn it with the handle (or resize it) and get that wrong. Ctrl+Z: the selection is back where it was before the drag, not only unturned. Redo brings back everything, the wrong turn included; there is no way to take back the last gesture alone, the earlier ones must be done again by hand. (Gestures are separate steps only if the document was saved between them, because Qt does not merge at the clean index, or if the selection was let go and taken again.)
- **Evidence**: `review/evidence/F-034/`. `tst_f034_merged_gestures` (core only): a drag, a turn and a resize give 1 undo step, and after one Undo the stroke starts at (100,100), where it began, instead of (300,100). `tst_f034_gestures_on_canvas` (real `Widget`, real pen events): two drags with the pen lifted in between give 1 undo step, and one `Widget::undo()` puts the selection back at 98.59 instead of 198.59.
- **Why it happens**: `mergeWith` only checks the id: `transform *= other.transform; pageNum = other.pageNum; setObsolete(transform.isIdentity() && ...)`. Merging is what makes one drag (a command per pen move) one step and what drops a move that ends where it began (ADR 0030), but nothing tells one gesture from the next: the tool pushes nothing at release.
- **Suggested fix**: merge only within a gesture. For instance give the command a gesture number that the select tool takes at press (`Widget::rotateSelection` takes a new one each time) and let `mergeWith` return false when the numbers differ. The put-back of ADR 0030 stays as it is, since it happens inside the gesture. Pushing one command at release instead would lose that put-back; a macro per gesture would leave an empty macro when the move is dropped.
- **Test to add**: the first evidence test in `tst_editor` (adapted to how gestures are told apart) and the second in `tst_commands`; and one more there: a drag moved back to its start within the gesture still leaves no undo step (ADR 0030).
- **Related**: ADR 0030 (merge and obsolete are described for one drag), ADR 0011. Design note 1.
- **Format impact**: no.
- **Verification**: holds, severity kept. Read `mergeWith`, `id()` and all five pushes (`selecttool.cpp:194`, `:230`, `:272`, `:375`, `widget.cpp:2481`): nothing is pushed at pen release and nothing separates gestures; any other command in between (a colour change, say) also ends the merge. No ADR and no line of the manual asks for the merge across gestures: ADR 0030 and the project's own test (`tst_commands.cpp:825`, "Consecutive transforms (as while dragging) merge into one undo step") describe it for one drag. Rebuilt and re-ran both evidence tests on the plain build: 1 undo step for three gestures (core) and for two drags with the pen lifted in between (real `Widget`, real press/move/release events), and one Undo goes back to the start. The same holds for Rotate from the menu (`Widget::rotateSelection`) pressed twice.

### F-035 · low · Document model and undo · A text opened and closed with nothing typed jumps above what was drawn over it, and the saved document becomes "changed"

- **Where**: `src/app/canvas/tools/texttool.cpp:197` (macro and removal when a text is opened), `:143` and `:149` (added at the end, macro closed)
- **Status**: proven (test)
- **What is wrong**: editing a text is "remove it, add it again at the end of the page" in a macro. The text always moves to the top of its page, and the macro is kept even when nothing was typed.
- **How it fails**: a page with a text and something put over it later (a filled shape, a stroke, a highlighter line, a picture). Tap the text with the text tool, then tap beside it. The text now lies above what covered it, the title shows unsaved changes and closing asks to save, and Undo has an "Edit text" step. When the text was really edited the order changes in the same way and stays so in the file.
- **Evidence**: `review/evidence/F-035/` (`tst_f035_text_reopened`, on a real `Widget`): order `TS` becomes `ST`, undo steps 2 -> 3, `isModified()` true.
- **Why it happens**: `startEditing`: `beginMacro("Edit text"); push(new RemoveElementCommand(&editor, pageNum, index));` and `finish`: `push(new AddElementCommand(&editor, m_pageNum, m_text.clone()));` (`atEnd` defaults to true) `... endMacro();` with no comparison with the text as it was.
- **Suggested fix**: put the text back at its index (`AddElementCommand(..., false, index)`, as the eraser does for the pieces of a stroke), and when text, font and colour are unchanged leave no step. One way: keep the stack untouched while the text is open (the canvas hides the element instead) and push one "replace element" command at the end only if something changed; `Widget::snapshot()` already has a special case for the text being typed.
- **Test to add**: the evidence test, in `tst_commands` next to `textIsOneUndoStep`.
- **Related**: ADR 0016 says that selecting and letting go is a change that puts elements on top; it says nothing of the kind for text. `MainWindow::pageSettingsOf` (`mainwindow.cpp:2528`) likewise pushes a "Page Settings" macro when OK is pressed with nothing changed (read only, not run).
- **Format impact**: no.
- **Verification**: holds, severity kept. Read `TextTool::startEditing` and `finish` (`texttool.cpp:197`–`199`, `:142`–`:150`): remove + add-at-end in a macro, closed unconditionally, no comparison with the old text. ADR 0016 accepts a new order only for selections ("selecting and letting go is a change"), and ADRs 0010 and 0014 say nothing about text changing its place. Rebuilt and re-ran the evidence test (real `Widget`, real taps): order `TS` -> `ST`, undo steps 2 -> 3, `isModified()` true after a saved state. What the user sees is small (a text hidden under an opaque shape or picture comes to the front; a save prompt for nothing), so low is right.

### F-036 · low · Document model and undo · Redoing a cut puts the cut elements back on QInk's clipboard, over what was copied since

- **Where**: `src/core/editing/commands.cpp:475` (`CutCommand::redo`); `src/app/canvas/widget.cpp:2376` (`Widget::cut`), `:2253` (`Widget::paste`)
- **Status**: proven (test)
- **What is wrong**: the cut command writes the clipboard object each time it is redone. The system clipboard is written once, by `Widget::cut`, so after a redo the two can differ.
- **How it fails**: cut A, undo. Copy B without touching this window's history: in another QInk window (all windows of a process share one clipboard object, `Widget::clipboard()`) or with Copy in the Saved list (`mainwindow.cpp:2402`, `Widget::copyElements`, no undo step). Back in the first window, redo. Paste in QInk now pastes A (`Widget::paste` prefers its own copy while `QClipboard::ownsClipboard()` is true, as it is on a real desktop after QInk copied), other programs and another QInk process paste B. A second form, which needs no clipboard ownership: after the undo, Copy Page in another window (QInk's clipboard is emptied on purpose, `widget.cpp:2127`, "the clipboard holds a page now, not elements to paste"); redo in the first window, and Paste pastes A again.
- **Evidence**: `review/evidence/F-036/`. `tst_f036_cut_redo_clipboard` (core only): after the redo the clipboard holds 1 element (the cut one), not the 2 copied last. `tst_f036_paste_after_redo` (real `Widget`s, added by the verifier): after Cut, Undo, Saved-list Copy, Redo, QInk's clipboard holds 1 element and the system clipboard 2; after Cut, Undo, Copy Page in a second window, Redo, `Widget::paste()` pastes the cut stroke (one new undo step) though a page was copied last.
- **Why it happens**: `CutCommand::redo()`: `m_clipboard = previousSelection;` on every redo; `Widget::cut()` calls `putOnSystemClipboard(m_clipboard)` only when the user cuts.
- **Suggested fix**: copying is not part of the undoable change. Let `Editor::cut` copy to the clipboard once, before pushing, and let the command only take the selection away (what `DeleteCommand` does).
- **Test to add**: the first evidence test in `tst_editor`, the two functions of the second in `tst_commands` (next to `copiedPageIsNoElementsToPaste`).
- **Related**: none.
- **Format impact**: no.
- **Verification**: holds, severity kept; status raised from "for the editor only" to proven on a real canvas. Read `CutCommand::redo` (`commands.cpp:475`), `Widget::cut`, `copyElements`, `copyPage`, `paste` and the Saved list's Copy; rebuilt and re-ran the core test, and wrote and ran `tst_f036_paste_after_redo` on real `Widget`s (see Evidence). Limit of the proof: the offscreen platform never reports `ownsClipboard()`, so for the Saved-list form the wrong Paste itself could not be run there (the two clipboards differing is shown; which one Paste takes on a real desktop is read from `widget.cpp:2253`); for the Copy Page form the wrong Paste is shown directly. Low: it needs a redo of a cut after copying something elsewhere, and nothing is lost.

### F-037 · low · Document model and undo · A page or selection assigned to itself loses all its elements (latent: no caller does it today)

- **Where**: `src/core/model/page.cpp:51`
- **Status**: proven (test)
- **What is wrong**: the assignment has no check for self-assignment: it clears its elements, then clones them from the source, which is the same, now empty, page.
- **How it fails**: no caller at this commit assigns a page or a selection to itself (searched: the commands assign copies they keep, `Widget::copyElements` is called with the editor's selection or a kept drawing). It is a trap for the next caller, for example `copyElements(m_clipboard)`: the elements are gone without any message.
- **Evidence**: `review/evidence/F-037/` (`tst_f037_page_self_assignment`, core only): a page with 2 elements and a selection with 1 have 0 after `x = x`.
- **Why it happens**: `Page::operator=` starts with `m_elements.clear(); size_t numElements = page.m_elements.size();` and then clones `page.m_elements[i]`; there is no `if (this == &page) return *this;`.
- **Suggested fix**: return early on self-assignment, or copy and swap. The copy constructor and the assignment also leave `m_dirtyRect` out, which is harmless today (the renderer clears every page's rectangle after drawing) but worth a comment.
- **Test to add**: the evidence test, in `tst_model`.
- **Related**: CLAUDE.md §4 (value semantics for model objects).
- **Format impact**: no.
- **Verification**: the code is as described and the evidence test fails as claimed (page 2 -> 0 elements, selection 1 -> 0; rebuilt and re-run, plain build). Not reachable from the application at this commit: I searched every assignment of a `Page` or `Selection` in `src/` (the commands assign between the editor's selection and a copy they keep; `Widget::copyElements` is called with the editor's selection or a kept drawing, never with `Widget::clipboard()`; `SelectTool` assigns a local; `Widget::cloneFrom` assigns from another widget; the move assignment is defaulted, so standard algorithms on pages do not go through this operator). Kept as a low, latent defect rather than dropped: a value type that silently destroys its content on `x = x` breaks the value semantics CLAUDE.md §4 asks for, the fix is one line, and the fixer should know. It is not a 1.0 blocker.

### F-038 · low · Document model and undo · A mirrored stroke would get a pen width that is not a number (latent: nothing in the application mirrors today)

- **Where**: `src/core/model/stroke.cpp:446` (`Stroke::transform`)
- **Status**: proven (test)
- **What is wrong**: the pen width is scaled by `sqrt(_transform.determinant())`. For a transform that mirrors, the determinant is negative and the width becomes NaN.
- **How it fails**: not from the window today: resizing keeps both factors above 0.01 (`selecttool.cpp:357`), turning and moving have determinant 1. Any later "flip" action, or a resize allowed to cross over, would give strokes a NaN width, which the file then keeps (`width="nan"`).
- **Evidence**: `review/evidence/F-038/` (`tst_f038_mirrored_stroke`, core only): pen width `nan` after `QTransform::fromScale(-1, 1)`, alone and through `Selection::transform`.
- **Why it happens**: `qreal s = sqrt(_transform.determinant()); ... this->penWidth = this->penWidth * s;` (`stroke.cpp:448`–`451`).
- **Suggested fix**: `sqrt(std::abs(determinant))`.
- **Test to add**: the evidence test, in `tst_model`.
- **Related**: F-018 (numbers that are not finite entering the model).
- **Format impact**: no.
- **Verification**: the code is as described (`stroke.cpp:446`–`452`) and the evidence test fails as claimed (width `nan`; rebuilt and re-run, plain build). Not reachable from the application at this commit: `Element::transform` is called only from `Selection::transform` and `Selection::finalize` (`selection.cpp:286`, `:311`), and every transform that reaches them is a move, a turn, a resize with both factors above 0.01 (`selecttool.cpp:357`–`367`; the box is padded to at least 10 points by `Selection::finalize`, so the factors cannot be NaN either) or the fixed 0.5 of a pasted picture (`widget.cpp:2565`): the determinant is always positive. No file format carries a transform for strokes. Kept as a low, latent defect rather than dropped, because the fix is one word and a NaN width would be written to the file by the first feature that mirrors; it is not a 1.0 blocker and may be left out of the fix list without risk.

### F-039 · low · Document model and undo · Undefined float-to-int conversion in the outline of a very wide stroke

- **Where**: `src/core/model/strokeoutline.cpp:57` (`addArc`)
- **Status**: proven (ASan) (UBSan report of the sanitizer build)
- **What is wrong**: for a radius above about 1e15 times the tolerance, `1 - tolerance / radius` is 1, the step is 0, and `static_cast<int>(std::ceil(std::abs(sweep) / step))` converts infinity to `int`, which is undefined behaviour. The `std::clamp` around it comes too late.
- **How it fails**: a stroke whose width in a file is absurd (the width is read without bounds, `document.cpp:178`) is drawn. On x86-64 the conversion gives `INT_MIN` and the clamp makes it 1 point; on ARM64 (the macOS build) it saturates and the clamp makes it 256. Nothing visible in either case, but it is undefined behaviour reachable from a file.
- **Evidence**: `review/evidence/F-039/` (`tst_f039_outline_cast`, core only, sanitizer build): `strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'`.
- **Why it happens**: `const qreal step = radius > tolerance ? 2 * std::acos(1 - tolerance / radius) : M_PI / 2; const int count = std::clamp(static_cast<int>(std::ceil(std::abs(sweep) / step)), 1, 256);`.
- **Suggested fix**: clamp as a floating-point number before converting (`std::clamp(std::ceil(...), 1.0, 256.0)`, with a guard for `step == 0`), and bound the pen width when reading files (F-018).
- **Test to add**: the evidence test, in `tst_model` (it shows only in a sanitizer run), or a direct check that a huge width gives a finite outline.
- **Related**: **duplicate of a part of F-018** (`review/areas/02-untrusted-input.md`, unchecked numbers from files): F-018 names this same line in its "Where", quotes this same UBSan report, and its suggested fix already says "`addArc` and the other float-to-int casts clamp first". Fixing F-018 as written closes this finding completely; for the main session to merge. If F-018 were fixed in the readers only, this cast would no longer be reachable in practice, because such a width cannot be made inside the application: pen widths come from a fixed list (`penpresets.cpp:39`, a few points at most) and grow only when a selection is resized, by the square root of the box's growth, which one gesture bounds by the pen's travel (the box grows by a screenful per gesture, so about 1e12 points of width would take tens of millions of gestures). The only sources are files (`.qink`, `.moj`, `.xoj`; `.xopp` takes any finite size) and QInk XML on the system clipboard.
- **Format impact**: no.
- **Verification**: holds, low; a duplicate (see Related). Read `addArc` (`strokeoutline.cpp:52`–`63`) and its callers: the cast comes before the clamp, and `outlinePieces` bounds the tolerance from below only (`:192`). Rebuilt and re-ran the evidence test against the sanitizer build: `strokeoutline.cpp:57:51: runtime error: inf is outside the range of representable values of type 'int'`, test passes otherwise. No visible effect on x86-64; undefined behaviour reachable only from a crafted file or clipboard.

## Format freeze candidates

- No ID taken (for the file-format area to judge). **Checked by the verifier with a real file; the
  facts hold, but it is not a freeze blocker.** Every number of a `.qink` file is written with
  6 significant digits: stroke points and pressures (`stroke.cpp:329`, `:347`, `:349`,
  `NumberText::write(..., 6)`), the pen width (`stroke.cpp:320`), page sizes (`document.cpp:744`,
  `:745`) and the nine numbers of a text's or picture's matrix, its position included
  (`geometry.cpp:112`–`128`); the last three through `QString::number(double)`, whose default is
  `'g'` with 6 digits. This is as old as the format: ADR 0038 kept "the same characters as
  `QString::number(value, 'g', precision)`", precision 6, on purpose when it made saving faster.
  Written and read back through `Document::saveQInk` / `loadQInk`
  (`/opt/qink-review/scratch/v04/src/v04_precision.cpp`): page height 14400.123456 -> `14400.1`;
  point (1234.56789012, 12345.6789012) -> `1234.57 12345.7`; pressure 0.123456789 -> `0.123457`;
  pen width 1.41421356 -> `1.41421`; a text at (1234.56789012, 12345.6789012) ->
  `matrix="0.707107 0.707107 0 -0.707107 0.707107 0 1234.57 12345.7 1"`, a position error of
  0.021 points.
  What that means for a coordinate: below 1,000 points (an A4 page is 842 high) three decimals,
  an error of at most 0.0005 points; from 1,000 to 10,000 points two decimals, at most 0.005
  points; above 10,000 points (the Page Settings dialog allows up to 14,400,
  `pagesettingsdialog.cpp:53`; pages from PDFs and imported files can be taller) one decimal, at most
  0.05 points = 0.018 mm, which is 0.07 pixel at 100 % on a 96-dpi screen and reaches a pixel
  only at about 15 times that zoom. So the error is not visible in normal use, even at the
  bottom of the tallest page the dialog allows; on such a page the points of fine writing lie on
  a grid of 0.1 points, which shows only at very high zoom. It is a rounding done once, not a
  drift: a file read and saved again gives the same characters. The model keeps full precision
  until the file is read again, so a document is not bit-for-bit what was saved (this is also
  why "undo back to the saved state" is compared in the model, not with the file).
  The readers take numbers of any precision (`toDouble`), so a later version can write more
  digits and 1.0 will read them: nothing has to change before the freeze. If it is to be
  improved, the cheap way is a fixed number of decimals for coordinates and matrix positions
  (three or four) instead of significant digits, so that the precision no longer depends on how
  far down the page a point lies.
  Seen in the same run: a stroke whose width is not a number is written as `width="nan"` and
  read back as NaN (F-018, F-038).

## Design notes

1. **Redo of a merged move is not bit-exact.** `TransformSelectionCommand::undo` restores a kept
   copy (exact); `redo` applies the product of the merged matrices once, which differs from the
   gestures as first applied by rounding (up to 3.4e-13 measured). Likewise a move that is merged
   away as obsolete leaves the selection within rounding of where it was, and that difference
   has no undo step. Invisible, but "undo back to the saved state" can then differ from the file
   in the last digits. Keeping the transformed selection for redo would make it exact.
2. **The undo history has no limit** (`setUndoLimit` is never called) and each selection step
   keeps a copy of the whole selection: `CreateSelectionCommand`, `TransformSelectionCommand`
   (made for every pen move of a drag, then merged away), `ReleaseSelectionCommand`, each
   `Change...OfSelectionCommand`, `CutCommand`, `DeleteCommand`, `PasteCommand`. Points and
   pictures are implicitly shared until changed, so this is mostly cheap, but a long session on a
   big document only ever grows. A limit, or one stated in an ADR as deliberate, would be good.
3. **Commands keep indexes and trust the history to be linear.** That holds today because every
   change goes through the stack and every page operation calls `Widget::finishEditing()` first.
   The checks behind it are `Q_ASSERT` only (`Page::insertElements`) or missing
   (`pages[pageNum]` in `RemoveElementCommand`'s and `AddPageCommand`'s code, `PageList::insert`,
   `erase`, `move`). A caller that forgets `finishEditing()` gets undefined behaviour, not a
   refusal. State also changes outside the stack in three places, all found harmless:
   `SelectTool::press` overwrites the hidden selection, `selection.finalize()` runs after a turn
   or resize is pushed (`selecttool.cpp:195`, `:204`), and the text being typed lives in the tool.
4. **`Editor::setDocument` clears the history but not the selection** or its shown flag; it relies
   on `Widget::setDocument` having called `finishEditing()`. `Widget::letGoSelection()` goes by
   the canvas state (`SELECTED`), not by `Editor::isSelectionShown()`. `Widget::snapshot()`
   checks the page index for the text being typed but not for the shown selection
   (`PageList::edit` would throw `std::out_of_range`). None is reachable wrongly today; one
   source of truth for "a selection is shown" would be sturdier.
5. **ADR 0016: "selecting and letting go is a change".** I agree it must be honest about the
   order changing. An alternative: when a selection is let go untouched, put its elements back
   at the positions `CreateSelectionCommand` took them from, so that looking at a selection
   neither reorders the page nor makes the document unsaved. The same idea as F-035.
6. **`ReleaseSelectionCommand::redo` reads the page from the editor's selection into a local
   `pageNum` that hides the member** `undo` uses (`commands.cpp:149–182`). Both are equal on every
   path, so it is only confusing.

## Notes for other areas

- **Tools (06)**, read only, not proven:
  - Eraser: the two pieces of a cut stroke get the neighbouring point's pressure at the cut, not
    an interpolated one (`erasertool.cpp`, the block that builds `splitStrokeA`/`B`).
  - Eraser: after a cut both pieces are examined again and a new cut is refused only if the
    crossing equals the piece's first or last point by `QPointF`'s fuzzy `==`. For coordinates
    very near 0 (a stroke at the page's edge) that comparison is relative and can fail, which
    would cut again and leave tiny pieces. I did not manage to construct a case.
  - The eraser's and the text tool's macros are closed on every path I followed (`cancel` is
    `release`; `finishEditing` ends the gesture and the text).
- **Canvas (05)**, read only: `Widget::undo()`/`redo()` call `selection().updateBuffer(zoom)`
  whether or not a selection is shown; the buffer is `2*zoom*width x 2*zoom*height` of the
  selection (`selection.cpp`).
- **Windows (08)**, read only: `MainWindow::cloneWindow` (`mainwindow.cpp:2131`) does not call
  `finishEditing()`: a text being typed, or an existing text that is open (removed from its page
  while the macro is open), is missing in the cloned window. The comment in `Widget::cloneFrom`
  accepts that for new text. `pageSettingsOf` adds an undo step when nothing changed (see F-035).
- **Untrusted input**: F-039 is one place where F-018's unchecked numbers end in undefined
  behaviour; `PageLayout::canvasSize()` adds page heights into an `int`.
- **Tests**: no existing test runs sequences of commands with undo and redo; the random test
  described above could be added to `tst_editor` with a fixed list of seeds (it runs 500 steps
  in about 2 s under ASan).

## Not covered

**What the claim "undo is exact" rests on, and what it does not** (corrected by the verifier after
reading `a04_fuzz.cpp`):

- It rests on commands pushed on an `Editor` alone. All 17 command classes of `commands.h` are
  reached: 13 pushed directly, `ReleaseSelectionCommand`, `PasteCommand`, `CutCommand` and
  `DeleteCommand` through `Editor::releaseSelection`, `sendSelectionToBack`, `paste`, `cut`,
  `deleteSelection`. The order of the pushes is the one the reviewer read from the tools and the
  canvas; **no tool is driven**. Real gestures on a `Widget` were run only for F-034 (two drags),
  F-035 (a text opened and closed), F-036 (cut, undo, redo, paste) and the mid-gesture probe.
  Lasso geometry, eraser geometry, the select tool's grab zones and pen strokes split at page
  edges were read, not run.
- **Strokes**: 1 to 6 points, random colour, width, solid or dashed, sometimes filled; the cap
  style is always the default. Compared in full (points, pressures, pattern, width, colour, cap,
  fill).
- **Text**: added with `AddElementCommand`, then moved, turned, resized, recoloured and given
  fonts inside selections. The text tool's own "Edit text" macro (remove, add again) is not in the
  random test (the eraser's macro, of the same shape, is); see F-035 for what that macro does.
- **Pictures**: only small pictures made in memory and pasted through `Editor::paste`
  (`Editor::imageSelection`), so always inside a selection first. No picture with file bytes
  (`Image::m_data`, as a picture read from a file or inserted from one has); the comparison
  looks at a picture's size, cache key and matrix, not at its pixels or bytes.
- **The selection**: taken from one page (as in the application), moved within and across pages,
  put back, turned, resized. The comparison covers its page and its elements, **not its box**
  (`m_boxAngle`, the lasso polygon, the buffer): that undoing a turn also puts the drawn frame
  back was not checked by anyone.
- **PDF pages**: none in the reviewer's test. The verifier's `v04_pdf_undo` covers page add,
  remove, move, duplicate and settings, strokes and a selection moved between pages on a
  document with PDF pages (see "How this was checked"). Still read only: Insert PDF's macro as
  `MainWindow` builds it (`mainwindow.cpp:1333`; the project's `insertPdfIsOneUndo` tests one
  undo of it) and Paste Page (`widget.cpp:2150`).
- **Numbers** are compared within 1e-6; states that differ only in the last digits are counted
  (they occur only after merged transforms, largest 3.4e-13), not failed.
- Not in either random test: `Editor::setDocument`, a failed background save
  (`QUndoStack::resetClean`, ADR 0033), undo asked for while a macro is open, the eraser's or
  text tool's macro left open by an interrupted gesture.

Otherwise not covered:

- When copies of unsaved work are written and `Autosave::finishSave` (ADR 0033): read only; the
  random test checks `setSaved()`/`isModified()` on the editor, not the background save.
- What the page buffers show after undo and redo (the renderer), and anything on threads.
- `src/app/panels/pagelist.cpp`, `shapetool.cpp`, `highlightertool.cpp`: searched for pushes on
  the undo stack (the two tools push one `AddElementCommand` at the end of a gesture; the panel
  pushes nothing itself), not read through.
- `geometry.cpp` was read for NaN and zero-length cases (none crashes), not fuzzed.
- No static checker and no TSan run by me (other areas own those).
- By the verifier: F-036's wrong Paste after a Saved-list Copy could not be run, because the
  offscreen platform never reports that QInk owns the clipboard (the Copy Page form was run).
  The files in "Files read" were not all read again; the verifier read the lines each finding
  names, their callers, and the random test.

## Dropped after verification

None. F-037 and F-038 are kept as latent defects that no caller reaches at this commit (their
titles say so); F-039 is a duplicate of a part of F-018 and is for the main session to merge.
