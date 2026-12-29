// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// PDF files for the tests that open them in a window.

#ifndef PDFFILES_H
#define PDFFILES_H

#include "pdffixtures.h"

#include <QByteArray>
#include <QRectF>
#include <QSizeF>
#include <QString>
#include <QTemporaryDir>

#include <vector>

inline PdfFixtures::Spec pdfPageOf(QSizeF size)
{
    PdfFixtures::Spec spec;
    spec.size = size;
    return spec;
}

// A PDF of pages of these sizes, written into dir; its path.
inline QString pdfFile(const QTemporaryDir &dir, const QString &name, const std::vector<QSizeF> &sizes, const QByteArray &password = {})
{
    std::vector<PdfFixtures::Spec> specs;
    for (const QSizeF &size : sizes) {
        specs.push_back(pdfPageOf(size));
    }
    const QString fileName = dir.filePath(name);
    if (!PdfFixtures::write(fileName, PdfFixtures::pages(specs, password))) {
        qFatal("cannot write the PDF");
    }
    return fileName;
}

// A PDF with a red square whose centre is at (40, 80) from the top left of its 200 by 300 page.
inline QString redSquarePdf(const QTemporaryDir &dir, const QString &name = QStringLiteral("red.pdf"), int pages = 1)
{
    PdfFixtures::Spec spec;
    spec.size = QSizeF(200, 300);
    spec.redSquare = QRectF(20, 200, 40, 40);
    const QString fileName = dir.filePath(name);
    if (!PdfFixtures::write(fileName, PdfFixtures::pages(std::vector<PdfFixtures::Spec>(size_t(pages), spec)))) {
        qFatal("cannot write the PDF");
    }
    return fileName;
}

#endif // PDFFILES_H
