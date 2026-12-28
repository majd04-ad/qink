// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CANVASTOOLS_H
#define CANVASTOOLS_H

#include "app/canvas/tools/canvastool.h"
#include "app/canvas/tools/erasertool.h"
#include "app/canvas/tools/handtool.h"
#include "app/canvas/tools/highlightertool.h"
#include "app/canvas/tools/pentool.h"
#include "app/canvas/tools/selecttool.h"
#include "app/canvas/tools/shapetool.h"
#include "app/canvas/tools/texttool.h"

#include <QCursor>

class QWidget;

// The canvas's tools, one of each, and their cursors. Which of them is in use is the canvas's to say.
class CanvasTools
{
public:
    // canvas: the widget the text tool's editor opens on.
    CanvasTools(ToolHost &host, QWidget *canvas);

    CanvasTool *tool(Tool tool);
    QCursor cursor(Tool tool) const;
    // The cursor of the pen, the highlighter and the rectangle.
    void setPenCursor(const QCursor &cursor);

    TextTool &text();
    const TextTool &text() const;
    // Moves, rotates and resizes the selection shown; no tool to choose.
    SelectionTransformTool &selectionTransform();

    // Whether it is the pen or the highlighter.
    bool isWritingTool(const CanvasTool *tool) const;
    // Whether it draws on the pages' pictures: the hand and the erasers draw nothing on them.
    bool paintsOnPages(const CanvasTool *tool) const;
    // Whether either eraser is at work.
    bool isErasing() const;

private:
    PenTool m_penTool;
    HighlighterTool m_highlighterTool;
    HandTool m_handTool;
    EraserTool m_eraserTool;
    EraserTool m_strokeEraserTool;
    ShapeTool m_lineTool;
    ShapeTool m_arrowTool;
    ShapeTool m_doubleArrowTool;
    ShapeTool m_rectTool;
    ShapeTool m_squareTool;
    ShapeTool m_ellipseTool;
    ShapeTool m_circleTool;
    ShapeTool m_triangleTool;
    ShapeTool m_rightTriangleTool;
    ShapeTool m_polygonTool;
    ShapeTool m_axesTool;
    SelectTool m_selectTool;
    SelectTool m_rectSelectTool;
    SelectionTransformTool m_selectionTransformTool;
    TextTool m_textTool;

    QCursor m_penCursor;
    QCursor m_circleCursor;
    QCursor m_rulerCursor;
    QCursor m_eraserCursor;
    QCursor m_strokeEraserCursor;
};

#endif // CANVASTOOLS_H
