// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef CANVASTOOL_H
#define CANVASTOOL_H

#include "app/canvas/pagerenderer.h"
#include "app/canvas/tools/tooloverlay.h"
#include "core/editing/editor.h"
#include "core/view/pagelayout.h"

#include <QColor>
#include <QFont>
#include <QPoint>
#include <QPointF>
#include <QVector>

class QPainter;

// The tools the canvas offers, for the pen tip, its buttons and the mouse.
enum class Tool {
    PEN,
    HIGHLIGHTER,
    // The shapes, in the Shapes menu's order.
    LINE,
    ARROW,
    DOUBLE_ARROW,
    RECT,
    SQUARE,
    ELLIPSE,
    CIRCLE,
    TRIANGLE,
    RIGHT_TRIANGLE,
    POLYGON,
    AXES,
    TEXT,
    ERASER,
    STROKE_ERASER,
    SELECT,
    RECT_SELECT,
    HAND
};

// What the canvas is doing: a gesture going on, the text editor open, or a selection shown.
enum class CanvasState {
    IDLE,
    DRAWING,
    HIGHLIGHTING,
    SHAPING,
    TEXTING,
    SELECTING,
    SELECTED,
    MOVING_SELECTION,
    RESIZING_SELECTION,
    ROTATING_SELECTION
};

// A pen, eraser end or mouse position as a tool gets it.
struct ToolEvent {
    QPointF pos; // on the canvas
    qreal pressure = 1.0; // the pen's pressure as a factor of the pen width; 1 for the mouse
    Qt::KeyboardModifiers modifiers;
};

// How far, in logical pixels, a pen may move on the screen and still tap or hold: a hand's tremor.
constexpr qreal TapDistance = 4.0;

// What the pen draws becomes a dot if it reaches less far than this, in points: than a point, and
// zoomed in, than a tap may move, so that writing small there keeps its short strokes.
constexpr qreal dotSize(qreal zoom)
{
    return zoom > TapDistance ? TapDistance / zoom : 1.0;
}

// How new strokes and text look, as chosen in the main window.
struct PenStyle {
    QColor color;
    qreal width = 0.0;
    QVector<qreal> pattern;
    QFont font;
    int fill = -1; // of the shapes with an inside, as QInkDoc::Stroke::fill
};

// What a tool may use of the canvas it works on. The canvas implements it.
class ToolHost
{
public:
    virtual QInkDoc::Editor &editor() = 0;
    virtual QInkDoc::PageLayout pageLayout() const = 0;
    virtual qreal zoom() const = 0;
    // The zoom tools paint onto a page's picture or overlay at: the picture's, which is another
    // than the canvas's while it is stretched, as right after a zoom; the canvas's without one.
    // Rectangles of the canvas to repaint keep the canvas's zoom.
    virtual qreal paintZoom(size_t pageNum) const = 0;
    // A tool paints on a page's picture, or on an overlay of its size, in this gesture: results for
    // the page wait until the gesture is over, as they would wipe what it painted.
    virtual void paintingOn(size_t pageNum) = 0;
    virtual PageRenderer &renderer() = 0;
    virtual PageRenderer::Settings renderSettings() const = 0;
    // The overlay tools that use one show their gestures on. The canvas keeps it ready while such a
    // tool is chosen; a tool fits it to its page when the pen goes down, as that page may differ.
    virtual ToolOverlay &overlay() = 0;
    virtual PenStyle penStyle() const = 0;
    virtual bool snappingToGrid() const = 0;
    // A page position moved to the nearest point of the grid: corners and middles of its squares.
    virtual QPointF pagePosToGrid(QPointF pagePos) const = 0;
    // The canvas paints and updates its buffers by its state.
    virtual void setCurrentState(CanvasState state) = 0;

    // Where on the canvas's widget a canvas position is: where a child of it is put to show there.
    virtual QPoint toEditorPlace(QPoint canvasPos) const = 0;
    // Where the canvas lies on that widget, which is as large as the view.
    virtual QRect canvasRect() const = 0;

    // Repaints the canvas, or a region of it.
    virtual void updateCanvas() = 0;
    virtual void updateCanvas(const QRect &rect) = 0;

    // Renders the page regions that edits made dirty, and shows them: soon, once for all the events
    // handled until then.
    virtual void renderDirtyPages() = 0;
    // Moves the view over the canvas by delta, as its scroll bars would.
    virtual void scrollBy(QPoint delta) = 0;
    // A drag of the view with scrollBy() starts, catching a glide under way, and ends: a quick
    // lift lets the view glide on.
    virtual void scrollGestureStarted() = 0;
    virtual void scrollGestureEnded() = 0;
    // Shows a line about the tool's work in the status bar, such as a selection's angle.
    virtual void setStatusText(const QString &text) = 0;
    // The text being written changed from what the editor opened with, or the editor closed.
    virtual void editedTextChanged() = 0;
    // A gesture that leaves the state as it was, as erasing does, ended.
    virtual void gestureEnded() = 0;
    // Whether the canvas acts on the pen and mouse: not while a tool's editor or the quick menu is
    // open.
    virtual void setInputEnabled(bool enabled) = 0;
    // Whether a canvas position is in the view, the part of the canvas on the screen.
    virtual bool isInView(QPointF canvasPos) const = 0;
    // Whether a canvas rectangle reaches where a selection can be dropped off the page: the Saved
    // list, when it is showing.
    virtual bool touchesDropArea(QRectF canvasRect) const = 0;
    // The selection, moved out of the view or onto the drop area, is dragged over the window: the
    // pen moved to, or was lifted at, a canvas position, the selection seen at a canvas rectangle;
    // or the gesture was cancelled.
    enum class DragOut {
        Moved,
        Dropped,
        Cancelled
    };
    virtual void dragSelectionOut(DragOut phase, QPointF canvasPos, QRectF seen) = 0;

protected:
    ~ToolHost() = default;
};

// One tool of the canvas, such as the pen or the eraser. A gesture (pen down, moves, pen up) goes
// to one tool, as press, moves and release.
class CanvasTool
{
public:
    virtual ~CanvasTool() = default;

    virtual void press(const ToolEvent &event) = 0;
    virtual void move(const ToolEvent &event) = 0;
    virtual void release(const ToolEvent &event) = 0;
    // The gesture ends without leaving anything the tool drew, and without doing what a tap does;
    // tools that do nothing by then just end it.
    virtual void cancel(const ToolEvent &event)
    {
        release(event);
    }
    // The gesture changed the document already, as an eraser does where it goes down: a pen held
    // still was meant for that.
    virtual bool hasActed() const
    {
        return false;
    }

    // The tool stops being the canvas's chosen tool, or the canvas finishes editing: work it keeps
    // between gestures ends.
    virtual void leave()
    {
    }

    // Paints what the tool shows over a page while it works, such as a shape being dragged out.
    // target is where the page is painted on the canvas, and source the same in buffer pixels.
    virtual void paintOverPage(QPainter &painter, size_t pageNum, const QRectF &target, const QRectF &source) const
    {
        Q_UNUSED(painter)
        Q_UNUSED(pageNum)
        Q_UNUSED(target)
        Q_UNUSED(source)
    }

    // Whether the tool shows its gestures on the canvas's overlay (ToolHost::overlay()).
    virtual bool usesOverlay() const
    {
        return false;
    }

    // The canvas is about to zoom while the tool's gesture is under way: what the pen is over
    // changes, and the pages are drawn again from the document.
    virtual void aboutToZoom()
    {
    }
};

#endif // CANVASTOOL_H
