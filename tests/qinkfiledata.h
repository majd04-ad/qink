// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef QINKFILEDATA_H
#define QINKFILEDATA_H

#include "core/model/document.h"

#include <QBuffer>
#include <QByteArray>

#include <optional>

// The bytes of the .qink file Document::writeQInkFile writes, or std::nullopt.
inline std::optional<QByteArray> qinkFileData(const QInkDoc::Document &document,
                                              QInkDoc::PdfStorage storage = QInkDoc::PdfStorage::Inside,
                                              QInkDoc::PdfEntries *beside = nullptr,
                                              QInkDoc::LoadProgress *progress = nullptr)
{
    QBuffer file;
    file.open(QIODevice::WriteOnly);
    return document.writeQInkFile(file, storage, beside, progress) ? std::optional(file.data()) : std::nullopt;
}

#endif // QINKFILEDATA_H
