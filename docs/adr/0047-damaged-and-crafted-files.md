# 47. Damaged and crafted files: put right what can be, refuse the rest at once

- Status: Accepted
- Date: 2026-12-23
- Amends: ADR 0035 (Cancel was heeded between pages only), ADR 0036 (what
  the estimate counts)

## Context

- One stroke with a pressure too few made its whole document unreadable.
  Importing a `.xoj` could put such strokes into the document, and saving
  wrote them: the next open failed, and the recovery copies too.
- `nan`, `inf` and `1e308` were read as numbers and saved again. A page
  could have any size, and a visible page is drawn whole: 200 bytes could
  take gigabytes or end the program.
- Qt's XML reader compares each attribute of a tag with all before it. A
  file of 450 KB kept every window waiting for 97 seconds, and Cancel only
  hid the dialog. Elements nested inside a text make it call itself, until
  the stack ends.
- The memory estimate went by the length of the XML. `<text/>` is 7 bytes
  and becomes an object of 260.

## Decision

**What can be used is opened.** A number that cannot be used is put right,
or its point is left out; a text or picture whose place cannot be used
lies at the page's corner. `docs/file-format.md` says what becomes of
each. The user is told, and Save is Save As, as for a file from a newer
version (ADR 0045), so the damaged file stays. One way of reading numbers
(`NumberText::read`) serves all formats: finite, and at most 10^7 either
way, which still fits an `int` at any zoom.

**What is written can be read.** The writer gives each point one pressure
and leaves out strokes without points, whatever the document holds.

**A page's side is 1 to 14,400 points**, the 200 inches of the PDF
specification. A PDF with a longer page is refused with a message, as a
page of another size than its PDF's would put notes in the wrong place.

**The shape of the XML is checked before Qt reads it** (`XmlBounds`): at
most 64 attributes on a tag, 16 namespaces in the document, 64 elements in
one another, no document type declaration, and an encoding in which tags
can be told. The check goes through the bytes once and skips over text and
values, so it takes next to no time. QInk's own files have ten
attributes, no namespaces and are five deep.

**Pages and elements count towards the memory estimate** at 400 bytes
each, where that is more than 7 times the XML. In written notes it never
is. QInk also asks before opening a document that needs more memory than
1 GiB of XML would.

**Cancel is heeded at each element.** Where stopping still takes half a
second, the window says "Stopping…" until it takes input again.

**A dotted paper has at most 2 million dots on a page**: closer dots are
drawn further apart.

Set aside:

- Refusing every damaged file: one bad number would cost a notebook.
- Repairing without a word, or saving over the file: what was left out
  would be gone for good.
- Leaving the reading thread to itself after a Cancel: it would go on
  using a processor and memory for as long as the file asks.
- A higher factor than 7 for all: it would ask about ordinary documents.
- Longer pages: they need a canvas that draws only the part in view.

## Consequences

- A document with a page over 5 m, from a PDF or a `.xopp`, now opens with
  that page cut to 5 m. What lies beyond it is kept, outside the page.
- XML with a document type declaration no longer opens. Neither QInk nor
  Xournal++ writes one.
- A later version of the format has to keep to these bounds.
- Tests: `tst_damagedfiles`; `tst_commands` (what the window says).
