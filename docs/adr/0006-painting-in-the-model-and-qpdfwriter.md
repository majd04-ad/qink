# 6. Painting stays in the document model; PDF export uses QPdfWriter

- Status: Accepted; PDFs are exported by `core/formats/pdfexport` with qpdf
  since ADR 0034, on a thread since ADR 0041
- Date: 2026-12-04

## Context

ADR 0004 noted that `MrWriterCore` links Qt Gui and Qt PrintSupport because
the model paints itself and exports PDF. Two ways to shrink that were
considered:

- Move painting (`Element::paint` and its overrides, `Page::paint`,
  `Document::exportPDF`) out of the model into the application.
- Replace the one use of Qt PrintSupport.

Moving painting out would not remove Qt Gui from the core. The model's own
data types come from Qt Gui (`QColor`, `QPolygonF`, `QTransform`, `QImage`,
and `QFont`/`QFontMetricsF`, which text needs for its bounding box). It
would touch every element class and the overlay pixmap pipeline built on
them, with no change visible to users.

Qt PrintSupport was used only by `Document::exportPDF`, through a `QPrinter`
in PDF mode. `QPdfWriter`, part of Qt Gui, uses the same PDF engine.

## Decision

- Painting stays in the document model.
- `Document::exportPDF` writes PDFs with `QPdfWriter` at 72 dpi without
  margins, as the `QPrinter` code did, so pages are painted at zoom 1 in
  PostScript points.
- Qt PrintSupport is no longer a dependency.

## Consequences

- One Qt module less to build against and to ship.
- A test (`exportPdfWritesEveryPage`) pins the exported page count, page
  sizes, background fills and stroke coordinates. Before the switch, a
  sample export from both versions was compared: the page content streams
  were identical; only the timestamps and the random document ID differed.
- `MrWriterCore` still needs Qt Gui, and tests that paint need a Qt
  platform plugin (the tests use `offscreen`).
