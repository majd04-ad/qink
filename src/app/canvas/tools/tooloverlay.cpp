// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/tooloverlay.h"

#include <QPainter>

void ToolOverlay::fit(const PageRenderer &renderer, size_t pageNum)
{
    const std::vector<QPixmap> &buffers = renderer.buffers();
    if (pageNum >= buffers.size() || buffers.at(pageNum).isNull()) {
        return;
    }
    const QPixmap &buffer = buffers.at(pageNum);
    if (m_pixmap.size() == buffer.size() && m_pixmap.devicePixelRatio() == buffer.devicePixelRatio()) {
        return;
    }
    drop(); // first, so that the old and the new one are not both held
    m_pixmap = renderer.emptyOverlay(pageNum);
}

void ToolOverlay::drop()
{
    m_pixmap = QPixmap();
    m_drawn = QRectF();
}

QRectF ToolOverlay::clearForPainting(QPainter &painter, const QRectF &region)
{
    // At a display scale such as 125% a logical pixel's edge falls inside a device pixel.
    const qreal dpr = m_pixmap.devicePixelRatio();
    const QRect device = QRectF(region.topLeft() * dpr, region.size() * dpr).toAlignedRect();
    const QRectF aligned(QPointF(device.topLeft()) / dpr, QSizeF(device.size()) / dpr);
    m_drawn |= aligned;
    painter.setClipRect(aligned);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(aligned, Qt::transparent); // without antialiasing: every pixel cleared whole
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    return aligned;
}

void ToolOverlay::clearDrawn()
{
    if (m_drawn.isEmpty()) {
        return;
    }
    QPainter painter(&m_pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(m_drawn, Qt::transparent);
    painter.end();
    m_drawn = QRectF();
}

QRectF ToolOverlay::drawn() const
{
    return m_drawn;
}

QPixmap &ToolOverlay::pixmap()
{
    return m_pixmap;
}

const QPixmap &ToolOverlay::pixmap() const
{
    return m_pixmap;
}
