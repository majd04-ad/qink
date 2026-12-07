// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CLIPBOARDFORMAT_H
#define CLIPBOARDFORMAT_H

#include "core/model/page.h"

#include <QByteArray>

#include <optional>

class QMimeData;

namespace QInkDoc
{

// What QInk puts on the system clipboard for another QInk, which may be another process: a page,
// as the XML of a one-page QInk document (Document::toQInkXml()), so that any QInk that opens the
// document version reads it. Other applications get a picture beside it.
namespace Clipboard
{

inline constexpr auto PageMime = "application/x-qink-page";

// The page, and a picture of it at 72 dpi; the caller owns the data (QClipboard takes it).
QMimeData *pageData(const Page &page);
// The first page of the data's QInk page, or nothing when it holds none or one QInk cannot read.
std::optional<Page> page(const QMimeData &data);

}

}

#endif // CLIPBOARDFORMAT_H
