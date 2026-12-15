// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PDFEXPORT_P_H
#define PDFEXPORT_P_H

// The parts of the PDF export the tests reach: not for the rest of QInk.

#include <QByteArray>

#include <cstddef>
#include <optional>

namespace QInkDoc
{
class Document;
}

namespace QInkDoc::PdfExport
{

// The notes: one PDF page per document page, at 72 dpi and without margins, so that painter
// coordinates are points and pages are painted at zoom 1. A page showing a PDF page gets its
// elements only: its paper is the PDF page under them.
std::optional<QByteArray> notesOf(const Document &document);

// Whether the notes are laid over PDF pages as Qt compressed them (the default), or decoded and
// compressed again by qpdf as before (tests compare the two).
void setRawNotesForTests(bool raw);

// How many pages the notes are drawn in a piece of, each on a thread of its own (0: the default).
void setPagesPerPieceForTests(size_t pages);

} // namespace QInkDoc::PdfExport

#endif // PDFEXPORT_P_H
