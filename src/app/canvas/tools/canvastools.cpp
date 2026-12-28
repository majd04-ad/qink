// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/canvastools.h"

#include <QBitmap>
#include <QPixmap>

CanvasTools::CanvasTools(ToolHost &host, QWidget *canvas)
    : m_penTool(host)
    , m_highlighterTool(host)
    , m_handTool(host)
    , m_eraserTool(host, EraserTool::Mode::Cut)
    , m_strokeEraserTool(host, EraserTool::Mode::WholeStrokes)
    , m_lineTool(host, Shape::Line)
    , m_arrowTool(host, Shape::Arrow)
    , m_doubleArrowTool(host, Shape::DoubleArrow)
    , m_rectTool(host, Shape::Rectangle)
    , m_squareTool(host, Shape::Square)
    , m_ellipseTool(host, Shape::Ellipse)
    , m_circleTool(host, Shape::Circle)
    , m_triangleTool(host, Shape::Triangle)
    , m_rightTriangleTool(host, Shape::RightTriangle)
    , m_polygonTool(host, Shape::Polygon)
    , m_axesTool(host, Shape::Axes)
    , m_selectTool(host, SelectTool::Shape::Lasso)
    , m_rectSelectTool(host, SelectTool::Shape::Rectangle)
    , m_selectionTransformTool(host)
    , m_textTool(host, canvas)
{
    // The pen cursor image has an alpha channel, so unlike the 1-bit cursors below it needs no mask.
    QPixmap penCursorBitmap = QPixmap(":/images/penCursor3.png");
    m_penCursor = QCursor(penCursorBitmap, -1, -1);

    QPixmap circleCursorBitmap = QPixmap(":/images/circleCursor.png");
    QPixmap circleCursorMask = QPixmap(":/images/circleCursorMask.png");
    circleCursorBitmap.setMask(QBitmap::fromPixmap(circleCursorMask));
    m_circleCursor = QCursor(circleCursorBitmap, -1, -1);

    QPixmap rulerCursorBitmap = QPixmap(":/images/rulerCursor.png");
    QPixmap rulerCursorMask = QPixmap(":/images/rulerCursorMask.png");
    rulerCursorBitmap.setMask(QBitmap::fromPixmap(rulerCursorMask));
    m_rulerCursor = QCursor(rulerCursorBitmap, -1, -1);

    QPixmap eraserCursorBitmap = QPixmap(":/images/eraserCursor.png");
    QPixmap eraserCursorMask = QPixmap(":/images/eraserCursorMask.png");
    eraserCursorBitmap.setMask(QBitmap::fromPixmap(eraserCursorMask));
    m_eraserCursor = QCursor(eraserCursorBitmap, -1, -1);

    QPixmap strokeEraserCursorBitmap = QPixmap(":/images/strokeEraserCursor.png");
    QPixmap strokeEraserCursorMask = QPixmap(":/images/strokeEraserCursorMask.png");
    strokeEraserCursorBitmap.setMask(QBitmap::fromPixmap(strokeEraserCursorMask));
    m_strokeEraserCursor = QCursor(strokeEraserCursorBitmap, -1, -1);
}

CanvasTool *CanvasTools::tool(Tool tool)
{
    switch (tool) {
    case Tool::PEN:
        return &m_penTool;
    case Tool::HIGHLIGHTER:
        return &m_highlighterTool;
    case Tool::LINE:
        return &m_lineTool;
    case Tool::ARROW:
        return &m_arrowTool;
    case Tool::DOUBLE_ARROW:
        return &m_doubleArrowTool;
    case Tool::RECT:
        return &m_rectTool;
    case Tool::SQUARE:
        return &m_squareTool;
    case Tool::ELLIPSE:
        return &m_ellipseTool;
    case Tool::CIRCLE:
        return &m_circleTool;
    case Tool::TRIANGLE:
        return &m_triangleTool;
    case Tool::RIGHT_TRIANGLE:
        return &m_rightTriangleTool;
    case Tool::POLYGON:
        return &m_polygonTool;
    case Tool::AXES:
        return &m_axesTool;
    case Tool::TEXT:
        return &m_textTool;
    case Tool::ERASER:
        return &m_eraserTool;
    case Tool::STROKE_ERASER:
        return &m_strokeEraserTool;
    case Tool::SELECT:
        return &m_selectTool;
    case Tool::RECT_SELECT:
        return &m_rectSelectTool;
    case Tool::HAND:
        return &m_handTool;
    }
    return &m_penTool;
}

QCursor CanvasTools::cursor(Tool tool) const
{
    switch (tool) {
    case Tool::PEN:
    case Tool::HIGHLIGHTER:
    case Tool::RECT: // todo: a rectangle cursor
        return m_penCursor;
    case Tool::LINE:
    case Tool::ARROW:
    case Tool::DOUBLE_ARROW:
    case Tool::SQUARE:
    case Tool::ELLIPSE:
    case Tool::TRIANGLE:
    case Tool::RIGHT_TRIANGLE:
    case Tool::POLYGON:
    case Tool::AXES:
        return m_rulerCursor;
    case Tool::CIRCLE:
        return m_circleCursor;
    case Tool::TEXT:
        return Qt::IBeamCursor;
    case Tool::ERASER:
        return m_eraserCursor;
    case Tool::STROKE_ERASER:
        return m_strokeEraserCursor;
    case Tool::SELECT:
    case Tool::RECT_SELECT:
        return Qt::CrossCursor;
    case Tool::HAND:
        return Qt::OpenHandCursor;
    }
    return m_penCursor;
}

void CanvasTools::setPenCursor(const QCursor &cursor)
{
    m_penCursor = cursor;
}

TextTool &CanvasTools::text()
{
    return m_textTool;
}

const TextTool &CanvasTools::text() const
{
    return m_textTool;
}

SelectionTransformTool &CanvasTools::selectionTransform()
{
    return m_selectionTransformTool;
}

bool CanvasTools::isWritingTool(const CanvasTool *tool) const
{
    return tool == &m_penTool || tool == &m_highlighterTool;
}

bool CanvasTools::paintsOnPages(const CanvasTool *tool) const
{
    return tool != &m_handTool && tool != &m_eraserTool && tool != &m_strokeEraserTool;
}

bool CanvasTools::isErasing() const
{
    return m_eraserTool.isErasing() || m_strokeEraserTool.isErasing();
}
