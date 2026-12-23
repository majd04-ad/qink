# 4. Document model as a static library, with Qt Test unit tests

- Status: Accepted; the names changed with ADR 0008 (`QInkCore`, `QInkDoc`),
  the folders with ADR 0013
- Date: 2026-12-04

## Context

Upstream had no automated tests, and all sources compiled into a single
executable, so tests could not use the document code without the whole
GUI. The `.moj` and `.xoj` formats must stay backward compatible, which
needs tests that catch format changes.

## Decision

- Build the document model (`document`, `page`, `element`, `stroke`,
  `text`, `image`, `selection`, `mrdoc`, `tools`, `gzip`) as the
  `MrWriterCore` static library. The `MrWriter` application and the tests
  both link it.
- A static library, not a shared one: nothing outside this project uses
  the code, so a shared library would only add an install, symbol exports
  and an rpath.
- Write unit tests with Qt Test (part of Qt Base, so no new dependency),
  run by `ctest` and in CI. The `BUILD_TESTING` option (default on) turns
  them off.
- Start with the file formats: load the sample documents in `tests/data/`
  and round-trip `.moj` and `.xoj` files. These tests pin current behavior
  rather than fixing it.

## Consequences

- Changes to the file formats now fail a test.
- `MrWriterCore` still links Qt Gui and Qt PrintSupport, because the model
  paints itself and exports PDF. Separating painting from the model would be
  a larger refactor. (ADR 0006 keeps painting in the model and drops Qt
  PrintSupport.)
- The widgets, input handling and undo commands are not covered yet. (ADR 0007
  adds tests for the undo commands.)
