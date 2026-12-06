// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TOOLOVERLAY_H
#define TOOLOVERLAY_H

#include "app/canvas/pagerenderer.h"

#include <QPixmap>
#include <QRectF>

#include <vector>

class QPainter;

// A see-through layer over a page, on which a tool shows its gesture while it is under way, such as
// a highlight being drawn or a shape being dragged out. It is as large as the page's buffer, at its
// display scale, so that the tool paints on it in page coordinates. Making one can still take up to
// about 2 ms (see PageRenderer::emptyOverlay), and drawing on a new one takes memory from the system
// as it goes, so the canvas keeps one ready while a tool that uses it is chosen, and a gesture
// clears only the parts it drew on: the overlay's squares of TileSize pixels it reached into,
// noted as it draws at a cost that does not grow with what it drew before.
class ToolOverlay
{
public:
    // Makes the overlay fit pageNum's buffer: kept when it is of its size and display scale, made
    // anew and empty otherwise. Nothing changes while the page has no buffer.
    void fit(const PageRenderer &renderer, size_t pageNum);
    // Lets go of the overlay and its memory.
    void drop();

    // Gets region (in the overlay's coordinates) ready to be painted over by painter, which paints
    // on pixmap(): grows it to whole pixels of the overlay, so that no pixel is cleared only in part
    // and then drawn over, darker; clears it; clips painter to it; and notes it as drawn on.
    // Returns the grown region.
    QRectF clearForPainting(QPainter &painter, const QRectF &region);
    // Notes region (in the overlay's coordinates) as drawn on, to be cleared by clearDrawn(), for
    // painting where nothing is drawn.
    void markDrawn(const QRectF &region);
    // Clears the parts drawn on since they were last cleared.
    void clearDrawn();

    QPixmap &pixmap();

    // The side of the squares in which drawn parts are noted, in pixels of the overlay.
    static constexpr int TileSize = 64;

private:
    // A region in whole pixels of the overlay, which covers it.
    QRect toDevice(const QRectF &region) const;
    // Notes the squares a rectangle in pixels of the overlay reaches into as drawn on.
    void markTiles(const QRect &device);

    QPixmap m_pixmap;
    int m_columns = 0; // of squares, across the overlay
    int m_rows = 0;
    std::vector<bool> m_tileDrawn; // by row, then column
    std::vector<int> m_drawnTiles; // their numbers, each once
};

#endif // TOOLOVERLAY_H
