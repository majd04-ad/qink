// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/clipboardformat.h"
#include "core/formats/pdfreader.h"
#include "core/model/document.h"
#include "core/model/element.h"

#include <QImage>
#include <QMimeData>
#include <QPainter>

#include <algorithm>

namespace QInkDoc::Clipboard
{

namespace
{

QString pageMime()
{
    return QString::fromLatin1(PageMime);
}

// The page as it is printed, one pixel a point, but no side longer than PictureMax.
QImage picture(const Page &page)
{
    Page drawn(page);
    const qreal zoom = std::min(1.0, PictureMax / std::max({page.width(), page.height(), 1.0}));
    QImage image(drawn.pixelWidth(zoom), drawn.pixelHeight(zoom), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    drawn.paintBackground(painter, zoom);
    // Its PDF page, drawn here and now: Copy Page is rare, and never while the pen is at work.
    if (drawn.hasPdf()) {
        const QImage pdf = Pdf::Reader(drawn.pdf()).render(drawn.pdfPage(), image.size());
        if (!pdf.isNull()) {
            painter.drawImage(QPointF(0, 0), pdf);
        }
    }
    drawn.paint(painter, zoom);
    return image;
}

}

QMimeData *pageData(const Page &page)
{
    Document document;
    document.pages.clear();
    document.pages.push_back(page);
    auto *data = new QMimeData;
    data->setData(pageMime(), document.toQInkXml());
    data->setImageData(picture(page));
    return data;
}

Document elementsDocument(const Selection &elements)
{
    QRectF box;
    for (const auto &element : elements.elements()) {
        box = box.united(element->boundingRect());
    }
    Page page;
    page.setWidth(std::max(1.0, box.width()));
    page.setHeight(std::max(1.0, box.height()));
    for (const auto &element : elements.elements()) {
        std::unique_ptr<Element> moved = element->clone();
        moved->transform(QTransform::fromTranslate(-box.left(), -box.top()));
        page.appendElement(std::move(moved));
    }
    Document document;
    document.pages.clear();
    document.pages.push_back(page);
    return document;
}

QByteArray elementsXml(const Selection &elements)
{
    return elementsDocument(elements).toQInkXml();
}

std::optional<Selection> elements(QByteArrayView xml)
{
    Document document;
    if (!document.fromQInkXml(xml.toByteArray(), QStringLiteral("the clipboard")) || document.pages.front().elements().empty()) {
        return std::nullopt;
    }
    Selection selection;
    selection.appendElements(document.pages.front().elements());
    selection.turnBoxToElements();
    selection.finalize();
    return selection;
}

QMimeData *elementsData(const Selection &elements, const QImage &picture)
{
    auto *data = new QMimeData;
    data->setData(QString::fromLatin1(ElementsMime), elementsXml(elements));
    if (!picture.isNull()) {
        data->setImageData(picture);
    }
    return data;
}

std::optional<Selection> elements(const QMimeData &data)
{
    const QString mime = QString::fromLatin1(ElementsMime);
    return data.hasFormat(mime) ? elements(data.data(mime)) : std::nullopt;
}

std::optional<Page> page(const QMimeData &data, const Pdf::PasswordPrompt &prompt, const PdfLookup &known)
{
    if (!data.hasFormat(pageMime())) {
        return std::nullopt;
    }
    Document document;
    if (!document.fromQInkXml(data.data(pageMime()), QStringLiteral("the clipboard"), {}, prompt, known)) {
        return std::nullopt;
    }
    return document.pages.front();
}

}
