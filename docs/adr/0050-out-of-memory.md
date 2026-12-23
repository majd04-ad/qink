# 50. Running out of memory on a thread

- Status: Accepted
- Date: 2026-12-24

## Context

An allocation that fails throws `std::bad_alloc`. Thrown on a thread and not
caught there, it ends the whole program, so a file too large for the memory
left took every other window with it. Opening, exporting and saving a very
large document are where a big allocation is most likely to fail, and all of
them run on threads (ADR 0035, 0039, 0041, 0042). The limits of ADR 0036
estimate what a document needs; they do not know what else the computer is
doing.

## Decision

**Each piece of work on a thread catches it, and only that work is given up:**

- Opening and exporting (`BackgroundOpen`): a message says there is not enough
  memory for this file. Nothing was opened, or the old export is still there.
- Saving (`Recovery::Writer`): the message says so instead of only that the
  save failed. The file is as it was, and the document stays unsaved.
- A recovery copy: told as any copy that cannot be written.
- A page, or a PDF's page, being drawn: it keeps what it shows, or shows
  paper, and is logged.

`ReadThreads::run`, which reads and draws a document in pieces, hands what a
piece threw to the thread that asked, once no piece runs any more. Memory held
from C libraries (zlib, libzip) is let go by scope guards on the way out.

**The window's own thread is not covered.** Qt does not support exceptions
passing through its event loop, and an edit stopped half way could leave a
document that is wrong. There the program ends, as before, and the recovery
copy (ADR 0032) is what is left.

## Consequences

- Linux by default promises more memory than there is and ends a program that
  uses it. Only an allocation too large to promise fails there, so this helps
  with single huge ones, and more on Windows, on macOS and where memory is
  limited per program.
- poppler ends the program itself when it gets no memory. Nothing here can
  catch that.
- Work added to a thread later needs its own `catch`.
