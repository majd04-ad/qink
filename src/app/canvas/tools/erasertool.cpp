// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/erasertool.h"
#include "core/editing/commands.h"
#include "core/geometry.h"
#include "core/model/stroke.h"

#include <QLineF>

#include <algorithm>
#include <functional>
#include <vector>

EraserTool::EraserTool(ToolHost &host, Mode mode)
    : m_host(host)
    , m_mode(mode)
{
}

bool EraserTool::wholeStrokes(const ToolEvent &event) const
{
    return (m_mode == Mode::WholeStrokes) != event.modifiers.testFlag(Qt::ShiftModifier);
}

void EraserTool::press(const ToolEvent &event)
{
    m_erasing = true;
    erase(event.pos, wholeStrokes(event));
}

void EraserTool::move(const ToolEvent &event)
{
    if (m_erasing) {
        erase(event.pos, wholeStrokes(event));
    }
}

void EraserTool::release(const ToolEvent &event)
{
    Q_UNUSED(event)
    if (m_groupOpen) {
        m_host.editor().undoStack().endMacro();
        m_groupOpen = false;
    }
    m_erasing = false;
    m_host.gestureEnded();
}

bool EraserTool::isErasing() const
{
    return m_erasing;
}

void EraserTool::push(QUndoCommand *command)
{
    if (!m_groupOpen) {
        m_host.editor().undoStack().beginMacro(QStringLiteral("erase"));
        m_groupOpen = true;
    }
    m_host.editor().undoStack().push(command);
}

void EraserTool::erase(QPointF mousePos, bool wholeStrokes)
{
    size_t pageNum = m_host.pageLayout().pageAt(mousePos.y());
    QPointF pagePos = m_host.pageLayout().toPage(mousePos, pageNum);

    // The page as it is now, read again after each change: a change copies the page while a save
    // or recovery copy shares it (PageList::edit), and the elements read before are the copy's.
    const auto page = [this, pageNum]() -> const QInkDoc::Page & {
        return m_host.editor().document().pages[pageNum];
    };

    // 10 points at zoom 1 and 100%, growing with the zoom and the display scale.
    qreal eraserWidth = 10 * m_host.zoom() * m_host.renderSettings().devicePixelRatio;

    QLineF lineA = QLineF(pagePos + QPointF(-eraserWidth, -eraserWidth) / 2.0, pagePos + QPointF(-eraserWidth, eraserWidth) / 2.0);
    QLineF lineB = QLineF(pagePos + QPointF(-eraserWidth, eraserWidth) / 2.0, pagePos + QPointF(eraserWidth, eraserWidth) / 2.0);
    QLineF lineC = QLineF(pagePos + QPointF(eraserWidth, eraserWidth) / 2.0, pagePos + QPointF(eraserWidth, -eraserWidth) / 2.0);
    QLineF lineD = QLineF(pagePos + QPointF(eraserWidth, -eraserWidth) / 2.0, pagePos + QPointF(-eraserWidth, -eraserWidth) / 2.0); // lineA B C D form a square

    QRectF rectE = QRectF(pagePos + QPointF(-eraserWidth, eraserWidth) / 2.0, pagePos + QPointF(eraserWidth, -eraserWidth) / 2.0);

    std::vector<size_t> strokesToDelete;
    QPointF iPoint;

    QPointF iPointA;
    QPointF iPointB;
    QPointF iPointC;
    QPointF iPointD;

    if (!wholeStrokes) {
        bool intersected;
        for (size_t i = page().elements().size(); i-- > 0;) // reverse loop for size_t
        {
            auto stroke = dynamic_cast<const QInkDoc::Stroke *>(page().elements().at(i).get());
            if (nullptr != stroke) {
                // The box the page keeps, the pen's width around the points: a straight stroke
                // without width gives it no height, and boxesMeet still counts it.
                if (QInk::boxesMeet(rectE, page().elementBounds(i))) {
                    for (int j = 0; j < stroke->points.length() - 1; ++j) {
                        QLineF line = QLineF(stroke->points.at(j), stroke->points.at(j + 1));
                        if (line.intersects(lineA, &iPointA) == QLineF::BoundedIntersection && iPointA != stroke->points.first()
                            && iPointA != stroke->points.last()) {
                            iPoint = iPointA;
                            intersected = true;
                        } else if (line.intersects(lineB, &iPointB) == QLineF::BoundedIntersection && iPointB != stroke->points.first()
                                   && iPointB != stroke->points.last()) {
                            iPoint = iPointB;
                            intersected = true;
                        } else if (line.intersects(lineC, &iPointC) == QLineF::BoundedIntersection && iPointC != stroke->points.first()
                                   && iPointC != stroke->points.last()) {
                            iPoint = iPointC;
                            intersected = true;
                        } else if (line.intersects(lineD, &iPointD) == QLineF::BoundedIntersection && iPointD != stroke->points.first()
                                   && iPointD != stroke->points.last()) {
                            iPoint = iPointD;
                            intersected = true;
                        } else {
                            intersected = false;
                        }

                        if (intersected) {
                            {
                                QInkDoc::Stroke splitStrokeA = *stroke;
                                splitStrokeA.points = splitStrokeA.points.mid(0, j + 1);
                                splitStrokeA.points.append(iPoint);
                                splitStrokeA.pressures = splitStrokeA.pressures.mid(0, j + 1);
                                qreal lastPressure = splitStrokeA.pressures.last();
                                splitStrokeA.pressures.append(lastPressure);

                                QInkDoc::Stroke splitStrokeB = *stroke;
                                splitStrokeB.points = splitStrokeB.points.mid(j + 1);
                                splitStrokeB.points.prepend(iPoint);
                                splitStrokeB.pressures = splitStrokeB.pressures.mid(j + 1);
                                qreal firstPressure = splitStrokeB.pressures.first();
                                splitStrokeB.pressures.prepend(firstPressure);

                                RemoveElementCommand *removeElementCommand = new RemoveElementCommand(&m_host.editor(), pageNum, i, false);
                                push(removeElementCommand);
                                AddElementCommand *addElementCommand =
                                    new AddElementCommand(&m_host.editor(), pageNum, splitStrokeB.clone(), false, i, false, false);
                                push(addElementCommand);
                                addElementCommand = new AddElementCommand(&m_host.editor(), pageNum, splitStrokeA.clone(), false, i, false, false);
                                push(addElementCommand);
                                i += 2;
                                break;
                            }
                        }
                    }
                }
            }
        }
    }

    eraserWidth = eraserWidth * 0.99;
    lineA = QLineF(pagePos + QPointF(-eraserWidth, -eraserWidth) / 2.0, pagePos + QPointF(-eraserWidth, eraserWidth) / 2.0);

    lineB = QLineF(pagePos + QPointF(-eraserWidth, eraserWidth) / 2.0, pagePos + QPointF(eraserWidth, eraserWidth) / 2.0);
    lineC = QLineF(pagePos + QPointF(eraserWidth, eraserWidth) / 2.0, pagePos + QPointF(eraserWidth, -eraserWidth) / 2.0);
    lineD = QLineF(pagePos + QPointF(eraserWidth, -eraserWidth) / 2.0, pagePos + QPointF(-eraserWidth, -eraserWidth) / 2.0); // lineA B C D form a square

    rectE = QRectF(pagePos + QPointF(-eraserWidth, eraserWidth) / 2.0, pagePos + QPointF(eraserWidth, -eraserWidth) / 2.0);

    for (size_t i = 0; i < page().elements().size(); ++i) {
        auto stroke = dynamic_cast<const QInkDoc::Stroke *>(page().elements().at(i).get());
        if (nullptr != stroke) {
            // The box the page keeps, the pen's width around the points: a straight stroke
            // without width gives it no height, and boxesMeet still counts it.
            if (QInk::boxesMeet(rectE, page().elementBounds(i))) {
                bool foundStrokeToDelete = false;
                for (int j = 0; j < stroke->points.length(); ++j) {
                    if (rectE.contains(stroke->points.at(j))) {
                        strokesToDelete.push_back(i);
                        foundStrokeToDelete = true;
                        break;
                    }
                }
                if (foundStrokeToDelete == false) {
                    for (int j = 0; j < stroke->points.length() - 1; ++j) {
                        QLineF line = QLineF(stroke->points.at(j), stroke->points.at(j + 1));
                        if (line.intersects(lineA, &iPoint) == QLineF::BoundedIntersection || line.intersects(lineB, &iPoint) == QLineF::BoundedIntersection
                            || line.intersects(lineC, &iPoint) == QLineF::BoundedIntersection
                            || line.intersects(lineD, &iPoint) == QLineF::BoundedIntersection) {
                            strokesToDelete.push_back(i);
                            break;
                        }
                    }
                }
            }
        }
    }

    if (strokesToDelete.size() > 0) {
        std::sort(strokesToDelete.begin(), strokesToDelete.end(), std::greater<>());
        for (size_t i = 0; i < strokesToDelete.size(); ++i) {
            RemoveElementCommand *removeCommand = new RemoveElementCommand(&m_host.editor(), pageNum, strokesToDelete[i]);
            push(removeCommand);
        }
    }
    m_host.renderDirtyPages();
}
