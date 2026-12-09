// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CLIPBOARDFORMAT_H
#define CLIPBOARDFORMAT_H

#include "core/model/document.h"
#include "core/model/page.h"
#include "core/model/selection.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QImage>

#include <optional>

class QMimeData;

namespace QInkDoc
{

// What QInk puts on the system clipboard for another QInk, which may be another process: a page, or
// elements (strokes, text, pictures), as the XML of a one-page QInk document (Document::toQInkXml()),
// so that any QInk that opens the document version reads it. Other applications get a picture
// beside it.
namespace Clipboard
{

inline constexpr auto PageMime = "application/x-qink-page";

// The page, and a picture of it at 72 dpi; the caller owns the data (QClipboard takes it).
QMimeData *pageData(const Page &page);
// The first page of the data's QInk page, or nothing when it holds none or one QInk cannot read.
// Its PDF, if it shows one, is the one known if any (as in the document it is pasted into);
// otherwise it is read from the data, asking prompt for its password.
std::optional<Page> page(const QMimeData &data, const Pdf::PasswordPrompt &prompt = {}, const PdfLookup &known = {});

inline constexpr auto ElementsMime = "application/x-qink-elements";
// The longest side of a picture for other applications, in pixels.
inline constexpr int PictureMax = 4096;

// Elements as a one-page document as large as the box around them, moved so that the box's top
// left is the page's, and that document's XML with its pictures in it.
Document elementsDocument(const Selection &elements);
QByteArray elementsXml(const Selection &elements);
// The elements of such a document, as a selection with its box around them; nothing when it cannot
// be read or holds no elements.
std::optional<Selection> elements(QByteArrayView xml);
// The elements, and picture for other applications when it is not null; the caller owns the data.
QMimeData *elementsData(const Selection &elements, const QImage &picture);
std::optional<Selection> elements(const QMimeData &data);

}

}

#endif // CLIPBOARDFORMAT_H
