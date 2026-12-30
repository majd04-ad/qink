// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/picturedrops.h"
#include "app/canvas/pengestures.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/logging.h"
#include "core/model/image.h"
#include "core/model/selection.h"

#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QMimeData>
#include <QTransform>
#include <QUrl>

#include <optional>

namespace
{

// The picture of a drop, lying at the page's origin: its one file, or the picture itself where there
// is no file or it is none; std::nullopt if it cannot be read.
std::optional<QInkDoc::Image> droppedPicture(const QMimeData &data, std::optional<QSize> &madeSmallerFrom)
{
    constexpr qint64 LargestFile = qint64(512) << 20; // no picture of a size a document holds needs more
    using Loaded = QInkDoc::Image::Loaded;
    QInkDoc::Image image(QPointF(0, 0));
    if (data.hasUrls() && data.urls().size() == 1) {
        QFile file(data.urls().at(0).toLocalFile());
        if (file.size() <= LargestFile && file.open(QIODevice::ReadOnly)) {
            const QByteArray content = file.readAll();
            const Loaded loaded = image.loadDropped(content); // a photo keeps its data, and is shown upright
            if (loaded == Loaded::MadeSmaller) {
                file.seek(0);
                madeSmallerFrom = QImageReader(&file).size();
            }
            if (loaded != Loaded::No) {
                return image;
            }
        }
    }
    const QImage pixels = data.hasImage() ? qvariant_cast<QImage>(data.imageData()) : QImage();
    if (pixels.isNull()) {
        return std::nullopt;
    }
    image.m_image = QInkDoc::Image::fitted(pixels);
    if (!QInkDoc::Image::fits(pixels.size())) {
        madeSmallerFrom = pixels.size();
    }
    return image;
}

}

PictureDrops::PictureDrops(Widget &canvas, PenGestures &gestures)
    : m_canvas(canvas)
    , m_gestures(gestures)
{
}

void PictureDrops::enter(QDragEnterEvent *event)
{
    qCDebug(lcUi) << "Drag entered with formats" << event->mimeData()->formats();
    if (m_canvas.currentState() == CanvasState::TEXTING) {
        return; // as for a paste
    }
    if (event->mimeData()->hasImage()) {
        event->acceptProposedAction();
    }
    if (event->mimeData()->hasUrls() && event->mimeData()->urls().size() == 1) {
        QString filename = event->mimeData()->urls().at(0).toLocalFile();
        QFileInfo fileInfo(filename);
        auto supportedImageFormats = QImageReader::supportedImageFormats();
        auto suffix = fileInfo.suffix();
        bool imageFormatSupported = false;
        for (auto imageFormat : supportedImageFormats) {
            if (suffix.compare(imageFormat, Qt::CaseInsensitive) == 0) {
                imageFormatSupported = true;
            }
        }
        if (imageFormatSupported) {
            qCDebug(lcUi) << "Dragged file" << filename << "is a supported image";
            event->acceptProposedAction();
        }
    }
}

void PictureDrops::move(QDragMoveEvent *event)
{
    // Beside the pages nothing can be dropped.
    event->setAccepted(m_canvas.canvasRect().contains(event->position().toPoint()));
}

void PictureDrops::drop(QDropEvent *event)
{
    qCDebug(lcUi) << "Drop with formats" << event->mimeData()->formats();
    if (m_canvas.currentState() == CanvasState::TEXTING) {
        return;
    }
    if (event->mimeData()->hasImage() || (event->mimeData()->hasUrls() && event->mimeData()->urls().size() == 1)) {
        // Read before anything changes: what is no picture leaves all as it is.
        std::optional<QSize> madeSmallerFrom;
        const std::optional<QInkDoc::Image> dropped = droppedPicture(*event->mimeData(), madeSmallerFrom);
        if (!dropped) {
            const QList<QUrl> urls = event->mimeData()->urls();
            emit pictureUnreadable(urls.size() == 1 ? urls.first().fileName() : QString());
            return;
        }
        m_gestures.end();
        m_canvas.letGoSelection();

        const QPoint mousePos = m_canvas.fromView(event->position()).toPoint(); // the canvas lies where the view does
        auto pageNum = m_canvas.pageLayout().pageAt(mousePos.y());
        const QPointF pagePos = m_canvas.pageLayout().toPage(mousePos, pageNum);

        // add image as selection
        QInkDoc::Selection tmpSelection;
        tmpSelection.appendElement(dropped->clone());
        tmpSelection.setPageNum(pageNum);

        // At half its size, with its middle where it was dropped.
        constexpr qreal Scale = 0.5;
        const QSizeF size = dropped->boundingRect().size() * Scale; // upright, as it is shown
        QPointF topLeft = pagePos - QPointF(size.width(), size.height()) / 2.0;
        if (m_canvas.snappingToGrid()) {
            topLeft = m_canvas.pagePosToGrid(topLeft);
        }

        tmpSelection.transform(QTransform::fromScale(Scale, Scale) * QTransform::fromTranslate(topLeft.x(), topLeft.y()), pageNum);
        const QInkDoc::Page &page = m_canvas.editor().document().pages.at(pageNum);
        const QPointF back = tmpSelection.offsetOntoPage(QSizeF(page.width(), page.height()));
        tmpSelection.transform(QTransform::fromTranslate(back.x(), back.y()), pageNum);

        tmpSelection.finalize();

        m_canvas.editor().undoStack().beginMacro("Drop image");
        PasteCommand *pasteCommand = new PasteCommand(&m_canvas.editor(), tmpSelection);
        m_canvas.editor().undoStack().push(pasteCommand);
        m_canvas.editor().undoStack().endMacro();

        m_canvas.updateCanvas();

        event->acceptProposedAction();
        if (madeSmallerFrom) {
            emit pictureMadeSmaller(*madeSmallerFrom, dropped->m_image.size());
        }
    }
}
