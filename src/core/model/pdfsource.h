// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PDFSOURCE_H
#define PDFSOURCE_H

#include <QByteArray>
#include <QString>

#include <memory>

namespace QInkDoc
{

// One PDF, as it came: shared by the pages drawn on it, and never changed, so that it can be shared
// between threads. A document holds any number of them, each its own entry of a .qink container.
struct PdfSource {
    QByteArray data;
    // "pdfs/" and the SHA-256 of data in hex, ".pdf": the same PDF has the same name everywhere.
    QString entryName;
    // The file it came from, for the names of exports; empty when not known.
    QString originalName;
    // The password it opened with, for this session only: never written anywhere.
    QByteArray password;
    // Its pages, as counted when it was opened; 0 when not known.
    int pageCount = 0;
};

using PdfRef = std::shared_ptr<const PdfSource>;

// The name of a PDF in a .qink container.
QString pdfEntryName(const QByteArray &data);

// A source of these bytes, named by their hash.
PdfRef makePdfSource(QByteArray data, QString originalName, QByteArray password, int pageCount = 0);

}

#endif // PDFSOURCE_H
