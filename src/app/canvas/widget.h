// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef WIDGET_H
#define WIDGET_H

#define MIN_ZOOM 0.1
#define MAX_ZOOM 10.0

#include <QAbstractScrollArea>
#include <QCursor>
#include <QElapsedTimer>
#include <QHash>
#include <QPainter>
#include <QPointer>
#include <QTabletEvent>
#include <QTimer>
#include <QVector>
#include <QWidget>

#include <array>
#include <functional>
#include <optional>

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pagerenderer.h"
#include "app/canvas/pdfrenderqueue.h"
#include "app/canvas/ruler.h"
#include "app/canvas/tools/canvastool.h"
#include "app/canvas/tools/erasertool.h"
#include "app/canvas/tools/handtool.h"
#include "app/canvas/tools/highlightertool.h"
#include "app/canvas/tools/pentool.h"
#include "app/canvas/tools/selecttool.h"
#include "app/canvas/tools/shapetool.h"
#include "app/canvas/tools/texttool.h"
#include "app/input/glide.h"
#include "app/input/penbuttons.h"
#include "app/input/pointerinput.h"
#include "app/input/wheelacceleration.h"
#include "core/editing/editor.h"
#include "core/formats/qinkdoc.h"
#include "core/model/document.h"
#include "core/model/selection.h"
#include "core/model/stroke.h"
#include "core/model/text.h"
#include "core/view/canvasplace.h"
#include "core/view/pagelayout.h"

class RulerLayer;

class Widget : public QWidget, private ToolHost
{
    Q_OBJECT

    /*##############################################################################
    # PUBLIC TYPES
    ##############################################################################*/
public:
    using Tool = ::Tool;
    using State = CanvasState;
    enum class Cursor {
        PENCIL,
        DOT
    };
    // Where the ruler lies: on a page, its centre over a page point, turned by an angle (degrees,
    // clockwise on the screen).
    struct RulerPlace {
        size_t pageNum = 0;
        QPointF pagePos;
        qreal angle = 0.0;
    };

    /*##############################################################################
    # PUBLIC FUNCTIONS
    ##############################################################################*/
public:
    // Makes the canvas and puts it into the scroll area: it fills its viewport, and the scroll bars
    // say which part of the document it shows.
    explicit Widget(QAbstractScrollArea *scrollArea);
    ~Widget() override;

    // The document, the selection and their undo history.
    QInkDoc::Editor &editor() override;
    const QInkDoc::Editor &editor() const;
    QAbstractScrollArea *scrollArea() const;

    // Two kinds of position: canvas positions, counted from the top left of the document's area,
    // which the tools, the layout of the pages and the ruler use; and positions in the view, the
    // scroll area's viewport. These alone convert between them, and with the screen's.
    QPointF toView(QPointF canvasPos) const;
    QPointF fromView(QPointF viewPos) const;
    QPointF toGlobal(QPointF canvasPos) const;
    QPointF fromGlobal(QPointF globalPos) const;
    // Where the document's area lies in the view, most of it outside if the document is long.
    QRect canvasRect() const;
    // The canvas laid out anew for the document and zoom as they are: as large as its pages, the
    // scroll bars with it, scrolled as far as before.
    void layOut();

    // The desk the pages lie on, in a region of the view: the part of it no page hides, and the
    // pages whose shadows may reach the region.
    struct Desk {
        QRegion bare;
        std::vector<QRectF> pages;
    };
    Desk deskIn(const QRegion &region) const;

    // Shows what another canvas shows: a copy of its document (without a name), its selection,
    // zoom, page buffers and state. For a cloned window.
    void cloneFrom(const Widget &other);

    // The rendered pages, one per page of the document.
    const std::vector<QPixmap> &pageBuffers() const;
    // Draws the PDF pages in view on a thread of its own.
    PdfRenderQueue &pdfQueue();
    PageDrawQueue &drawQueue(); // draws the pages on worker threads
    const PageRenderer &pageRenderer() const; // the pictures of the pages
    PageRenderer &pageRenderer();
    // What asks for the password of a PDF pasted from another document.
    void setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt);

    // The elements copied or cut, shared by all windows so that they can be pasted in any.
    static QInkDoc::Selection &clipboard();
    // Whether the system clipboard holds a page a QInk copied.
    static bool clipboardHasPage();

    QString statusText() const;

    bool inputEnabled();

    // The tool chosen in the main window.
    void setCurrentTool(Tool p_tool);
    // The tool in use: the one chosen, or the one the eraser end or the pen's middle button lends
    // while it is down.
    Tool currentTool() const;
    // The tool chosen, whatever a pen button lends meanwhile.
    Tool chosenTool() const;
    // Whether text is being written that is not in the document yet.
    bool hasUnsavedText() const;
    // Whether a stroke, shape, lasso, drag or erasing is under way: the pen is down on the canvas.
    bool gestureUnderWay() const;
    // A selection dragged onto area (the Saved list) leaves the page, as it does out of the view.
    void setDropArea(QWidget *area);
    // A copy of the document as it is being edited: with the selection's elements on their page and
    // the text being written on its page, while the canvas goes on as it is.
    QInkDoc::Document snapshot() const;

    // The pen: its colour, width, line pattern and font, for what is drawn and written next. Each
    // setter changes the selection as well, if there is one, as an undo step.
    PenStyle penStyle() const override;
    void setPenColor(const QColor &color);
    void setPenWidth(qreal width);
    void setPenPattern(const QVector<qreal> &pattern);
    // How the shapes with an inside are filled, as Stroke::fill: -1 for no fill.
    void setShapeFill(int fill);
    void setPenFont(const QFont &font);

    // Whether the pen's pressure sets the width of what it draws (on by default). Off, every
    // tablet point has the mouse's pressure, 1: the pen's own width. Strokes drawn stay as they are.
    void setPressureEnabled(bool enabled);
    bool pressureEnabled() const;

    // The cursor of the pen (and the rectangle) tool.
    Cursor penCursor() const;
    void setPenCursor(Cursor cursor);

    void updateAllPageBuffers(bool force = false);
    // Where the pages lie on the canvas at the current zoom.
    QInkDoc::PageLayout pageLayout() const override;
    // The canvas's geometry in its scroll area: at the top left, the size of the page layout.
    size_t currentPage() const;

    void setCurrentState(State newState) override;
    State currentState();
    // Whether the pen, its eraser end or the mouse is down on the canvas, drawing, erasing or
    // moving something.
    bool gestureUnderway() const;
    // Whether the canvas is busy: a gesture, fingers on it, a zoom settling, or text being
    // written. Work that can wait, such as thumbnails, waits for settled().
    bool busy() const;

    void setDocument(QInkDoc::Document newDocument);

    // The clock the view's glides, the end of a zoom and a finger's tap keep to, in milliseconds: a
    // monotonic one, or the tests' own.
    void setClockForTests(std::function<qint64()> clock);
    // Whether the view glides on after a flick.
    bool isGliding() const;
    // Stops a glide, or the move of a wheel notch, where it is.
    void stopGlide();

    void newFile();

    // A zoom step around the middle of the view. It shows at once, from the pages already drawn,
    // which are drawn sharp at the new zoom once the steps stop.
    void zoomIn();
    void zoomOut();
    // Zooms around the middle of the view, and draws the pages sharp at once.
    void zoomTo(qreal newZoom);
    qreal zoom() const override;
    qreal paintZoom(size_t pageNum) const override;
    void paintingOn(size_t pageNum) override;
    void zoomFitWidth();
    void zoomFitHeight();
    // The largest zoom: MAX_ZOOM, or real size where that lies above it (on a screen of very many
    // pixels an inch).
    void setMaxZoom(qreal maxZoom);

    void toggleSnapToGrid();
    bool snappingToGrid() const override;

    // Turns the selection shown by angle degrees, counterclockwise; nothing without one.
    void rotateSelection(qreal angle);

    // The ruler: shown at the middle of the view, level, or put away. It lies on a page and zooms
    // with it: its millimetres are the page's, real ones at 100%. Not part of the document.
    void setRulerShown(bool shown);
    bool rulerShown() const;
    const std::optional<RulerPlace> &rulerPlace() const;
    // Puts the ruler shown elsewhere.
    void setRulerPlace(const RulerPlace &place);
    // The ruler as it lies on the canvas now; only while it is shown.
    Ruler ruler() const;
    // The canvas pixels the ruler covers, which reach past the canvas where it lies across the
    // edge of the pages; empty while it is put away.
    QRect rulerRect() const;

    /*##############################################################################
    # PUBLIC SLOTS
    ##############################################################################*/
public slots:

    void letGoSelection();
    // Ends what is being edited: the stroke or shape being drawn, the text being written (each
    // onto its page) and the selection. Done before what changes the pages, or saves, exports or
    // replaces the document.
    void finishEditing();
    void enableInput();
    void disableInput();

    void undo();
    void redo();

    // What the eraser end, the side buttons and a press and hold do. The mouse's right and middle
    // buttons follow the first and second side buttons.
    void setButtonAction(PenButtons::Button button, const PenButtons::Action &action);
    PenButtons::Action buttonAction(PenButtons::Button button) const;

    void selectAll();
    void copy();
    void paste();
    void pasteImage();
    void pasteText();
    void cut();
    void deleteSlot();
    void toTheBack();

    // Triggered by the main window's actions.
    void pageFirst();
    void pageLast();
    void pageUp();
    void pageDown();
    void pageAddBefore();
    void pageAddAfter();
    void pageAddBeginning();
    void pageAddEnd();
    void pageRemove();
    // Page changes by page number, as the side panel asks for them: each finishes editing first and
    // is one undo step, or does nothing (the only page is not removed; a page is not moved onto
    // itself or out of the document).
    void insertPageAt(size_t pageNum);
    void duplicatePage(size_t pageNum);
    void removePageAt(size_t pageNum);
    void movePage(size_t from, size_t to);
    // Copies the page, whole, to the system clipboard, where any QInk can paste it.
    void copyPage(size_t pageNum);
    // Inserts the clipboard's page at pageNum, one undo step; nothing when it holds none.
    void pastePage(size_t pageNum);
    // Scrolls the view to the top of the page.
    void scrollDocumentToPageNum(size_t pageNum);
    // Puts elements on the system clipboard as QInk's elements and as a picture.
    static void putOnSystemClipboard(const QInkDoc::Selection &elements, qreal zoom);
    // Copies elements as Copy copies a selection: Paste then pastes them, here or in any QInk.
    void copyElements(const QInkDoc::Selection &elements);
    // Pastes copies of elements centred on a canvas position, as the selection: on the page there,
    // or the nearest page with the centre on its edge; snapped to the grid when that is on.
    void pasteSelectionAt(const QInkDoc::Selection &elements, QPointF canvasPos);

    /*##############################################################################
    # SINGALS
    ##############################################################################*/
signals:

    // The tool in use changed: chosen, lent or given back.
    void toolChanged();
    // The pen's colour, width, line pattern, font or cursor changed.
    void penChanged();
    // The state changed, such as from drawing to idle, or to having a selection.
    void stateChanged();
    // The pages in view are drawn sharp at the zoom, once zooming has stopped.
    void zoomSettled();
    // Every zoom step, settled or not.
    void zoomChanged();
    // Something was copied or cut into the clipboard, which all windows share.
    void clipboardChanged();
    void statusTextChanged(const QString &text);
    // A picture pasted or dropped was not added, as it cannot be read (name: its file's, if any); or
    // it was, made smaller to what a document holds.
    void pictureUnreadable(const QString &name);
    void pictureMadeSmaller(QSize from, QSize to);
    // The text being written changed: a key, or the editor opened or closed.
    void unsavedTextChanged();
    // A gesture that leaves the state as it was, as erasing does, ended.
    void gestureFinished();

    void quickmenu(QPointF pos); // pos: where the pen is, on the canvas
    // The ruler was shown or put away.
    void rulerShownChanged(bool shown);
    // The selection, moved out of the view, is dragged over the window: the pen is at a position
    // on the screen, or was lifted there; or the drag ended where it was (back in the view, or
    // cancelled). The selection stays where it was all along.
    // seen: where the selection is seen, on the screen.
    void selectionDragMoved(QPoint globalPos, QRect seen);
    void selectionDragEnded(QPoint globalPos, QRect seen);
    void selectionDragCancelled();
    // The canvas may no longer be busy: a gesture ended, the fingers lifted, the zoom settled or
    // the state changed.
    void settled();
    // The canvas is out of sight, its window closed or minimized: any gesture has ended.
    void hidden();

    /*******************************************************************************
     * PROTECTED FUNCTIONS
     *******************************************************************************/
protected:
    virtual void paintEvent(QPaintEvent *event) override;
    virtual void mousePressEvent(QMouseEvent *event) override;
    virtual void mouseMoveEvent(QMouseEvent *event) override;
    virtual void mouseReleaseEvent(QMouseEvent *event) override;
    // With Ctrl the wheel zooms around the pointer; without, it is left to the scroll area.
    void wheelEvent(QWheelEvent *event) override;
    // The viewport's touch, wheel and touchpad events, from beside the pages too.
    bool eventFilter(QObject *watched, QEvent *event) override;

    virtual bool event(QEvent *event) override;

    virtual void dragEnterEvent(QDragEnterEvent *event) override;
    virtual void dragMoveEvent(QDragMoveEvent *event) override;
    virtual void dragLeaveEvent(QDragLeaveEvent *event) override;
    virtual void dropEvent(QDropEvent *event) override;

    virtual void showEvent(QShowEvent *event) override;

    void tabletEvent(QTabletEvent *event) override;

    /*------------------------------------------------------------------------------
    | PRIVATE FUNCTIONS
    ------------------------------------------------------------------------------*/
private:
    // What the pen, its eraser end or the mouse does on the canvas: the current tool's work.
    void handlePointer(const PointerEvent &event);
    // A press with no gesture going on: does what its button is mapped to, or starts a gesture.
    void handlePress(const PointerEvent &event, const ToolEvent &toolEvent);
    // The modifier keys held, asked of the system if ask, else at most as often as it takes to
    // follow them during a gesture.
    Qt::KeyboardModifiers modifiersNow(bool ask);
    // The canvas as large as its pages now are, at a smaller zoom if that is too large for a widget.
    void fitCanvas();
    // Starts a gesture with the tool lent, or else the current tool, and presses it.
    void startGesture(const ToolEvent &toolEvent, std::optional<Tool> lent);
    // Ends the gesture under way, if any, where the pen was last seen.
    void endGesture();
    // The pen tip was held still: the gesture is dropped, and Press and Hold's action done.
    // The pen tip was held still for as long as a hold takes.
    void holdTimePassed();
    void pressAndHold();
    bool isWriting() const; // the gesture going on is the pen's or the highlighter's
    void noHold(); // the gesture going on is none, or none any more
    // The pen left the screen: a gesture of its still under way ends where it was last seen, as
    // the release of a button held while it left never comes.
    void penLeft();
    CanvasTool *canvasTool(Tool tool);
    QCursor toolCursor(Tool tool) const;
    // A pen button lends a tool: the canvas and the main window show
    // it until the gesture ends, and then the chosen tool again.
    void lendTool(Tool tool);
    void stopLendingTool();

    // Zooms so that the page position under anchor, a position in the scroll area's view, stays
    // under it. A preview shows the pages already drawn, stretched, until settleZoom() draws them
    // sharp; zooming while a gesture is under way draws them sharp at once.
    void setZoom(qreal newZoom, QPointF anchor, bool preview);
    // Zooms or moves the view for touch, the wheel with Ctrl or a touchpad pinch, from the canvas or
    // its viewport. False for an event that is not the view's, such as the wheel without Ctrl.
    bool viewEvent(QEvent *event);
    // Paints the desk the pages lie on, on the viewport under the canvas: the theme's window colour
    // set apart from it, darker in a light theme and lighter in a dark one, and each page's shadow.
    // Zooms so that the page fills the view's width, the view on the pages' middle.
    void fitWidthOf(size_t pageNum);
    // Scrolls sideways to the middle of the canvas, where every page's middle lies.
    void centreSideways();
    void paintDesk(QPainter &painter, const QRegion &region) const;
    // Places the canvas in the view as large as it is now, and sets the scroll bars for it.
    void placeInView();
    // The view shows another part of the canvas.
    void scrolled();
    QInkDoc::CanvasPlace m_place;
    int m_placed = 0; // how often placeInView() ran
    QRect m_shown; // canvasRect() as the view last showed it
    // Whether an event of the pen or the mouse is none of the tools', as the pointer hovers beside
    // the pages or went down there; beside keeps that for the pen and for the mouse.
    bool besideThePages(const QSinglePointEvent &event, bool &beside);
    bool m_penBeside = false;
    bool m_mouseBeside = false;
    // The pointer of the tool in use, or beside the pages the arrow.
    void showCursor(bool beside);
    bool m_cursorBeside = false;
    // How far a page's shadow reaches, in logical pixels: within the gap between pages.
    static constexpr int ShadowReach = 5;
    // The canvas with the shadows around it.
    static QRect withShadows(const QRect &canvas);
    // One finger moves the view, two zoom and move it, none while the pen is near or down.
    // Whether the canvas took the touch: not one that begins on the text being written.
    bool touchEvent(const QTouchEvent &touch);
    // A finger tap, at a position on the screen, with the Text tool: as a pen's press and lift there.
    void tapText(QPointF globalPos);
    // A touchpad's scroll, told by its phases: the view follows the fingers and glides on after
    // a quick lift, unless the system glides it itself (ScrollMomentum).
    void touchpadScroll(const QWheelEvent &wheel);
    // Moves the view by a wheel event's pixels, or else its turn as the scroll area would; how far
    // it moved.
    QPoint scrollByWheel(const QWheelEvent &wheel);
    // A whole notch of the mouse wheel: the view eases a step further, more for quick notches.
    void wheelNotch(const QWheelEvent &wheel);
    // Moves the view on by the time now, at each frame while it glides or eases to a notch.
    void frameTick();
    qint64 now() const;
    void settleZoom();
    QPointF middleOfView() const;

    bool pageVisible(size_t buffNum) const;
    size_t firstVisiblePage() const;
    size_t lastVisiblePage() const;
    QRect pageArea(size_t pageNum) const; // where the page lies on the canvas, rounded out
    // A tool at work on the pages, which draws on their buffers: pages drawn meanwhile are held
    // back until it is done. The hand and the erasers draw nothing on them.
    bool drawingOnPages() const;
    PageRenderer::Settings renderSettings() const override;

    // ToolHost
    PageRenderer &renderer() override;
    ToolOverlay &overlay() override;
    void updateCanvas() override;
    void updateCanvas(const QRect &rect) override;
    QPoint toEditorPlace(QPoint canvasPos) const override;
    void renderDirtyPages() override;
    void scrollBy(QPoint delta) override;
    void scrollGestureStarted() override;
    void scrollGestureEnded() override;
    void setStatusText(const QString &text) override;
    void editedTextChanged() override;
    void gestureEnded() override;
    void setInputEnabled(bool enabled) override;
    bool isInView(QPointF canvasPos) const override;
    // The canvas position of an event sent to this widget.
    QPointF fromEvent(QPointF eventPos) const;
    bool touchesDropArea(QRectF canvasRect) const override;
    void dragSelectionOut(DragOut phase, QPointF canvasPos, QRectF seen) override;

    // Makes the overlay ready ahead of the pen going down while the chosen tool uses one, and lets
    // go of it otherwise.
    void readyOverlay();

    // Pastes copies of elements in the middle of the view, as the selection.
    void pasteSelection(const QInkDoc::Selection &elements);

    QPointF pagePosToGrid(QPointF pagePos) const override;

    /*------------------------------------------------------------------------------
    | PRIVATE SLOTS
    ------------------------------------------------------------------------------*/
private slots:
    void updateAllDirtyBuffers();

    /*------------------------------------------------------------------------------
    | PRIVATE MEMBERS
    ------------------------------------------------------------------------------*/
private:
    friend class TestInput; // which checks that the overlay is ready, and what memory it takes

    QInkDoc::Editor m_editor;
    PageRenderer m_renderer; // renders m_editor's document: declared after it
    PdfRenderQueue m_pdfQueue;
    PageDrawQueue m_drawQueue; // after m_renderer and the document: stopped and waited for first
    std::vector<size_t> m_paintedPages; // those a tool paints on in this gesture: paintingOn()
    QInkDoc::Pdf::PasswordPrompt m_passwordPrompt;
    // Asks for the pictures of the PDF pages in view, then of those kept beyond it, at the canvas's
    // zoom and display scale.
    void requestPdfPages(size_t firstVisible, size_t lastVisible, size_t firstKept, size_t lastKept);
    // A PDF picture is drawn: the pages in view showing it are drawn again, now or after the gesture.
    void pdfPictureReady(const QString &entryName, int pageIndex, QSize size);

    PenStyle m_pen;
    Cursor m_penCursorChoice = Cursor::PENCIL;

    QInkDoc::Selection &m_clipboard = clipboard();

    // Pages inserted or removed: the ruler stays on the page it lies on, or the last one.
    void rulerPageInserted(size_t pageNum);
    void rulerPageRemoved(size_t pageNum);
    void rulerPageMoved(size_t from, size_t to);
    std::optional<RulerPlace> m_rulerPlace;
    // Where the ruler shows, over the view; made with the canvas.
    // A child of the viewport, beside the canvas: deleted with the canvas, which it paints from,
    // and gone if the viewport deleted it first.
    QPointer<RulerLayer> m_rulerLayer;
    // While a zoom step resizes the canvas and scrolls the view, the ruler waits to be placed
    // once, after both.
    bool m_rulerLayerHeld = false;
    // Places the ruler's layer over where the ruler lies now, unless it is held.
    void placeRulerLayer();
    // A touch whose first finger landed on the ruler, which is the ruler's whole touch: where the
    // ruler lay and where its fingers were on the screen, by id, since the fingers on it last
    // changed. Each move is measured from there, so that nothing a move rounds off adds up.
    struct RulerGrab {
        RulerPlace start;
        QHash<int, QPointF> fingers;
        // Where each finger was last seen moving: a finger that keeps still need not come with its
        // position.
        QHash<int, QPointF> latest;
    };
    std::optional<RulerGrab> m_rulerGrab;
    // How near the ruler's long edge the pen must go down to draw along it, in logical pixels.
    static constexpr qreal RulerSnapDistance = 12.0;
    // The edge the stroke under way draws along, on the ruler's page, which zooms with it: set
    // when the pen or highlighter goes down near one, until it lifts.
    struct RulerEdge {
        size_t pageNum;
        QLineF line; // in page units
    };
    std::optional<RulerEdge> m_rulerEdge;
    // The event with its position put onto that edge, if there is one.
    ToolEvent onRulerEdge(const ToolEvent &event) const;
    // Moves or turns the ruler by the fingers of a touch that is the ruler's.
    void rulerTouch(const QTouchEvent &touch);

    QAbstractScrollArea *m_scrollArea;
    // Its viewport, whose events the canvas filters, and its bars, which say where the view is:
    // known without asking the scroll area, which is half gone when the last events come.
    QWidget *m_viewport;
    QScrollBar *m_horizontalBar;
    QScrollBar *m_verticalBar;
    QPointer<QWidget> m_dropArea; // where a selection dragged leaves the page

    qreal m_zoom;
    qreal m_maxZoom = MAX_ZOOM;
    bool m_zoomBounded = false; // the last zoom asked for was larger than a document this long can have

    QString m_statusText;

    bool m_dirtyAsked = false; // renderDirtyPages has a drawing coming
    QTimer *m_updateDirtyTimer;
    // Running while zoom steps show stretched pages: when it fires, they are drawn sharp.
    QTimer m_zoomSettleTimer;
    static constexpr int ZoomSettleMilliseconds = 150;
    qint64 m_zoomStepAt = 0; // when the last zoom step came, by now()
    // Press and hold: started when the pen tip lands, stopped when it moves away or lifts.
    QTimer m_holdTimer;
    bool m_heldStill = false; // long enough, and not moved since: lifting it is what Press and Hold does
    QPointF m_holdPos; // where the pen tip landed

    bool m_inputEnabled = true;

    QCursor m_penCursor;
    QCursor m_circleCursor;
    QCursor m_rulerCursor;
    QCursor m_eraserCursor;
    QCursor m_strokeEraserCursor;

    State m_currentState;

    PointerInput m_input;
    // Whether the touch under way is left alone: it began, or went on, while the pen was near or down.
    // Set afresh when a touch begins.
    bool m_touchIgnored = false;
    // A two-finger pinch under way: the page point that stays under the point between the fingers,
    // and the zoom and the distance between the fingers it started with.
    struct PinchStart {
        size_t pageNum;
        QPointF pagePos;
        qreal zoom;
        qreal distance;
    };
    std::optional<PinchStart> m_pinch;
    // What one finger moved that the view could not follow yet, being less than a pixel.
    QPointF m_scrollRemainder;
    // After a quick flick the view glides on, slowing down, a frame at a time: where it is comes
    // from the time since the lift, so that it covers the same distance at any frame rate.
    Glide m_glide;
    class FrameClock *m_frameClock;
    QElapsedTimer m_elapsed;
    Qt::KeyboardModifiers m_modifiers;
    Qt::KeyboardModifiers m_knownModifiers; // what Qt knew of them when the system was asked
    QElapsedTimer m_modifiersAsked;
    std::function<qint64()> m_clock;
    QPoint m_glideApplied; // how far the glide has moved the view so far, in whole pixels
    bool m_touchCaughtGlide = false; // the touch under way caught a glide: it taps nothing
    bool m_touchWasMulti = false; // the touch under way has had two fingers down: it glides nowhere
    bool m_scrollGesture = false; // the Hand tool drags the view
    bool m_touchpadMomentum = false; // the system glides the touchpad's scroll under way itself
    // The view easing to where wheel notches take it: from where it was at the last notch, at ms.
    struct WheelMove {
        QPointF from;
        QPointF to;
        qint64 ms;
    };
    std::optional<WheelMove> m_wheelMove;
    WheelAcceleration m_wheelAcceleration;
    QPointF m_wheelRemainder; // what a touchpad moved that the view could not follow yet
    // When each wheel last turned by part of a notch: such a wheel's whole notches are only quick
    // turns, the scroll area's as its parts are.
    QHash<const QPointingDevice *, qint64> m_fineWheels;

    Tool m_currentTool;
    std::optional<Tool> m_lentTool;
    std::array<PenButtons::Action, 4> m_buttonActions{PenButtons::defaultAction(PenButtons::Button::EraserEnd),
                                                      PenButtons::defaultAction(PenButtons::Button::First),
                                                      PenButtons::defaultAction(PenButtons::Button::Second),
                                                      PenButtons::defaultAction(PenButtons::Button::PressAndHold)};
    // The tool the gesture going on (pen down to pen up) goes to.
    CanvasTool *m_gestureTool = nullptr;
    Qt::MouseButton m_gestureButton = Qt::NoButton;
    bool m_gestureFromTablet = false;
    // The pen went down on the text being written: until it lifts, it is the editor's.
    bool m_tabletToEditor = false;
    // The side button held with the pen in the air that lends the tool, for the tip to use until
    // the button is let go.
    Qt::MouseButton m_lendingButton = Qt::NoButton;
    ToolEvent m_lastToolEvent;
    // The same where the pen really is, before the ruler's edge took it: what a tool press and hold
    // lends starts from.
    ToolEvent m_lastRawToolEvent;

    bool m_snapToGrid;
    qreal m_gridWidth; // what snap to grid snaps to, 5 mm

    qreal m_minWidthMultiplier = 0.0;
    qreal m_maxWidthMultiplier = 1.25;
    bool m_pressureEnabled = true;

    PenTool m_penTool{*this};
    ToolOverlay m_overlay;
    HighlighterTool m_highlighterTool{*this};
    HandTool m_handTool{*this};
    EraserTool m_eraserTool{*this, EraserTool::Mode::Cut};
    EraserTool m_strokeEraserTool{*this, EraserTool::Mode::WholeStrokes};
    ShapeTool m_lineTool{*this, Shape::Line};
    ShapeTool m_arrowTool{*this, Shape::Arrow};
    ShapeTool m_doubleArrowTool{*this, Shape::DoubleArrow};
    ShapeTool m_rectTool{*this, Shape::Rectangle};
    ShapeTool m_squareTool{*this, Shape::Square};
    ShapeTool m_ellipseTool{*this, Shape::Ellipse};
    ShapeTool m_circleTool{*this, Shape::Circle};
    ShapeTool m_triangleTool{*this, Shape::Triangle};
    ShapeTool m_rightTriangleTool{*this, Shape::RightTriangle};
    ShapeTool m_polygonTool{*this, Shape::Polygon};
    ShapeTool m_axesTool{*this, Shape::Axes};
    SelectTool m_selectTool{*this, SelectTool::Shape::Lasso};
    SelectTool m_rectSelectTool{*this, SelectTool::Shape::Rectangle};
    SelectionTransformTool m_selectionTransformTool{*this};
    TextTool m_textTool{*this, this};
};

#endif // WIDGET_H
