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
    void cancel(const ToolEvent &event) override;
    // Keeps the stroke drawn so far, and goes on with a new stroke from the pen's next position.
    void aboutToZoom() override;

private:
    // Starts a stroke where the pen is, as when it goes down.
    void startAt(const ToolEvent &event);
    // Adds the stroke drawn, all its parts, to the document as one undo step.
    void commitStroke();
    QRectF pageRect(size_t pageNum) const;
    // For a pen put down off the pages: the first page the pen's move from one position to the
    // other enters, if any, becomes the page the stroke is drawn on.
    bool choosePage(QPointF fromMousePos, QPointF toMousePos);
    void startStrokePart(QPointF pagePos, qreal pressure);
    void finishStrokePart();
    // Repaints the canvas where the stroke goes through points of it, at most this hard pressed.
    void repaint(const QRectF &points, qreal pressure);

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
    qreal m_dashOffset = 0.0; // where its line pattern is at its end
    std::vector<QInkDoc::Stroke> m_finishedStrokes;
    // After a zoom, the pen's next position starts a new stroke.
    bool m_startAtNextMove = false;
};

#endif // PENTOOL_H
