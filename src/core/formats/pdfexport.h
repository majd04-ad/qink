// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PDFEXPORT_H
#define PDFEXPORT_H

#include <QString>

namespace QInkDoc
{

class Document;

// Exporting a document as a PDF: one PDF page per page, at the page's size in points. A page
// showing a PDF page is that page as it is, text, links and annotations kept, with the notes laid
// over it; any other page is its paper and notes. Made with QPdfWriter and qpdf.
namespace PdfExport
{

// Writes the export to fileName, replacing it only once complete (fileName may be the very PDF
// a page shows: its bytes are in the document). Exported from a protected PDF, the export is
// protected as it is. False, with a message in error if given, when it cannot be written.
bool write(const Document &document, const QString &fileName, QString *error = nullptr);

}

}

#endif // PDFEXPORT_H
