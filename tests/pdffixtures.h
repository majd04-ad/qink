// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PDFFIXTURES_H
#define PDFFIXTURES_H

#include <QByteArray>
#include <QRectF>
#include <QSizeF>
#include <QString>

#include <vector>

// PDFs made in the tests with qpdf, the same on every system: shapes are filled rectangles and text
// uses the standard Helvetica font, not embedded, so poppler draws the shapes and finds the text
// without any font installed (Windows CI has none).
namespace PdfFixtures
{

// One page. Everything is in PDF points, from the bottom left corner of the media box.
struct Spec {
    QSizeF size{200, 300};
    int rotate = 0; // the page's /Rotate
    QRectF cropBox; // none when empty
    QRectF redSquare; // filled red; none when empty
    QString text; // at (20, 20), 12 points; none when empty
    QRectF annotation; // a square annotation filled green by its appearance; none when empty
    QByteArray lastOfContent; // PDF operators the page's drawing ends with, such as a matrix never undone
    qsizetype padding = 0; // bytes of a stream the page names but never shows, which do not compress
};

// How a PDF given a password is encrypted: AES-256 (PDF 2.0, passwords in UTF-8), or AES-128 (PDF
// 1.6, passwords in Latin-1).
enum class Encryption {
    Aes256,
    Aes128
};

// A PDF of these pages; encrypted (user and owner password the same) when a password is given.
QByteArray pages(const std::vector<Spec> &specs, const QByteArray &password = {}, Encryption encryption = Encryption::Aes256);

// Writes data to a file; false if it cannot.
bool write(const QString &fileName, const QByteArray &data);

}

#endif // PDFFIXTURES_H
