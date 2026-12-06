// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PENTOOL_H
#define PENTOOL_H

#include "app/canvas/tools/canvastool.h"
#include "core/model/stroke.h"

#include <vector>

// Draws strokes with the pen's pressure. A stroke stays on the page it starts on: it is drawn
// straight onto that page's buffer, and each move asks the canvas to show the part it drew, which
// Qt does at the next repaint the screen allows.
class PenTool : public CanvasTool
{
public:
    explicit PenTool(ToolHost &host);

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;

private:
    QRectF pageRect(size_t pageNum) const;
    // For a pen put down off the pages: the first page the pen's move from one position to the
    // other enters, if any, becomes the page the stroke is drawn on.
    bool choosePage(QPointF fromMousePos, QPointF toMousePos);
    void startStrokePart(QPointF pagePos, qreal pressure);
    void finishStrokePart();

    ToolHost &m_host;
    bool m_drawing = false;
    size_t m_pageNum = 0;
    // Whether m_pageNum is settled: a pen put down off the pages has no page until it moves onto
    // one.
    bool m_pageChosen = false;
    // Whether the pen is on the stroke's page, the pen's previous position and pressure, and the
    // parts of the stroke that ended at the page edge.
    bool m_penOnPage = false;
    QPointF m_previousMousePos;
    qreal m_previousPressure = 0.0;
    QInkDoc::Stroke m_stroke;
    std::vector<QInkDoc::Stroke> m_finishedStrokes;
};

#endif // PENTOOL_H
