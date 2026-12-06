// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef TOOLOVERLAY_H
#define TOOLOVERLAY_H

#include "app/canvas/pagerenderer.h"

#include <QPixmap>
#include <QRectF>

class QPainter;

// A see-through layer over a page, on which a tool shows its gesture while it is under way, such as
// a highlight being drawn or a shape being dragged out. It is as large as the page's buffer, at its
// display scale, so that the tool paints on it in page coordinates. Making one can still take up to
// about 2 ms (see PageRenderer::emptyOverlay), and drawing on a new one takes memory from the system
// as it goes, so the canvas keeps one ready while a tool that uses it is chosen, and a gesture
// clears only the parts it drew on.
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
    // Clears the parts drawn on since they were last cleared.
    void clearDrawn();
    // The parts drawn on since they were last cleared, as one rectangle in the overlay's
    // coordinates; empty when there are none.
    QRectF drawn() const;

    QPixmap &pixmap();

private:
    QPixmap m_pixmap;
    QRectF m_drawn;
};

#endif // TOOLOVERLAY_H
