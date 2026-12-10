// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/model/pdfsource.h"

#include <QCryptographicHash>

namespace QInkDoc
{

QString pdfEntryName(const QByteArray &data)
{
    return QStringLiteral("pdfs/") + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex()) + QStringLiteral(".pdf");
}

PdfRef makePdfSource(QByteArray data, QString originalName, QByteArray password, int pageCount)
{
    auto source = std::make_shared<PdfSource>();
    source->entryName = pdfEntryName(data);
    source->data = std::move(data);
    source->originalName = std::move(originalName);
    source->password = std::move(password);
    source->pageCount = pageCount;
    return source;
}

}
