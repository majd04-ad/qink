// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/erasertool.h"
#include "core/editing/commands.h"
#include "core/geometry.h"
#include "core/model/stroke.h"

#include <QLineF>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <vector>

namespace
{

// How wide and high the square of the eraser's cursor is (eraserCursor.png), in logical pixels.
constexpr qreal CursorSize = 10.0;

// Where the eraser meets a stroke's middle line as it touches the stroke's ink: the eraser's square,
// larger on every side by half the pen's width. What is cut there leaves, between the round ends of
// the two parts, a gap as wide as the eraser.
struct Square {
    Square(QPointF centre, qreal width)
        : rect(centre - QPointF(width, width) / 2.0, QSizeF(width, width))
        , sides{QLineF(rect.topLeft(), rect.bottomLeft()),
                QLineF(rect.bottomLeft(), rect.bottomRight()),
                QLineF(rect.bottomRight(), rect.topRight()),
                QLineF(rect.topRight(), rect.topLeft())}
    {
    }

    QRectF rect;
    std::array<QLineF, 4> sides;
};

}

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
    m_host.renderDirtyPages();
    keepPosition(event.pos);
}

void EraserTool::move(const ToolEvent &event)
{
    if (!m_erasing) {
        return;
    }
    // Along the way from where it was: a quick pen moves on by more than the eraser is wide.
    const QLineF way(m_position ? m_host.pageLayout().toCanvas(m_position->second, m_position->first) : event.pos, event.pos);
    const int steps = std::max(1, static_cast<int>(std::ceil(way.length() / (CursorSize / 2.0))));
    for (int i = 1; i <= steps; ++i) {
        erase(way.pointAt(static_cast<qreal>(i) / steps), wholeStrokes(event));
    }
    m_host.renderDirtyPages();
    keepPosition(event.pos);
}

void EraserTool::keepPosition(QPointF pos)
{
    const QInkDoc::PageLayout layout = m_host.pageLayout();
    const size_t pageNum = layout.pageAt(pos.y());
    m_position = std::make_pair(pageNum, layout.toPage(pos, pageNum));
}

void EraserTool::aboutToZoom()
{
    // The pen is then over another point of the page, and did not go there.
    m_position.reset();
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

bool EraserTool::hasActed() const
{
    return m_groupOpen;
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

    // As large on the screen as its cursor shows it, at every zoom.
    const qreal eraserWidth = CursorSize / m_host.zoom();

    std::vector<size_t> strokesToDelete;

    if (!wholeStrokes) {
        for (size_t i = page().elements().size(); i-- > 0;) // reverse loop for size_t
        {
            auto stroke = dynamic_cast<const QInkDoc::Stroke *>(page().elements().at(i).get());
            if (nullptr != stroke) {
                // The box the page keeps, the pen's width around the points: a straight stroke
                // without width gives it no height, and boxesMeet still counts it.
                const Square square(pagePos, eraserWidth + stroke->penWidth);
                if (QInk::boxesMeet(square.rect, page().elementBounds(i))) {
                    for (int j = 0; j < stroke->points.length() - 1; ++j) {
                        QLineF line = QLineF(stroke->points.at(j), stroke->points.at(j + 1));
                        QPointF iPoint;
                        const bool intersected = std::any_of(square.sides.cbegin(), square.sides.cend(), [&](const QLineF &side) {
                            return line.intersects(side, &iPoint) == QLineF::BoundedIntersection && iPoint != stroke->points.first()
                                && iPoint != stroke->points.last();
                        });

                        if (intersected) {
                            {
                                // A segment is as wide as the mean of its ends' pressures: with the
                                // pressure of the end it lost, each part stays as wide as it was.
                                QInkDoc::Stroke splitStrokeA = *stroke;
                                splitStrokeA.points = splitStrokeA.points.mid(0, j + 1);
                                splitStrokeA.points.append(iPoint);
                                splitStrokeA.pressures = splitStrokeA.pressures.mid(0, j + 1);
                                splitStrokeA.pressures.append(stroke->pressures.at(j + 1));

                                QInkDoc::Stroke splitStrokeB = *stroke;
                                splitStrokeB.points = splitStrokeB.points.mid(j + 1);
                                splitStrokeB.points.prepend(iPoint);
                                splitStrokeB.pressures = splitStrokeB.pressures.mid(j + 1);
                                splitStrokeB.pressures.prepend(stroke->pressures.at(j));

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

    for (size_t i = 0; i < page().elements().size(); ++i) {
        auto stroke = dynamic_cast<const QInkDoc::Stroke *>(page().elements().at(i).get());
        if (nullptr != stroke) {
            // The box the page keeps, the pen's width around the points: a straight stroke
            // without width gives it no height, and boxesMeet still counts it.
            // A hair smaller than what was cut, whose ends lie on the square.
            const Square square(pagePos, (eraserWidth + stroke->penWidth) * 0.99);
            if (QInk::boxesMeet(square.rect, page().elementBounds(i))) {
                bool foundStrokeToDelete = false;
                for (int j = 0; j < stroke->points.length(); ++j) {
                    if (square.rect.contains(stroke->points.at(j))) {
                        strokesToDelete.push_back(i);
                        foundStrokeToDelete = true;
                        break;
                    }
                }
                if (foundStrokeToDelete == false) {
                    for (int j = 0; j < stroke->points.length() - 1; ++j) {
                        QLineF line = QLineF(stroke->points.at(j), stroke->points.at(j + 1));
                        if (std::any_of(square.sides.cbegin(), square.sides.cend(), [&line](const QLineF &side) {
                                return line.intersects(side) == QLineF::BoundedIntersection;
                            })) {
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
}
