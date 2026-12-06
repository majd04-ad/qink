// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/tooloverlay.h"

#include <QPainter>

#include <algorithm>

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
    m_columns = (m_pixmap.width() + TileSize - 1) / TileSize;
    m_rows = (m_pixmap.height() + TileSize - 1) / TileSize;
    m_tileDrawn.assign(static_cast<size_t>(m_columns) * static_cast<size_t>(m_rows), false);
}

void ToolOverlay::drop()
{
    m_pixmap = QPixmap();
    m_columns = 0;
    m_rows = 0;
    m_tileDrawn.clear();
    m_drawnTiles.clear();
}

QRect ToolOverlay::toDevice(const QRectF &region) const
{
    const qreal dpr = m_pixmap.devicePixelRatio();
    return QRectF(region.topLeft() * dpr, region.size() * dpr).toAlignedRect();
}

void ToolOverlay::markDrawn(const QRectF &region)
{
    markTiles(toDevice(region));
}

void ToolOverlay::markTiles(const QRect &device)
{
    const QRect onOverlay = device & QRect(0, 0, m_columns * TileSize, m_rows * TileSize);
    if (onOverlay.isEmpty()) {
        return;
    }
    for (int row = onOverlay.top() / TileSize; row <= onOverlay.bottom() / TileSize; ++row) {
        for (int column = onOverlay.left() / TileSize; column <= onOverlay.right() / TileSize; ++column) {
            const int tile = row * m_columns + column;
            if (!m_tileDrawn[static_cast<size_t>(tile)]) {
                m_tileDrawn[static_cast<size_t>(tile)] = true;
                m_drawnTiles.push_back(tile);
            }
        }
    }
}

QRectF ToolOverlay::clearForPainting(QPainter &painter, const QRectF &region)
{
    // At a display scale such as 125% a logical pixel's edge falls inside a device pixel.
    const qreal dpr = m_pixmap.devicePixelRatio();
    const QRect device = toDevice(region);
    const QRectF aligned(QPointF(device.topLeft()) / dpr, QSizeF(device.size()) / dpr);
    markTiles(device);
    painter.setClipRect(aligned);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(aligned, Qt::transparent); // without antialiasing: every pixel cleared whole
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    return aligned;
}

void ToolOverlay::clearDrawn()
{
    if (m_drawnTiles.empty()) {
        return;
    }
    // Squares next to each other in a row are cleared as one rectangle.
    std::sort(m_drawnTiles.begin(), m_drawnTiles.end());
    const qreal dpr = m_pixmap.devicePixelRatio();
    QPainter painter(&m_pixmap);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    for (size_t i = 0; i < m_drawnTiles.size();) {
        const int first = m_drawnTiles[i];
        int last = first;
        while (i + 1 < m_drawnTiles.size() && m_drawnTiles[i + 1] == last + 1 && (last + 1) % m_columns != 0) {
            ++i;
            last = m_drawnTiles[i];
        }
        ++i;
        const QRect device((first % m_columns) * TileSize, (first / m_columns) * TileSize, (last - first + 1) * TileSize, TileSize);
        // In whole pixels, without antialiasing: every pixel cleared whole.
        painter.fillRect(QRectF(QPointF(device.topLeft()) / dpr, QSizeF(device.size()) / dpr), Qt::transparent);
    }
    painter.end();
    for (const int tile : m_drawnTiles) {
        m_tileDrawn[static_cast<size_t>(tile)] = false;
    }
    m_drawnTiles.clear();
}

QPixmap &ToolOverlay::pixmap()
{
    return m_pixmap;
}
