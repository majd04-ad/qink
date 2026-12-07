// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/clipboardformat.h"
#include "core/model/document.h"

#include <QImage>
#include <QMimeData>
#include <QPainter>

namespace QInkDoc::Clipboard
{

namespace
{

QString pageMime()
{
    return QString::fromLatin1(PageMime);
}

// The page as it is printed, one pixel a point.
QImage picture(const Page &page)
{
    Page drawn(page);
    QImage image(drawn.pixelWidth(1.0), drawn.pixelHeight(1.0), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    drawn.paintBackground(painter, 1.0);
    drawn.paint(painter, 1.0);
    return image;
}

}

QMimeData *pageData(const Page &page)
{
    Document document;
    document.pages = {page};
    auto *data = new QMimeData;
    data->setData(pageMime(), document.toQInkXml());
    data->setImageData(picture(page));
    return data;
}

std::optional<Page> page(const QMimeData &data)
{
    if (!data.hasFormat(pageMime())) {
        return std::nullopt;
    }
    Document document;
    if (!document.fromQInkXml(data.data(pageMime()), QStringLiteral("the clipboard"))) {
        return std::nullopt;
    }
    return document.pages.front();
}

}
