// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/widget.h"
#include "app/canvas/frameclock.h"
#include "app/canvas/rulerlayer.h"
#include "app/input/penproximity.h"
#include "app/penpresets.h"
#include "core/editing/commands.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/xmltext.h"
#include "core/logging.h"
#include "core/model/image.h"

#include <QAbstractScrollArea>
#include <QApplication>
#include <QBitmap>
#include <QClipboard>
#include <QCursor>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QInputDevice>
#include <QMimeData>
#include <QMouseEvent>
#include <QNativeGestureEvent>
#include <QPixmap>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScrollBar>
#include <QTimer>
#include <QTouchEvent>
#include <QUrl>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

#define ZOOM_STEP 1.2

#include <QPainter>
#include <QRectF>

namespace
{

// The clipboard of all windows, deleted along with the application object.
std::unique_ptr<QInkDoc::Selection> sharedClipboard;

void deleteSharedClipboard()
{
    sharedClipboard.reset();
}

}

Widget::Widget(QAbstractScrollArea *scrollArea)
    : m_renderer(m_editor.document())
    , m_scrollArea(scrollArea)
    , m_viewport(scrollArea->viewport())
    , m_horizontalBar(scrollArea->horizontalScrollBar())
    , m_verticalBar(scrollArea->verticalScrollBar())
{
    m_currentState = State::IDLE;
    m_renderer.setPdfPictures(&m_pdfQueue);
    // Never while the pen is at work: PDF pictures drawn meanwhile wait until it is up.
    m_pdfQueue.setHold([this]() {
        return drawingOnPages();
    });
    connect(&m_pdfQueue, &PdfRenderQueue::ready, this, &Widget::pdfPictureReady);
    // Pages are drawn on worker threads, and laid in as they come; nor while the pen is at work.
    m_renderer.setQueue(&m_drawQueue);
    // Only the pages a tool paints on (paintingOn()): the others are laid in as they come, the
    // pages under a selection being moved too.
    m_renderer.setHold([this](size_t pageNum) {
        return drawingOnPages() && std::find(m_paintedPages.cbegin(), m_paintedPages.cend(), pageNum) != m_paintedPages.cend();
    });
    // The queue's only receiver: take() moves the result, its picture with it, into the buffer.
    connect(&m_drawQueue, &PageDrawQueue::drawn, this, [this](PageDrawResult &result) {
        const size_t pageNum = result.request.pageNum;
        if (m_renderer.take(std::move(result))) {
            updateCanvas(pageArea(pageNum));
            if (pageNum == currentPage() && !drawingOnPages()) {
                readyOverlay(); // of the picture's size
            }
        }
    });
    // Once the pen is up, they are shown.
    for (auto signal : {&Widget::settled, &Widget::stateChanged, &Widget::gestureFinished}) {
        connect(this, signal, this, [this]() {
            if (!drawingOnPages()) {
                m_pdfQueue.releaseHeld();
                for (const size_t pageNum : m_renderer.releaseHeld()) {
                    updateCanvas(pageArea(pageNum));
                }
            }
        });
    }

    setAcceptDrops(true);

    // setup cursors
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

    // What the undo commands change in the editor, the canvas shows.
    connect(&m_editor, &QInkDoc::Editor::pageInserted, this, [this](size_t pageNum) {
        rulerPageInserted(pageNum);
        m_renderer.insertPage(pageNum);
        fitCanvas();
        // Drawn only if in view, as every page: a PDF of many pages inserted is not drawn whole.
        updateAllPageBuffers();
        updateCanvas();
    });
    connect(&m_editor, &QInkDoc::Editor::pageRemoved, this, [this](size_t pageNum) {
        rulerPageRemoved(pageNum);
        m_renderer.removePage(pageNum);
        updateAllPageBuffers(); // the next page moves into view, and may have no buffer yet
        fitCanvas();
        updateCanvas();
    });
    connect(&m_editor, &QInkDoc::Editor::pageMoved, this, [this](size_t from, size_t to) {
        rulerPageMoved(from, to);
        m_renderer.movePage(from, to);
        updateAllPageBuffers(); // pages of other sizes may now be in view
        fitCanvas();
        updateCanvas();
    });
    connect(&m_editor, &QInkDoc::Editor::pageChanged, this, [this](size_t pageNum) {
        // Its picture is shown, stretched if its size changed, until the page is drawn again.
        m_renderer.pageChangedWhole(pageNum);
        fitCanvas();
        updateAllPageBuffers();
        updateCanvas();
    });
    connect(&m_editor, &QInkDoc::Editor::selectionShown, this, [this](bool shown) {
        if (shown) {
            m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        } else {
            m_editor.selection().dropBuffer(); // tens of megabytes, for nothing seen
        }
        setCurrentState(shown ? State::SELECTED : State::IDLE);
        updateCanvas();
    });

    m_currentTool = Tool::PEN;
    setCursor(QCursor(penCursorBitmap));
    setMouseTracking(true); // the pointer is the arrow beside the pages

    m_editor.document() = QInkDoc::Document();

    m_pen.color = QInkDoc::black;
    m_pen.width = PenPresets::defaultWidth();
    m_pen.pattern = QInkDoc::solidLinePattern;
    m_zoom = 1.0;

    m_snapToGrid = false;
    m_gridWidth = 14.1732;

    m_updateDirtyTimer = new QTimer(this);
    connect(m_updateDirtyTimer, &QTimer::timeout, this, &Widget::updateAllDirtyBuffers);
    m_updateDirtyTimer->setInterval(15);

    // Long enough for the next of a quick run of zoom steps, such as a held Ctrl and +, to come in.
    m_zoomSettleTimer.setSingleShot(true);
    m_zoomSettleTimer.setInterval(ZoomSettleMilliseconds);
    connect(&m_zoomSettleTimer, &QTimer::timeout, this, [this] {
        if (m_clock && now() - m_zoomStepAt < ZoomSettleMilliseconds) {
            m_zoomSettleTimer.start(); // not yet by the tests' clock
            return;
        }
        settleZoom();
    });
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(600);
    connect(&m_holdTimer, &QTimer::timeout, this, &Widget::holdTimePassed);
    connect(PenProximity::watch(), &PenProximity::left, this, &Widget::penLeft);
    // Any other input stops a glide: the pen coming near, about to write, and the scroll bars taken.
    m_frameClock = new FrameClock(this);
    connect(m_frameClock, &FrameClock::tick, this, &Widget::frameTick);
    m_elapsed.start();
    connect(PenProximity::watch(), &PenProximity::entered, this, &Widget::stopGlide);
    // The scroll area scrolling meanwhile, by the keys, the wheel or the scroll bars, also stops one.
    for (QScrollBar *bar : {m_horizontalBar, m_verticalBar}) {
        connect(bar, &QScrollBar::sliderPressed, this, &Widget::stopGlide);
        connect(bar, &QScrollBar::actionTriggered, this, &Widget::stopGlide);
        connect(bar, &QScrollBar::valueChanged, this, &Widget::scrolled);
        bar->setSingleStep(20); // as far as a QScrollArea goes
    }
    // Its values count from the canvas's left, whichever way the language reads.
    m_horizontalBar->setLayoutDirection(Qt::LeftToRight);

    // It covers the view, and paints all of it: Qt need not paint anything under it first.
    setParent(m_viewport);
    setAttribute(Qt::WA_OpaquePaintEvent);
    show(); // once the scroll area is
    layOut();
    // Touch, and the wheel and touchpad beside the pages, reach the canvas through its viewport,
    // which is as large as the view: fingers in the margins move and zoom the pages too, and two
    // fingers with one on a page and one beside it are one pinch. Qt's pan gesture of the scroll
    // area would move the view a second time.
    m_viewport->installEventFilter(this);
    m_viewport->setAttribute(Qt::WA_AcceptTouchEvents);
    m_viewport->ungrabGesture(Qt::PanGesture);
    m_viewport->setAttribute(Qt::WA_OpaquePaintEvent); // the canvas covers it
    // Over the canvas, made after it so that it lies on top.
    m_rulerLayer = new RulerLayer(this);
}

Widget::~Widget()
{
    delete m_rulerLayer; // it paints from the canvas
}

QInkDoc::Editor &Widget::editor()
{
    return m_editor;
}

const QInkDoc::Editor &Widget::editor() const
{
    return m_editor;
}

QPointF Widget::toView(QPointF canvasPos) const
{
    return canvasPos + QPointF(canvasRect().topLeft());
}

QPointF Widget::fromView(QPointF viewPos) const
{
    return viewPos - QPointF(canvasRect().topLeft());
}

QPointF Widget::toGlobal(QPointF canvasPos) const
{
    return m_viewport->mapToGlobal(toView(canvasPos));
}

QPointF Widget::fromGlobal(QPointF globalPos) const
{
    return fromView(m_viewport->mapFromGlobal(globalPos));
}

QRect Widget::canvasRect() const
{
    const QPoint scroll(m_horizontalBar->value(), m_verticalBar->value());
    return QRect(m_place.origin(scroll), m_place.canvas);
}

QPointF Widget::fromEvent(QPointF eventPos) const
{
    return fromView(eventPos); // the widget lies where the view does
}

QPoint Widget::toEditorPlace(QPoint canvasPos) const
{
    return canvasPos + canvasRect().topLeft();
}

QAbstractScrollArea *Widget::scrollArea() const
{
    return m_scrollArea;
}

void Widget::cloneFrom(const Widget &other)
{
    m_editor.document() = other.m_editor.document();
    m_editor.document().forgetFileName();
    // An untitled copy is saved nowhere: anything on its pages is a change to keep or not.
    const auto &pages = m_editor.document().pages;
    if (std::any_of(pages.cbegin(), pages.cend(), [](const QInkDoc::Page &page) {
            return !page.elements().empty();
        })) {
        m_editor.document().setDocumentChanged(true);
    }
    m_renderer.copyBuffersFrom(other.m_renderer);
    m_editor.selection() = other.m_editor.selection();
    m_zoom = other.m_zoom;
    // At the zoom above. The state follows: SELECTED or IDLE, not what the other canvas is in the
    // middle of, such as writing text.
    m_editor.setSelectionShown(other.m_editor.isSelectionShown());
    layOut(); // the zoom is set already: nothing that zooms would
}

const std::vector<QPixmap> &Widget::pageBuffers() const
{
    return m_renderer.buffers();
}

PdfRenderQueue &Widget::pdfQueue()
{
    return m_pdfQueue;
}

PageDrawQueue &Widget::drawQueue()
{
    return m_drawQueue;
}

const PageRenderer &Widget::pageRenderer() const
{
    return m_renderer;
}

PageRenderer &Widget::pageRenderer()
{
    return m_renderer;
}

void Widget::setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt)
{
    m_passwordPrompt = std::move(prompt);
}

void Widget::requestPdfPages(size_t firstVisible, size_t lastVisible, size_t firstKept, size_t lastKept)
{
    const QInkDoc::PageList &pages = m_editor.document().pages;
    std::vector<PdfRenderQueue::Request> wanted;
    if (!pages.empty()) {
        const auto want = [&](size_t i) {
            const QInkDoc::Page &page = pages[i];
            if (page.hasPdf()) {
                wanted.push_back({page.pdf(), page.pdfPage(), PageRenderer::pictureSize(page, renderSettings())});
            }
        };
        // Those in view first, then those kept beyond it, nearest first: their pages are drawn
        // with them, not once without and again with.
        lastVisible = std::min(lastVisible, pages.size() - 1);
        firstVisible = std::min(firstVisible, lastVisible);
        lastKept = std::min(std::max(lastKept, lastVisible), pages.size() - 1);
        firstKept = std::min(firstKept, firstVisible);
        for (size_t i = firstVisible; i <= lastVisible; ++i) {
            want(i);
        }
        for (size_t d = 1; lastVisible + d <= lastKept || firstVisible >= firstKept + d; ++d) {
            if (lastVisible + d <= lastKept) {
                want(lastVisible + d);
            }
            if (firstVisible >= firstKept + d) {
                want(firstVisible - d);
            }
        }
    }
    m_pdfQueue.keepOnly(QInkDoc::pdfEntryNames(pages));
    m_pdfQueue.request(wanted);
}

void Widget::pdfPictureReady(const QString &entryName, int pageIndex, QSize size)
{
    // Not while zoom steps show stretched pages: they are drawn when it settles.
    if (m_zoomSettleTimer.isActive()) {
        return;
    }
    Q_UNUSED(entryName)
    Q_UNUSED(pageIndex)
    Q_UNUSED(size)
    // The pages showing it are drawn again with it: their pictures are of another PDF picture.
    updateAllPageBuffers();
}

PageRenderer::Settings Widget::renderSettings() const
{
    return {m_zoom, devicePixelRatio()};
}

QString Widget::statusText() const
{
    return m_statusText;
}

qreal Widget::zoom() const
{
    return m_zoom;
}

void Widget::paintingOn(size_t pageNum)
{
    if (std::find(m_paintedPages.cbegin(), m_paintedPages.cend(), pageNum) == m_paintedPages.cend()) {
        m_paintedPages.push_back(pageNum);
    }
}

qreal Widget::paintZoom(size_t pageNum) const
{
    const qreal zoom = m_renderer.bufferZoom(pageNum);
    return zoom > 0.0 ? zoom : m_zoom;
}

QInkDoc::Selection &Widget::clipboard()
{
    if (!sharedClipboard) {
        sharedClipboard = std::make_unique<QInkDoc::Selection>();
        // Copied text holds fonts, which must not outlive the application.
        qAddPostRoutine(deleteSharedClipboard);
    }
    return *sharedClipboard;
}

void Widget::enableInput()
{
    qCDebug(lcInput) << "Input enabled";
    m_inputEnabled = true;
}

void Widget::disableInput()
{
    qCDebug(lcInput) << "Input disabled";
    m_inputEnabled = false;
}

bool Widget::inputEnabled()
{
    return m_inputEnabled;
}

void Widget::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    updateAllPageBuffers();
}

size_t Widget::firstVisiblePage() const
{
    return pageLayout().pageAt(fromView(QPointF(0, 0)).y());
}

size_t Widget::lastVisiblePage() const
{
    return pageLayout().pageAt(fromView(QPointF(0, m_viewport->height())).y());
}

QRect Widget::pageArea(size_t pageNum) const
{
    const QInkDoc::PageLayout layout = pageLayout();
    const QInkDoc::Page &page = m_editor.document().pages.at(pageNum);
    return QRectF(layout.pageLeft(pageNum), layout.pageTop(pageNum), page.pixelWidth(m_zoom, 1), page.pixelHeight(m_zoom, 1)).toAlignedRect();
}

bool Widget::pageVisible(size_t buffNum) const
{
    size_t firstVisiblePangeNum = firstVisiblePage();
    size_t lastVisiblePangeNum = lastVisiblePage();

    if (buffNum >= firstVisiblePangeNum && buffNum <= lastVisiblePangeNum) {
        return true;
    } else {
        return false;
    }
}

void Widget::updateAllPageBuffers(bool force)
{
    if (m_zoomSettleTimer.isActive()) {
        return; // zoom steps show stretched pages: they are drawn once the zoom settles
    }
    if (force) {
        m_renderer.forgetPictures();
    }
    // Pages within a view's height above and below it are kept drawn too, for scrolling to them.
    const QInkDoc::PageLayout layout = pageLayout();
    const qreal viewTop = fromView(QPointF(0, 0)).y();
    const qreal viewHeight = m_viewport->height();
    const size_t firstKept = layout.pageAt(std::max(0.0, viewTop - viewHeight));
    const size_t lastKept = layout.pageAt(viewTop + 2 * viewHeight);
    const size_t firstVisible = firstVisiblePage();
    const size_t lastVisible = lastVisiblePage();
    m_renderer.requestPages(renderSettings(), firstVisible, lastVisible, firstKept, lastKept);
    requestPdfPages(firstVisible, lastVisible, firstKept, lastKept);
}

void Widget::updateAllDirtyBuffers()
{
    // Dirty regions are drawn into buffers of the canvas's zoom.
    if (m_zoomSettleTimer.isActive()) {
        settleZoom();
    }
    m_renderer.renderDirty(renderSettings());
    // Asked for again only if a page in view is not current: a region of another size not drawn,
    // or a page not yet drawn. Not at every eraser move or text tick otherwise.
    if (const size_t count = m_editor.document().pages.size(); count > 0) {
        const size_t last = std::min(lastVisiblePage(), count - 1);
        for (size_t i = firstVisiblePage(); i <= last; ++i) {
            if (!m_renderer.current(i, renderSettings())) {
                updateAllPageBuffers();
                break;
            }
        }
    }
    updateCanvas();
}

PageRenderer &Widget::renderer()
{
    return m_renderer;
}

ToolOverlay &Widget::overlay()
{
    return m_overlay;
}

void Widget::readyOverlay()
{
    // The chosen tool's, not one lent for a gesture: the eraser end leaves the highlighter's ready.
    if (canvasTool(m_currentTool)->usesOverlay()) {
        m_overlay.fit(m_renderer, currentPage());
    } else {
        m_overlay.drop();
    }
}

void Widget::setPressureEnabled(bool enabled)
{
    m_pressureEnabled = enabled;
}

bool Widget::pressureEnabled() const
{
    return m_pressureEnabled;
}

PenStyle Widget::penStyle() const
{
    return m_pen;
}

void Widget::setPenColor(const QColor &color)
{
    m_pen.color = color;
    if (m_currentState == State::SELECTED) {
        m_editor.undoStack().push(new ChangeColorOfSelectionCommand(&m_editor, color));
        m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        updateCanvas();
    }
    emit penChanged();
}

void Widget::setShapeFill(int fill)
{
    m_pen.fill = fill;
}

void Widget::setPenWidth(qreal width)
{
    m_pen.width = width;
    if (m_currentState == State::SELECTED) {
        m_editor.undoStack().push(new ChangePenWidthOfSelectionCommand(&m_editor, width));
        m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        updateCanvas();
    }
    emit penChanged();
}

void Widget::setPenPattern(const QVector<qreal> &pattern)
{
    m_pen.pattern = pattern;
    if (m_currentState == State::SELECTED) {
        m_editor.undoStack().push(new ChangePatternOfSelectionCommand(&m_editor, pattern));
        m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        updateCanvas();
    }
    emit penChanged();
}

void Widget::setPenFont(const QFont &font)
{
    m_pen.font = font;
    if (m_currentState == State::SELECTED) {
        m_editor.undoStack().push(new ChangeFontOfSelectionCommand(&m_editor, font));
        m_editor.selection().finalize();
        m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        updateCanvas();
    }
    emit penChanged();
}

Widget::Cursor Widget::penCursor() const
{
    return m_penCursorChoice;
}

void Widget::setPenCursor(Cursor cursor)
{
    QString image;
    switch (cursor) {
    case Cursor::PENCIL:
        image = QStringLiteral(":/images/penCursor3.png");
        break;
    case Cursor::DOT:
        image = QStringLiteral(":/images/dotCursor.png");
        break;
    }
    if (image.isEmpty()) {
        return; // not a cursor of this version, such as a setting stored by another
    }
    m_penCursorChoice = cursor;
    QPixmap pixmap(image);
    pixmap.setMask(pixmap.mask());
    m_penCursor = QCursor(pixmap, -1, -1);
    showCursor(m_cursorBeside);
    emit penChanged();
}

void Widget::updateCanvas()
{
    update(withShadows(canvasRect()) & rect());
}

void Widget::updateCanvas(const QRect &rect)
{
    update(rect.translated(canvasRect().topLeft()) & this->rect());
}

void Widget::renderDirtyPages()
{
    // Once for all the moves handled together: when QInk falls behind, many pen events come at once,
    // and each drawing asked for holds the page as it was until its result is taken, after them all.
    if (std::exchange(m_dirtyAsked, true)) {
        return;
    }
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_dirtyAsked = false;
            updateAllDirtyBuffers();
        },
        Qt::QueuedConnection);
}

void Widget::scrollBy(QPoint delta)
{
    const QPoint from(m_horizontalBar->value(), m_verticalBar->value());
    m_horizontalBar->setValue(from.x() + delta.x());
    m_verticalBar->setValue(from.y() + delta.y());
    const QPoint moved = QPoint(m_horizontalBar->value(), m_verticalBar->value()) - from;
    if (m_scrollGesture && !moved.isNull()) {
        m_glide.moved(now(), moved);
    }
}

void Widget::scrollGestureStarted()
{
    m_scrollGesture = true;
    m_glide.begin(now());
    m_wheelMove.reset();
    m_frameClock->stop();
}

void Widget::scrollGestureEnded()
{
    if (std::exchange(m_scrollGesture, false) && m_glide.release(now())) {
        m_glideApplied = QPoint();
        m_frameClock->start();
    }
}

void Widget::setClockForTests(std::function<qint64()> clock)
{
    m_clock = std::move(clock);
}

qint64 Widget::now() const
{
    return m_clock ? m_clock() : m_elapsed.elapsed();
}

bool Widget::isGliding() const
{
    return m_glide.isRunning();
}

void Widget::stopGlide()
{
    m_glide.stop();
    m_wheelMove.reset();
    m_frameClock->stop();
}

void Widget::wheelNotch(const QWheelEvent &wheel)
{
    const qint64 ms = now();
    m_glide.stop();
    // Each notch a step of the system's wheel lines, as the scroll area moves, times how quick it is.
    const qreal lines = m_wheelAcceleration.notch(ms) * QApplication::wheelScrollLines();
    const QPointF notches = QPointF(wheel.angleDelta()) / 120.0;
    const QPointF at(m_horizontalBar->value(), m_verticalBar->value());
    // Notches during a move add to where it goes.
    QPointF to =
        (m_wheelMove ? m_wheelMove->to : at) - QPointF(notches.x() * lines * m_horizontalBar->singleStep(), notches.y() * lines * m_verticalBar->singleStep());
    to = QPointF(std::clamp<qreal>(to.x(), m_horizontalBar->minimum(), m_horizontalBar->maximum()),
                 std::clamp<qreal>(to.y(), m_verticalBar->minimum(), m_verticalBar->maximum()));
    m_wheelMove = WheelMove{at, to, ms};
    m_frameClock->start();
}

void Widget::touchpadScroll(const QWheelEvent &wheel)
{
    switch (wheel.phase()) {
    case Qt::ScrollBegin: {
        stopGlide();
        m_glide.begin(now());
        m_touchpadMomentum = false;
        m_wheelRemainder = QPointF();
        const QPoint moved = scrollByWheel(wheel); // the system's glide can start with a move
        if (!moved.isNull()) {
            m_glide.moved(now(), moved);
        }
        break;
    }
    case Qt::ScrollUpdate: {
        if (m_glide.isRunning()) { // no Begin came: this is a new scroll
            stopGlide();
            m_glide.begin(now());
        }
        const QPoint moved = scrollByWheel(wheel);
        if (!moved.isNull()) {
            m_glide.moved(now(), moved);
        }
        break;
    }
    case Qt::ScrollMomentum:
        // The system's own glide, after the fingers lifted: it moves the view, not QInk's.
        if (!m_touchpadMomentum) {
            stopGlide();
            m_touchpadMomentum = true;
        }
        scrollByWheel(wheel);
        break;
    case Qt::ScrollEnd:
        if (!m_touchpadMomentum && m_glide.release(now())) {
            m_glideApplied = QPoint();
            m_frameClock->start();
        }
        break;
    case Qt::NoScrollPhase:
        break;
    }
}

QPoint Widget::scrollByWheel(const QWheelEvent &wheel)
{
    // As far as the scroll area moved the view: a turn in eighths of a degree, a notch's worth (120)
    // the system's wheel lines; the pixels only where a system sends no turn.
    QPointF delta = wheel.pixelDelta();
    const QPoint angle = wheel.angleDelta();
    if (!angle.isNull()) {
        const int lines = QApplication::wheelScrollLines();
        delta = QPointF(angle.x() / 120.0 * lines * m_horizontalBar->singleStep(), angle.y() / 120.0 * lines * m_verticalBar->singleStep());
    }
    // By whole pixels, the rest kept for the next event.
    delta += m_wheelRemainder;
    const QPoint whole = delta.toPoint();
    m_wheelRemainder = delta - QPointF(whole);
    const QPoint from(m_horizontalBar->value(), m_verticalBar->value());
    m_horizontalBar->setValue(from.x() - whole.x());
    m_verticalBar->setValue(from.y() - whole.y());
    return QPoint(m_horizontalBar->value(), m_verticalBar->value()) - from;
}

void Widget::frameTick()
{
    const qint64 ms = now();
    if (m_glide.isRunning()) {
        // By whole pixels, as the scroll bars move; the rest goes with the next frame.
        const QPoint move = m_glide.offsetAt(ms).toPoint() - m_glideApplied;
        m_glideApplied += move;
        const QPoint from(m_horizontalBar->value(), m_verticalBar->value());
        m_horizontalBar->setValue(from.x() + move.x());
        m_verticalBar->setValue(from.y() + move.y());
        // An axis that could not move as far has reached the document's end.
        if (m_horizontalBar->value() - from.x() != move.x()) {
            m_glide.stopAxis(Qt::Horizontal, ms);
        }
        if (m_verticalBar->value() - from.y() != move.y()) {
            m_glide.stopAxis(Qt::Vertical, ms);
        }
        if (m_glide.finishedAt(ms)) {
            m_glide.stop();
        }
    }
    if (m_wheelMove) {
        // Easing out: quick at first, slowing down as it arrives.
        const qreal done = std::clamp((ms - m_wheelMove->ms) / m_wheelAcceleration.tuning().animationMs, 0.0, 1.0);
        const QPointF at = m_wheelMove->from + (m_wheelMove->to - m_wheelMove->from) * (1 - std::pow(1 - done, 3));
        m_horizontalBar->setValue(qRound(at.x()));
        m_verticalBar->setValue(qRound(at.y()));
        if (done >= 1) {
            m_wheelMove.reset();
        }
    }
    if (!m_glide.isRunning() && !m_wheelMove) {
        m_frameClock->stop();
    }
}

void Widget::editedTextChanged()
{
    emit unsavedTextChanged();
}

void Widget::gestureEnded()
{
    emit gestureFinished();
}

bool Widget::drawingOnPages() const
{
    switch (m_currentState) {
    case State::DRAWING:
    case State::HIGHLIGHTING:
    case State::SHAPING:
    case State::SELECTING:
    case State::MOVING_SELECTION:
    case State::RESIZING_SELECTION:
    case State::ROTATING_SELECTION:
        return true;
    case State::IDLE:
    case State::TEXTING:
    case State::SELECTED:
        break;
    }
    // The hand scrolls the pages and the erasers change the document: none paints on the pictures,
    // and what they change is shown as it is drawn.
    return m_gestureTool != nullptr && m_gestureTool != &m_handTool && m_gestureTool != &m_eraserTool && m_gestureTool != &m_strokeEraserTool;
}

bool Widget::gestureUnderWay() const
{
    switch (m_currentState) {
    case State::DRAWING:
    case State::HIGHLIGHTING:
    case State::SHAPING:
    case State::SELECTING:
    case State::MOVING_SELECTION:
    case State::RESIZING_SELECTION:
    case State::ROTATING_SELECTION:
        return true;
    case State::IDLE:
    case State::TEXTING:
    case State::SELECTED:
        break;
    }
    return m_eraserTool.isErasing() || m_strokeEraserTool.isErasing();
}

QInkDoc::Document Widget::snapshot() const
{
    QInkDoc::Document document = m_editor.document();
    if (const QInkDoc::Selection &selection = m_editor.selection(); m_editor.isSelectionShown() && selection.pageNum() < document.pages.size()) {
        for (const auto &element : selection.elements()) {
            std::unique_ptr<QInkDoc::Element> shown = element->clone();
            shown->transform(selection.pendingTransform()); // a gesture under way
            document.pages.edit(selection.pageNum()).appendElement(std::move(shown));
        }
    }
    m_textTool.putOpenTextOn(document);
    return document;
}

bool Widget::hasUnsavedText() const
{
    return m_textTool.hasUnsavedText();
}

void Widget::setStatusText(const QString &text)
{
    m_statusText = text;
    emit statusTextChanged(text);
}

void Widget::setInputEnabled(bool enabled)
{
    if (enabled) {
        enableInput();
    } else {
        disableInput();
    }
}

// The point nearest to pos on a whole pixel of what is painted on. At a display scale such as 125 %
// a page's place falls between pixels, and Qt rounds a picture copied there one way or another,
// depending on the area repainted: small repaints showed what was there a pixel off.
static QPointF onDevicePixel(const QPainter &painter, QPointF pos)
{
    const QTransform toDevice = painter.deviceTransform();
    const QPointF onDevice = toDevice.map(pos);
    return toDevice.inverted().map(QPointF(std::round(onDevice.x()), std::round(onDevice.y())));
}

void Widget::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);
    paintDesk(painter, event->region());
    // The rest in canvas positions, and on the canvas alone.
    const QRect canvas = canvasRect();
    const QRect area = (event->rect() & canvas).translated(-canvas.topLeft());
    if (area.isEmpty()) {
        return;
    }
    painter.translate(canvas.topLeft());
    painter.setClipRect((canvas & rect()).translated(-canvas.topLeft())); // not all of it: scaled, its height may be past an int
    const std::vector<QPixmap> &buffers = m_renderer.buffers();

    const qreal dpr = devicePixelRatio();
    const QInkDoc::PageLayout layout = pageLayout();
    const bool selectionShown = m_currentState == State::SELECTING || m_currentState == State::SELECTED || m_currentState == State::MOVING_SELECTION
        || m_currentState == State::RESIZING_SELECTION || m_currentState == State::ROTATING_SELECTION;
    qreal pageTop = 0.0;
    for (size_t i = 0; i < buffers.size(); ++i) {
        const QPixmap &buffer = buffers.at(i);
        const QInkDoc::Page &page = m_editor.document().pages.at(i);
        const qreal pageHeight = page.pixelHeight(m_zoom, 1);
        // Only pages in the area repainted, or in the gaps beside them, where what a tool draws
        // at a page's edge may reach: a long document has thousands. The selection's page always,
        // as a selection may reach past it.
        constexpr qreal Gap = QInkDoc::PageLayout::PageGap;
        if ((pageTop + pageHeight + Gap < area.top() || pageTop - Gap > area.bottom() + 1) && !(selectionShown && i == m_editor.selection().pageNum())) {
            pageTop += pageHeight + QInkDoc::PageLayout::PageGap;
            continue;
        }
        // Each page painted with the painter's origin at its top left, and its whole picture, of
        // which the painter shows the area repainted.
        painter.save();
        painter.translate(onDevicePixel(painter, QPointF(layout.pageLeft(i), pageTop)));
        const QRectF rectSource(0.0, 0.0, buffer.width(), buffer.height());
        const QRectF rectTarget(0.0, 0.0, page.pixelWidth(m_zoom, dpr) / dpr, page.pixelHeight(m_zoom, dpr) / dpr);

        if (buffer.width() == 0 || buffer.height() == 0) {
            // Not drawn yet, as a page coming into view during zoom steps: blank paper until it is.
            painter.fillRect(rectTarget, page.backgroundColor());
        } else if (rectSource.size() != rectTarget.size() * dpr) {
            // Drawn at another zoom, during zoom steps: stretched until it is drawn sharp, or as
            // sharp as a picture may be.
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawPixmap(rectTarget, buffer, rectSource);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        } else {
            painter.drawPixmap(rectTarget, buffer, rectSource);
        }

        if (m_gestureTool) {
            m_gestureTool->paintOverPage(painter, i, rectTarget, rectSource);
        }
        // What the chosen tool keeps between gestures, such as a polygon's corners.
        if (CanvasTool *chosen = canvasTool(m_currentTool); chosen != m_gestureTool) {
            chosen->paintOverPage(painter, i, rectTarget, rectSource);
        }

        if (selectionShown && i == m_editor.selection().pageNum()) {
            m_editor.selection().paint(painter, m_zoom);
        }

        painter.restore();
        pageTop += pageHeight + QInkDoc::PageLayout::PageGap;
    }
}

void Widget::setRulerShown(bool shown)
{
    if (shown == rulerShown()) {
        return;
    }
    if (shown) {
        const QPointF middle = fromView(middleOfView());
        const QInkDoc::PageLayout layout = pageLayout();
        const size_t pageNum = layout.pageAt(middle.y());
        m_rulerPlace = RulerPlace{pageNum, layout.toPage(middle, pageNum), 0.0};
    } else {
        // Fingers on it do nothing more until they lift, as when the pen comes near.
        if (m_rulerGrab) {
            m_touchIgnored = true;
            m_rulerGrab.reset();
        }
        m_rulerPlace.reset();
    }
    placeRulerLayer();
    emit rulerShownChanged(shown);
}

bool Widget::rulerShown() const
{
    return m_rulerPlace.has_value();
}

const std::optional<Widget::RulerPlace> &Widget::rulerPlace() const
{
    return m_rulerPlace;
}

void Widget::setRulerPlace(const RulerPlace &place)
{
    if (!m_rulerPlace) {
        return;
    }
    m_rulerPlace = place;
    m_rulerPlace->pageNum = std::min(place.pageNum, m_editor.document().pages.size() - 1);
    placeRulerLayer();
}

void Widget::placeRulerLayer()
{
    if (m_rulerLayer && !m_rulerLayerHeld) {
        m_rulerLayer->place();
    }
}

Ruler Widget::ruler() const
{
    Ruler shown;
    if (m_rulerPlace) {
        shown.centre = pageLayout().toCanvas(m_rulerPlace->pagePos, m_rulerPlace->pageNum);
        shown.angle = m_rulerPlace->angle;
    }
    shown.pixelsPerMm = m_zoom * 72.0 / 25.4; // the page's millimetres: 72 points an inch
    return shown;
}

QRect Widget::rulerRect() const
{
    if (!m_rulerPlace) {
        return QRect();
    }
    return ruler().outline().boundingRect().toAlignedRect().adjusted(-3, -3, 3, 3);
}

void Widget::rulerPageInserted(size_t pageNum)
{
    if (m_rulerPlace && pageNum <= m_rulerPlace->pageNum) {
        ++m_rulerPlace->pageNum;
        // A finger dragging it goes on from its page.
        if (m_rulerGrab) {
            m_rulerGrab->start.pageNum = m_rulerPlace->pageNum;
        }
    }
}

void Widget::rulerPageRemoved(size_t pageNum)
{
    if (!m_rulerPlace) {
        return;
    }
    if (pageNum < m_rulerPlace->pageNum) {
        --m_rulerPlace->pageNum;
    }
    // Its own page gone, it lies on the page that took its place, or the last one.
    m_rulerPlace->pageNum = std::min(m_rulerPlace->pageNum, m_editor.document().pages.size() - 1);
    if (m_rulerGrab) {
        m_rulerGrab->start.pageNum = m_rulerPlace->pageNum;
    }
    updateCanvas();
    placeRulerLayer();
}

void Widget::rulerPageMoved(size_t from, size_t to)
{
    if (!m_rulerPlace) {
        return;
    }
    size_t &page = m_rulerPlace->pageNum;
    if (page == from) {
        page = to;
    } else if (from < page && page <= to) {
        --page;
    } else if (to <= page && page < from) {
        ++page;
    }
    if (m_rulerGrab) {
        m_rulerGrab->start.pageNum = page;
    }
    updateCanvas();
    placeRulerLayer();
}

void Widget::handlePointer(const PointerEvent &event)
{
    using Phase = PointerEvent::Phase;
    const char *source = event.fromTablet ? "Tablet" : event.fromTouch ? "Touch" : "Mouse";
    qCDebug(lcInput) << source << static_cast<int>(event.phase) << "at" << event.pos << "pressure" << event.pressure << "button" << event.button << "buttons"
                     << event.buttons << "pointer" << event.pointerType;

    // The pen, the mouse or a tap landing stops a glide: it writes where the view is. With the
    // Hand tool it catches the glide, as a finger does (scrollGestureStarted).
    const auto stopGlideOnPress = qScopeGuard([this, press = event.phase == Phase::Press] {
        if (press && !m_scrollGesture) {
            stopGlide();
        }
    });

    // The side button lending the tool let go, whatever goes on: the tool goes back, once the tip's
    // gesture, if any, has ended.
    if (event.phase == Phase::Release && event.button != Qt::NoButton && event.button == m_lendingButton) {
        m_lendingButton = Qt::NoButton;
        if (!m_gestureTool) {
            stopLendingTool();
        }
        return;
    }

    if (!inputEnabled()) {
        // The text editor is open: lifting the pen ends editing.
        if (m_currentState == State::TEXTING && event.phase == Phase::Release) {
            m_textTool.finish();
        }
        return;
    }

    qreal pressure = event.pressure;
    if (event.fromTablet) {
        pressure = m_pressureEnabled ? m_minWidthMultiplier + pressure * (m_maxWidthMultiplier - m_minWidthMultiplier) : 1.0;
    }
    const ToolEvent rawEvent{event.pos, pressure, modifiersNow(event.phase != Phase::Move)};

    // A gesture goes to the tool that got its press, until the button that started it is released.
    // Other buttons pressed and released meanwhile change nothing. The button that started it
    // pressed again means its release was lost (Qt on Wayland drops tablet events it has no window
    // for): the gesture ends where the pen was last seen, and the press starts a new one.
    if (m_gestureTool && event.phase == Phase::Press && event.button == m_gestureButton) {
        endGesture();
    }
    // A stroke drawn along the ruler keeps to its edge; a press finds its own (startGesture).
    const ToolEvent toolEvent = event.phase == Phase::Press ? rawEvent : onRulerEdge(rawEvent);
    m_lastToolEvent = toolEvent;
    m_lastRawToolEvent = rawEvent;
    if (m_gestureTool) {
        if (event.phase == Phase::Move) {
            // A pen tip that moves more than a hand's tremor is writing, not being held.
            if ((m_holdTimer.isActive() || m_heldStill) && QLineF(event.pos, m_holdPos).length() > TapDistance) {
                noHold();
            }
            m_gestureTool->move(toolEvent);
        } else if (event.phase == Phase::Release && (event.button == m_gestureButton || event.buttons == Qt::NoButton)) {
            if (m_heldStill && !m_gestureTool->hasActed()) {
                pressAndHold();
            } else {
                endGesture();
            }
        }
        return;
    }

    if (event.phase == Phase::Press) {
        handlePress(event, toolEvent);
    }
}

Qt::KeyboardModifiers Widget::modifiersNow(bool ask)
{
    // Tablet events do not tell them everywhere, and Qt knows only of the keys pressed in its own
    // windows, so the system is asked. On X11 that waits for the X server's answer: not at every
    // move of a pen, only now and then, or when a key was pressed that Qt knows of.
    constexpr qint64 AskAgainMs = 50;
    const Qt::KeyboardModifiers known = QGuiApplication::keyboardModifiers();
    if (ask || known != m_knownModifiers || !m_modifiersAsked.isValid() || m_modifiersAsked.elapsed() >= AskAgainMs) {
        m_modifiers = QGuiApplication::queryKeyboardModifiers();
        m_knownModifiers = known;
        m_modifiersAsked.start();
    }
    return m_modifiers;
}

void Widget::handlePress(const PointerEvent &event, const ToolEvent &toolEvent)
{
    // The eraser end and the side buttons (the mouse's right and middle buttons too) do what they
    // are mapped to; the pen tip and the mouse's left button use the current tool.
    std::optional<PenButtons::Button> button;
    const bool eraserEnd = event.pointerType == QPointingDevice::PointerType::Eraser;
    const bool sideButton = event.button == Qt::RightButton || event.button == Qt::MiddleButton;
    const bool inTheAir = event.fromTablet && event.pressure <= 0.0;
    if (eraserEnd && !(sideButton && inTheAir)) { // it touches the screen
        button = PenButtons::Button::EraserEnd;
    } else if (!eraserEnd && event.pointerType != QPointingDevice::PointerType::Pen) {
        return;
    } else if (event.button == Qt::RightButton) {
        button = PenButtons::Button::First;
    } else if (event.button == Qt::MiddleButton) {
        button = PenButtons::Button::Second;
    }
    std::optional<Tool> lent;
    // A side button held in the air lends its tool to the end that touches the screen, whichever
    // it is. Not held any more, its release was lost.
    const bool touches = !button || button == PenButtons::Button::EraserEnd;
    if (touches && m_lendingButton != Qt::NoButton) {
        if (event.buttons.testFlag(m_lendingButton)) {
            lent = m_lentTool;
        } else {
            m_lendingButton = Qt::NoButton;
            stopLendingTool();
        }
    }
    if (button && !lent) {
        const PenButtons::Action action = buttonAction(*button);
        switch (action.kind) {
        case PenButtons::Action::Kind::LendTool:
            // A side button pressed with the pen in the air picks the tool, and the tip draws with
            // it. Pressed with the tip on the screen, as some drivers report it, it draws at once.
            if (inTheAir && *button != PenButtons::Button::EraserEnd) {
                m_lendingButton = event.button;
                lendTool(action.tool);
                return;
            }
            lent = action.tool;
            break;
        case PenButtons::Action::Kind::QuickMenu:
            disableInput();
            emit quickmenu(event.pos);
            return;
        case PenButtons::Action::Kind::Undo:
            undo();
            return;
        case PenButtons::Action::Kind::Nothing:
            return;
        }
    }
    m_gestureButton = event.button;
    m_gestureFromTablet = event.fromTablet;
    startGesture(toolEvent, lent);
    // Press and hold is the pen tip's: not the eraser end's, the side buttons' or the mouse's. Lending
    // a tool goes on with the gesture, so only from the writing tools; with the others the hold is
    // over once the pen lifts, and a tool a side button lends is the button's.
    noHold();
    const PenButtons::Action::Kind onHold = buttonAction(PenButtons::Button::PressAndHold).kind;
    const bool holds = isWriting() ? onHold != PenButtons::Action::Kind::Nothing
                                   : !lent && (onHold == PenButtons::Action::Kind::QuickMenu || onHold == PenButtons::Action::Kind::Undo);
    if (holds && event.fromTablet && !button && event.button == Qt::LeftButton) {
        m_holdPos = event.pos;
        m_holdTimer.start();
    }
}

bool Widget::isWriting() const
{
    return m_gestureTool == &m_penTool || m_gestureTool == &m_highlighterTool;
}

void Widget::startGesture(const ToolEvent &toolEvent, std::optional<Tool> lent)
{
    // Tools draw straight onto the buffers, which must be of the canvas's zoom.
    if (m_zoomSettleTimer.isActive()) {
        settleZoom();
    }
    const Tool tool = lent.value_or(m_currentTool);
    // Tools paint on the page's picture as it is, stretched if of another zoom (paintZoom()): the
    // results for the pages they paint on wait until the gesture ends (paintingOn()).
    m_paintedPages.clear();

    // With any tool but the hand, the selection shown is moved, rotated or resized by the part the
    // pen goes down on, and let go when the pen goes down elsewhere.
    if (m_currentState == State::SELECTED && tool != Tool::HAND) {
        if (m_selectionTransformTool.grabZoneAt(toolEvent.pos) != QInkDoc::Selection::GrabZone::None) {
            m_gestureTool = &m_selectionTransformTool;
            m_gestureTool->press(toolEvent);
            return;
        }
        letGoSelection();
        updateCanvas();
    }

    if (lent) {
        lendTool(*lent);
    }
    m_gestureTool = canvasTool(tool);
    // The pen and the highlighter put down near an edge of the ruler draw along it; nothing else
    // does, and nothing that starts further from it.
    m_rulerEdge.reset();
    if (m_rulerPlace && isWriting()) {
        if (const std::optional<QLineF> edge = ruler().edgeNear(toolEvent.pos, RulerSnapDistance)) {
            const QInkDoc::PageLayout layout = pageLayout();
            const size_t pageNum = m_rulerPlace->pageNum;
            m_rulerEdge = RulerEdge{pageNum, QLineF(layout.toPage(edge->p1(), pageNum), layout.toPage(edge->p2(), pageNum))};
        }
    }
    m_lastToolEvent = onRulerEdge(toolEvent);
    m_gestureTool->press(m_lastToolEvent);
}

ToolEvent Widget::onRulerEdge(const ToolEvent &event) const
{
    if (!m_rulerEdge) {
        return event;
    }
    const QInkDoc::PageLayout layout = pageLayout();
    ToolEvent onEdge = event;
    onEdge.pos = layout.toCanvas(Ruler::onEdge(m_rulerEdge->line, layout.toPage(event.pos, m_rulerEdge->pageNum)), m_rulerEdge->pageNum);
    return onEdge;
}

void Widget::endGesture()
{
    noHold();
    m_rulerEdge.reset();
    if (m_gestureTool) {
        std::exchange(m_gestureTool, nullptr)->release(m_lastToolEvent);
        stopLendingTool();
        emit settled();
    }
}

void Widget::penLeft()
{
    m_input.penLeft();
    const bool lending = m_lendingButton != Qt::NoButton;
    m_lendingButton = Qt::NoButton;
    if (m_gestureTool && m_gestureFromTablet) {
        endGesture();
    } else if (lending && !m_gestureTool) {
        stopLendingTool();
    }
}

void Widget::noHold()
{
    m_holdTimer.stop();
    m_heldStill = false;
}

void Widget::holdTimePassed()
{
    // With the writing tools a pen held still would only leave a dot: the hold is known. With the
    // others, such as a selection being moved or a shape, a pause to aim is part of the gesture: it
    // is a hold if the pen lifts where it is.
    if (isWriting()) {
        pressAndHold();
    } else {
        m_heldStill = true;
    }
}

void Widget::pressAndHold()
{
    noHold();
    if (!m_gestureTool) {
        return;
    }
    std::exchange(m_gestureTool, nullptr)->cancel(m_lastToolEvent);
    m_rulerEdge.reset();
    stopLendingTool();
    emit settled();
    const PenButtons::Action action = buttonAction(PenButtons::Button::PressAndHold);
    switch (action.kind) {
    case PenButtons::Action::Kind::LendTool:
        // The lent tool's gesture goes on from where the pen is, until it lifts.
        startGesture(m_lastRawToolEvent, action.tool);
        break;
    case PenButtons::Action::Kind::QuickMenu:
        disableInput();
        emit quickmenu(m_holdPos);
        break;
    case PenButtons::Action::Kind::Undo:
        undo();
        break;
    case PenButtons::Action::Kind::Nothing:
        break;
    }
}

CanvasTool *Widget::canvasTool(Tool tool)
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

QCursor Widget::toolCursor(Tool tool) const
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

void Widget::showCursor(bool beside)
{
    m_cursorBeside = beside;
    setCursor(beside ? QCursor(Qt::ArrowCursor) : toolCursor(currentTool()));
}

void Widget::lendTool(Tool tool)
{
    m_lentTool = tool;
    showCursor(m_cursorBeside);
    emit toolChanged();
}

void Widget::stopLendingTool()
{
    // While a side button held in the air lends the tool, it stays lent.
    if (m_lentTool && m_lendingButton == Qt::NoButton) {
        m_lentTool.reset();
        showCursor(m_cursorBeside);
        emit toolChanged();
    }
}

void Widget::tabletEvent(QTabletEvent *event)
{
    // The pen on the text being written is the editor's, until it lifts: left unhandled, the system
    // clicks the editor there, which puts the cursor or selects text. Elsewhere its lift ends the text.
    if (event->type() == QEvent::TabletPress && m_currentState == State::TEXTING && m_textTool.editorContains(fromEvent(event->position()))) {
        m_tabletToEditor = true;
    }
    if (m_tabletToEditor) {
        if (event->type() == QEvent::TabletRelease) {
            m_tabletToEditor = false;
        }
        event->ignore();
        return;
    }
    if (besideThePages(*event, m_penBeside)) {
        event->ignore();
        return;
    }
    event->accept();
    if (auto pointerEvent = m_input.fromTablet(*event)) {
        pointerEvent->pos = fromEvent(pointerEvent->pos);
        handlePointer(*pointerEvent);
    }
}

bool Widget::besideThePages(const QSinglePointEvent &event, bool &beside)
{
    // Where the pointer went down decides until all its buttons are up, wherever it moves.
    if ((event.buttons() & ~event.button()) == Qt::NoButton && !event.isEndEvent()) {
        beside = !canvasRect().contains(event.position().toPoint());
        // Not at every move of a pen in the air: each time the system takes the cursor's picture.
        if (beside != m_cursorBeside) {
            showCursor(beside);
        }
    }
    return beside;
}

void Widget::mousePressEvent(QMouseEvent *event)
{
    if (besideThePages(*event, m_mouseBeside)) {
        event->ignore();
        return;
    }
    if (auto pointerEvent = m_input.fromMouse(*event)) {
        pointerEvent->pos = fromEvent(pointerEvent->pos);
        handlePointer(*pointerEvent);
    }
}

void Widget::mouseMoveEvent(QMouseEvent *event)
{
    if (besideThePages(*event, m_mouseBeside) || event->buttons() == Qt::NoButton) {
        event->ignore();
        return;
    }
    if (auto pointerEvent = m_input.fromMouse(*event)) {
        pointerEvent->pos = fromEvent(pointerEvent->pos);
        handlePointer(*pointerEvent);
    }
}

void Widget::mouseReleaseEvent(QMouseEvent *event)
{
    if (besideThePages(*event, m_mouseBeside)) {
        event->ignore();
        return;
    }
    if (auto pointerEvent = m_input.fromMouse(*event)) {
        pointerEvent->pos = fromEvent(pointerEvent->pos);
        handlePointer(*pointerEvent);
    }
}

void Widget::wheelEvent(QWheelEvent *event)
{
    if (!viewEvent(event)) {
        event->ignore(); // the scroll area's
    }
}

// Logs a touch event's points: where each is, and how large and how hard, for telling a palm from a
// finger. Only while qink.input's debug messages are on.
static void logTouch(const QTouchEvent &event)
{
    if (!lcInput().isDebugEnabled()) {
        return;
    }
    const bool hasArea = event.device() && event.device()->capabilities().testFlag(QInputDevice::Capability::Area);
    qCDebug(lcInput) << "Touch" << event.type() << "from" << (event.device() ? event.device()->name() : QString()) << "reports sizes" << hasArea;
    for (const QEventPoint &point : event.points()) {
        qCDebug(lcInput) << "Touch point" << point.id() << point.state() << "at" << point.position() << "from" << point.lastPosition() << "size"
                         << point.ellipseDiameters() << "pressure" << point.pressure();
    }
}

bool Widget::event(QEvent *p_event)
{
    // The touchpad's gestures over the pages; touch goes to the viewport (see viewEvent).
    if (p_event->type() == QEvent::NativeGesture && viewEvent(p_event)) {
        return true;
    }
    switch (p_event->type()) {
    case QEvent::Hide: // no release may come any more: what is drawn is kept as it is
        stopGlide();
        penLeft();
        endGesture(); // the mouse's too
        emit hidden();
        break;
    case QEvent::WindowDeactivate: // the view stays where it was left
        stopGlide();
        break;
    case QEvent::PaletteChange: // in the new colours
        placeRulerLayer();
        break;
    case QEvent::DevicePixelRatioChange: // moved to a screen of another scale: drawn for it
        updateAllPageBuffers();
        break;
    default:
        break;
    }
    return QWidget::event(p_event);
}

bool Widget::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_viewport && event->type() == QEvent::Paint) {
        return true; // the canvas paints all of the view
    }
    if (watched == m_viewport && event->type() == QEvent::Resize) {
        placeInView();
    }
    if (watched == m_viewport && viewEvent(event)) {
        return true;
    }
    return QWidget::eventFilter(watched, event);
}

Widget::Desk Widget::deskIn(const QRegion &region) const
{
    Desk desk{region, {}};
    const QInkDoc::PageList &pages = m_editor.document().pages;
    if (pages.empty()) {
        return desk;
    }
    // Only the pages whose shadow meets the area painted: while the pen draws, a small one.
    const QPoint canvasOrigin = canvasRect().topLeft();
    const QRect onCanvas = region.boundingRect().translated(-canvasOrigin).adjusted(0, -ShadowReach - 1, 0, ShadowReach);
    const QInkDoc::PageLayout layout = pageLayout();
    // Not under the pages, which hide it: that took most of the time of each frame of a scroll. Up
    // to a little within their edges, as at a fractional scale a page may end short of them. Paper
    // that is see-through shows the desk.
    constexpr qreal Within = 2.0;
    size_t pageNum = layout.pageAt(onCanvas.top());
    for (qreal top = layout.pageTop(pageNum); pageNum < pages.size() && top <= onCanvas.bottom(); ++pageNum) {
        const QInkDoc::Page &page = pages[pageNum];
        const QRectF pageRect = QRectF(layout.pageLeft(pageNum), top, page.pixelWidth(m_zoom), page.pixelHeight(m_zoom)).translated(canvasOrigin);
        desk.pages.push_back(pageRect);
        if (page.backgroundColor().alpha() == 255) {
            desk.bare -= pageRect.adjusted(Within, Within, -Within, -Within).toRect();
        }
        top += page.pixelHeight(m_zoom) + QInkDoc::PageLayout::PageGap;
    }
    return desk;
}

void Widget::paintDesk(QPainter &painter, const QRegion &region) const
{
    const Desk desk = deskIn(region);
    if (desk.bare.isEmpty()) {
        return;
    }
    const QColor window = palette().color(QPalette::Window);
    painter.save();
    painter.setClipRegion(desk.bare);
    painter.fillRect(region.boundingRect(), window.lightness() >= 128 ? window.darker(112) : window.lighter(130));
    painter.setPen(Qt::NoPen);
    // Rings growing from the page, a pixel lower than it, each darkening the desk a little more
    // nearer the page.
    painter.setBrush(QColor(0, 0, 0, 16));
    for (const QRectF &pageRect : desk.pages) {
        for (int reach = 1; reach <= ShadowReach; ++reach) {
            painter.drawRoundedRect(pageRect.adjusted(-reach, -reach + 1, reach, reach + 1), reach, reach);
        }
    }
    painter.restore();
}

bool Widget::viewEvent(QEvent *event)
{
    QWidget *viewport = m_viewport;
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
    case QEvent::TouchCancel:
        if (!touchEvent(*static_cast<QTouchEvent *>(event))) {
            return false; // the editor's: the system clicks it
        }
        event->accept();
        return true;
    case QEvent::Wheel: {
        // With Ctrl the wheel zooms around the pointer. Without, a touchpad's scroll (it has
        // phases) and whole notches of a mouse wheel are the canvas's, whether or not they come
        // with pixels (on Wayland they do). The rest is the scroll area's: a wheel turning in parts
        // of a notch, and other modifiers.
        const auto *wheel = static_cast<QWheelEvent *>(event);
        if (!wheel->modifiers().testFlag(Qt::ControlModifier)) {
            const QPoint angle = wheel->angleDelta();
            const bool whole = !angle.isNull() && angle.x() % 120 == 0 && angle.y() % 120 == 0;
            const qint64 ms = now();
            if (wheel->phase() == Qt::NoScrollPhase && !whole) {
                m_fineWheels.insert(wheel->pointingDevice(), ms);
            }
            const auto fine = m_fineWheels.constFind(wheel->pointingDevice());
            const bool fineWheel = fine != m_fineWheels.cend() && ms - *fine < 2000;
            if (wheel->phase() != Qt::NoScrollPhase) {
                touchpadScroll(*wheel);
            } else if (whole && !fineWheel && wheel->modifiers() == Qt::NoModifier) {
                wheelNotch(*wheel);
            } else {
                return false;
            }
            event->accept();
            return true;
        }
        // A notch (120) is one zoom step; a touchpad's or a fine wheel's smaller turns are part of one.
        const qreal steps = wheel->angleDelta().y() / 120.0;
        setZoom(m_zoom * std::pow(ZOOM_STEP, steps), viewport->mapFromGlobal(wheel->globalPosition()), true);
        event->accept();
        return true;
    }
    case QEvent::NativeGesture: {
        // A touchpad pinch zooms around where it is, stretched until the fingers lift. Other
        // touchpad gestures are not the canvas's.
        const auto *gesture = static_cast<QNativeGestureEvent *>(event);
        switch (gesture->gestureType()) {
        case Qt::BeginNativeGesture:
            break;
        case Qt::ZoomNativeGesture:
            setZoom(m_zoom * (1.0 + gesture->value()), viewport->mapFromGlobal(gesture->globalPosition()), true);
            break;
        case Qt::EndNativeGesture:
            if (m_zoomSettleTimer.isActive()) {
                settleZoom();
            }
            break;
        default:
            return false;
        }
        event->accept();
        return true;
    }
    default:
        return false;
    }
}

bool Widget::touchEvent(const QTouchEvent &touch)
{
    // A finger landing on the text being written is the editor's, as the pen is: the system clicks
    // it there. Qt sends the rest of that touch to no one else.
    if (touch.type() == QEvent::TouchBegin && !m_input.touching() && m_currentState == State::TEXTING && touch.points().size() == 1
        && m_textTool.editorContains(fromGlobal(touch.points().at(0).globalPosition()))) {
        return false;
    }
    logTouch(touch);
    // While the pen is near the screen or on it, touch is the hand that holds it: a touch begun then,
    // or going on when the pen comes, does nothing until its fingers lift.
    const bool penBusy = PenProximity::isNear() || m_input.penDown();
    const std::optional<QPointF> tap = m_input.touchTap(touch, m_clock ? std::optional(static_cast<quint64>(now())) : std::nullopt);
    if (touch.type() == QEvent::TouchBegin) {
        // A finger landing beside others, which Qt can send as a begin of its own, joins their touch.
        if (!m_input.touching()) {
            m_pinch.reset();
            m_scrollRemainder = QPointF();
            // A finger landing during a glide catches it: the glide stops, and the touch drags on.
            m_touchCaughtGlide = m_glide.isRunning();
            m_touchWasMulti = false;
            m_glide.begin(now());
            m_wheelMove.reset();
            m_frameClock->stop();
        }
        if (touch.points().size() > 1) {
            m_touchWasMulti = true;
        }
        m_touchIgnored = (m_input.touching() && m_touchIgnored) || penBusy;
        // A touch whose first finger lands on the ruler moves and turns it, and does nothing else.
        if (!m_input.touching()) {
            m_rulerGrab.reset();
            if (!m_touchIgnored && m_rulerPlace && ruler().contains(fromGlobal(touch.points().at(0).globalPosition()))) {
                m_rulerGrab = RulerGrab{*m_rulerPlace, {}, {}};
                rulerTouch(touch);
            }
        }
        m_input.touchSeen(touch);
        return true;
    }
    if (penBusy) {
        m_touchIgnored = true;
    }
    if (touch.points().size() > 1) {
        m_touchWasMulti = true;
    }
    if (m_rulerGrab) {
        if (!m_touchIgnored) {
            rulerTouch(touch);
        }
        m_input.touchSeen(touch);
        if (touch.type() != QEvent::TouchUpdate) {
            m_rulerGrab.reset();
        }
        return true;
    }
    const auto pinch = m_touchIgnored ? std::nullopt : m_input.touchPinch(touch);
    if (pinch) {
        // Two fingers zoom around the point between them, which moves the page with them. In the
        // viewport, which stays where it is while the canvas zooms.
        QWidget *viewport = m_viewport;
        if (!m_pinch) {
            // The page point under the fingers as they start to pinch, and the zoom and finger
            // distance then: each move puts that point back under them, so that nothing a move
            // rounds off adds up over a pinch.
            const QPointF canvasPos = fromGlobal(pinch->lastCentre);
            const QInkDoc::PageLayout layout = pageLayout();
            const size_t pageNum = layout.pageAt(canvasPos.y());
            m_pinch = PinchStart{pageNum, layout.toPage(canvasPos, pageNum), m_zoom, pinch->lastDistance};
        }
        const QPointF centre = viewport->mapFromGlobal(pinch->centre);
        if (m_pinch->distance > 0.0) {
            setZoom(m_pinch->zoom * pinch->distance / m_pinch->distance, centre, true);
        }
        const QPointF canvasPos = pageLayout().toCanvas(m_pinch->pagePos, m_pinch->pageNum);
        m_horizontalBar->setValue(qRound(canvasPos.x() - centre.x()));
        m_verticalBar->setValue(qRound(canvasPos.y() - centre.y()));
        if (m_pinch->distance <= 0.0) {
            m_pinch.reset(); // fingers that started as one: the pinch starts at their next move
        }
    } else {
        // Not two fingers, or not now: a pinch that comes next starts afresh from where it is.
        m_pinch.reset();
        if (const auto delta = m_touchIgnored ? std::nullopt : m_input.touchScroll(touch)) {
            // The view follows the finger by whole pixels, and keeps the rest for its next move.
            const QPointF move = *delta + m_scrollRemainder;
            const QPoint whole = move.toPoint();
            m_scrollRemainder = move - QPointF(whole);
            const QPoint from(m_horizontalBar->value(), m_verticalBar->value());
            m_horizontalBar->setValue(from.x() - whole.x());
            m_verticalBar->setValue(from.y() - whole.y());
            const QPoint moved = QPoint(m_horizontalBar->value(), m_verticalBar->value()) - from;
            if (!moved.isNull()) {
                m_glide.moved(now(), moved);
            }
        }
    }
    m_input.touchSeen(touch);
    // One finger lifting after a quick flick: the view glides on.
    if (touch.type() == QEvent::TouchEnd && !m_input.touching() && !m_touchIgnored && !m_touchWasMulti && m_glide.release(now())) {
        m_glideApplied = QPoint();
        m_frameClock->start();
    }
    // The fingers lifted: the pages are drawn sharp at once.
    if (touch.type() != QEvent::TouchUpdate && m_zoomSettleTimer.isActive()) {
        settleZoom();
    }
    // A tap writes text with the Text tool; with the others a finger never draws.
    if (tap && !m_touchIgnored && !m_touchCaughtGlide && m_currentTool == Tool::TEXT) {
        tapText(*tap);
    }
    if (!m_input.touching()) {
        emit settled();
    }
    return true;
}

void Widget::rulerTouch(const QTouchEvent &touch)
{
    QHash<int, QPointF> fingers;
    for (const QEventPoint &point : touch.points()) {
        if (point.state() == QEventPoint::Released) {
            m_rulerGrab->latest.remove(point.id());
            continue;
        }
        if (point.state() != QEventPoint::Stationary || !m_rulerGrab->latest.contains(point.id())) {
            m_rulerGrab->latest.insert(point.id(), point.globalPosition());
        }
        fingers.insert(point.id(), m_rulerGrab->latest.value(point.id()));
    }
    // Other fingers than at the grab: the ruler goes on from where it is, with these.
    QList<int> ids = fingers.keys();
    QList<int> grabbed = m_rulerGrab->fingers.keys();
    std::sort(ids.begin(), ids.end());
    std::sort(grabbed.begin(), grabbed.end());
    if (ids != grabbed) {
        m_rulerGrab->start = *m_rulerPlace;
        m_rulerGrab->fingers = fingers;
        return;
    }
    const RulerPlace &start = m_rulerGrab->start;
    RulerPlace place = start;
    if (ids.size() == 1) {
        place.pagePos = start.pagePos + (fingers.value(ids[0]) - m_rulerGrab->fingers.value(ids[0])) / m_zoom;
    } else if (ids.size() == 2) {
        const QPointF from0 = fromGlobal(m_rulerGrab->fingers.value(ids[0]));
        const QPointF from1 = fromGlobal(m_rulerGrab->fingers.value(ids[1]));
        const QPointF to0 = fromGlobal(fingers.value(ids[0]));
        const QPointF to1 = fromGlobal(fingers.value(ids[1]));
        // How far the line between the fingers turned, clockwise on the screen: QLineF counts its
        // angles the other way round, so this is the angle from the line now to the line then.
        const qreal turn = QLineF(to0, to1).angleTo(QLineF(from0, from1));
        place.angle = Ruler::snappedAngle(start.angle + (turn > 180.0 ? turn - 360.0 : turn));
        // The centre turns about the point between the fingers, and moves with it.
        const QInkDoc::PageLayout layout = pageLayout();
        const QPointF fromMiddle = (from0 + from1) / 2.0;
        const QPointF toMiddle = (to0 + to1) / 2.0;
        const QPointF fromCentre = layout.toCanvas(start.pagePos, start.pageNum);
        const QPointF toCentre = toMiddle + QTransform().rotate(place.angle - start.angle).map(fromCentre - fromMiddle);
        place.pagePos = layout.toPage(toCentre, start.pageNum);
    } else {
        return; // three fingers or more: the ruler stays
    }
    setRulerPlace(place);
}

void Widget::tapText(QPointF globalPos)
{
    const QPointF pos = fromGlobal(globalPos);
    const auto pen = QPointingDevice::PointerType::Pen;
    handlePointer(PointerEvent{PointerEvent::Phase::Press, pos, 1.0, Qt::LeftButton, Qt::LeftButton, pen, false, true});
    handlePointer(PointerEvent{PointerEvent::Phase::Release, pos, 0.0, Qt::LeftButton, Qt::NoButton, pen, false, true});
}

void Widget::letGoSelection()
{
    // By the editor's word, not the canvas's state: it is the editor that holds the elements.
    if (m_editor.isSelectionShown()) {
        // Its strokes painted onto the page at once: they are no longer drawn as the selection,
        // and the page's region may wait for the gesture this begins.
        const size_t pageNum = m_editor.selection().pageNum();
        const quint64 revision = pageNum < m_editor.document().pages.size() ? m_editor.document().pages.at(pageNum).revision() : 0;
        m_editor.releaseSelection();
        if (pageNum < m_editor.document().pages.size()) {
            m_renderer.paintAppended(pageNum, revision);
            updateCanvas(pageArea(pageNum));
        }
        updateAllDirtyBuffers();
        setCurrentState(State::IDLE);
    }
}

void Widget::finishEditing()
{
    // A stroke or shape under way ends where the pen was last seen: what follows may remove or
    // move its page, or save the document, which then has it.
    endGesture();
    canvasTool(m_currentTool)->leave();
    if (m_currentState == State::TEXTING) {
        m_textTool.finish();
    }
    letGoSelection();
}

QPointF Widget::pagePosToGrid(QPointF pagePos) const
{
    QPointF pagePosOnGrid;
    pagePosOnGrid.setX(round(pagePos.x() / m_gridWidth) * m_gridWidth);
    pagePosOnGrid.setY(round(pagePos.y() / m_gridWidth) * m_gridWidth);
    return pagePosOnGrid;
}

size_t Widget::currentPage() const
{
    return pageLayout().pageAt(fromView(QPointF(m_viewport->width() / 2, m_viewport->height() / 2)).y());
}

QInkDoc::PageLayout Widget::pageLayout() const
{
    return QInkDoc::PageLayout(m_editor.document(), m_zoom);
}

void Widget::newFile()
{
    stopGlide();
    finishEditing();
    setRulerShown(false);

    m_editor.setDocument(QInkDoc::Document());
    m_renderer.clear();
    updateAllPageBuffers();
    layOut();
}

void Widget::fitCanvas()
{
    // Pages were added or grew: a canvas higher than positions reach would hide the last ones.
    if (pageLayout().largestZoom(QInkDoc::CanvasPlace::MaxSide) < m_zoom && m_zoom > MIN_ZOOM) {
        zoomTo(m_zoom); // as large as there is room for
    }
    layOut();
}

void Widget::layOut()
{
    m_place.canvas = pageLayout().canvasSize();
    placeInView();
}

void Widget::placeInView()
{
    m_place.view = QInkDoc::CanvasPlace::viewFor(m_place.canvas, m_viewport->size(), m_scrollArea->maximumViewportSize());
    setGeometry(m_viewport->rect());
    // A scroll bar that comes or goes resizes the view, which places the canvas anew: what was to
    // be set here is out of date then.
    const int placed = ++m_placed;
    const QPoint maximum = m_place.scrollMaximum();
    const QSize page = m_place.view;
    for (const auto &[bar, to, step] : {std::tuple(m_horizontalBar, maximum.x(), page.width()), std::tuple(m_verticalBar, maximum.y(), page.height())}) {
        bar->setPageStep(step);
        bar->setRange(0, to);
        if (placed != m_placed) {
            return;
        }
    }
    scrolled();
}

void Widget::scrolled()
{
    placeRulerLayer();
    m_textTool.placeEditor();
    // Not the desk beside them, which looks the same: next to narrow pages that is most of the view.
    const QRect canvas = canvasRect();
    update((QRegion(withShadows(canvas)) + withShadows(std::exchange(m_shown, canvas))) & rect());
}

QRect Widget::withShadows(const QRect &canvas)
{
    return canvas.adjusted(-ShadowReach, -ShadowReach, ShadowReach, ShadowReach + 1);
}

void Widget::zoomIn()
{
    setZoom(m_zoom * ZOOM_STEP, middleOfView(), true);
}

void Widget::zoomOut()
{
    setZoom(m_zoom / ZOOM_STEP, middleOfView(), true);
}

void Widget::zoomTo(qreal newZoom)
{
    setZoom(newZoom, middleOfView(), false);
}

QPointF Widget::middleOfView() const
{
    return QRectF(m_viewport->rect()).center();
}

void Widget::setZoom(qreal newZoom, QPointF anchor, bool preview)
{
    stopGlide();
    const qreal largest = std::max(MIN_ZOOM, pageLayout().largestZoom(QInkDoc::CanvasPlace::MaxSide));
    const bool tooLong = newZoom > largest && m_zoom > 0 && largest < m_maxZoom;
    newZoom = std::clamp(newZoom, MIN_ZOOM, std::min(m_maxZoom, largest));
    if (tooLong != m_zoomBounded) {
        m_zoomBounded = tooLong;
        setStatusText(tooLong ? tr("The document is too long to zoom in further") : QString());
    }
    if (newZoom == m_zoom) {
        if (!preview && m_zoomSettleTimer.isActive()) {
            settleZoom();
        }
        return;
    }
    // A tool at work goes on on the pictures it has (paintZoom()): the zoom is not previewed.
    if (m_gestureTool) {
        m_gestureTool->aboutToZoom();
        preview = false;
        noHold(); // what the pen drew is in the document now: a hold would leave it
    }

    // The page position under the anchor, to put back under it. A new document has no zoom yet,
    // and nothing in view to keep in place.
    const bool anchored = m_zoom > 0;
    size_t pageNum = 0;
    QPointF pagePos;
    if (anchored) {
        const QPointF canvasAnchor = fromView(anchor);
        const QInkDoc::PageLayout before = pageLayout();
        pageNum = before.pageAt(canvasAnchor.y());
        pagePos = before.toPage(canvasAnchor, pageNum);
    }

    // Started first, so that scrolling below does not draw the pages at every step.
    if (preview) {
        m_zoomStepAt = now();
        m_zoomSettleTimer.start();
    } else {
        m_zoomSettleTimer.stop();
    }
    m_zoom = newZoom;
    {
        // The canvas resizes and the view scrolls: the ruler is placed once, after both, at the
        // new zoom even when the canvas keeps its size.
        const QScopedValueRollback holdRuler(m_rulerLayerHeld, true);
        layOut();
        emit zoomChanged();

        if (anchored) {
            const QPointF moved = pageLayout().toCanvas(pagePos, pageNum);
            m_horizontalBar->setValue(qRound(moved.x() - anchor.x()));
            m_verticalBar->setValue(qRound(moved.y() - anchor.y()));
        }
    }
    placeRulerLayer();

    if (preview) {
        updateCanvas();
    } else {
        settleZoom();
    }
}

void Widget::settleZoom()
{
    m_zoomSettleTimer.stop();
    // A selection shown is drawn again at the new zoom; until then it is stretched with the pages.
    // Its picture is large, so it is not made for each zoom step, nor for a selection let go.
    if (m_currentState == State::SELECTED || m_currentState == State::MOVING_SELECTION || m_currentState == State::RESIZING_SELECTION
        || m_currentState == State::ROTATING_SELECTION) {
        m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
    }
    updateAllPageBuffers();
    readyOverlay(); // of the new zoom's size
    updateCanvas();
    emit zoomSettled();
    emit settled();
}

void Widget::setMaxZoom(qreal maxZoom)
{
    m_maxZoom = maxZoom;
}

void Widget::zoomFitWidth()
{
    fitWidthOf(currentPage());
}

void Widget::fitWidthOf(size_t pageNum)
{
    zoomTo(parentWidget()->width() / m_editor.document().pages[pageNum].width());
    centreSideways();
}

void Widget::zoomFitHeight()
{
    size_t pageNum = currentPage();

    QSize widgetSize = this->parentWidget()->size();
    qreal newZoom = widgetSize.height() / m_editor.document().pages[pageNum].height();

    zoomTo(newZoom);
    centreSideways();
}

void Widget::centreSideways()
{
    // Every page is centred on the canvas, so the view's middle is every page's middle.
    m_horizontalBar->setValue((m_horizontalBar->minimum() + m_horizontalBar->maximum()) / 2);
}

void Widget::toggleSnapToGrid()
{
    m_snapToGrid = !m_snapToGrid;
    updateCanvas();
}

bool Widget::snappingToGrid() const
{
    return m_snapToGrid;
}

void Widget::pageFirst()
{
    scrollDocumentToPageNum(0);
}

void Widget::pageLast()
{
    scrollDocumentToPageNum(m_editor.document().pages.size() - 1);
}

void Widget::pageUp()
{
    size_t pageNum = currentPage();
    if (pageNum > 0)
        pageNum--;
    scrollDocumentToPageNum(pageNum);
}

void Widget::pageDown()
{
    size_t pageNum = currentPage();
    pageNum++;

    if (pageNum >= m_editor.document().pages.size()) {
        pageAddEnd();
    }

    scrollDocumentToPageNum(pageNum);
}

void Widget::pageAddBefore()
{
    finishEditing();
    size_t pageNum = currentPage();
    AddPageCommand *addPageCommand = new AddPageCommand(&m_editor, pageNum);
    m_editor.undoStack().push(addPageCommand);
    updateCanvas();
}

void Widget::pageAddAfter()
{
    finishEditing();
    size_t pageNum = currentPage() + 1;
    AddPageCommand *addPageCommand = new AddPageCommand(&m_editor, pageNum);
    m_editor.undoStack().push(addPageCommand);
    updateCanvas();
}

void Widget::pageAddBeginning()
{
    finishEditing();
    AddPageCommand *addPageCommand = new AddPageCommand(&m_editor, 0);
    m_editor.undoStack().push(addPageCommand);
    updateCanvas();
}

void Widget::pageAddEnd()
{
    finishEditing();
    AddPageCommand *addPageCommand = new AddPageCommand(&m_editor, m_editor.document().pages.size());
    m_editor.undoStack().push(addPageCommand);
    updateCanvas();
}

void Widget::pageRemove()
{
    finishEditing();
    if (m_editor.document().pages.size() > 1) {
        size_t pageNum = currentPage();
        RemovePageCommand *removePageCommand = new RemovePageCommand(&m_editor, pageNum);
        m_editor.undoStack().push(removePageCommand);
        updateCanvas();
    }
}

bool Widget::gestureUnderway() const
{
    return m_gestureTool != nullptr;
}

bool Widget::busy() const
{
    return gestureUnderway() || m_input.touching() || m_zoomSettleTimer.isActive() || m_currentState == State::TEXTING;
}

void Widget::insertPageAt(size_t pageNum)
{
    finishEditing();
    if (pageNum <= m_editor.document().pages.size()) {
        m_editor.undoStack().push(new AddPageCommand(&m_editor, pageNum));
        updateCanvas();
    }
}

void Widget::duplicatePage(size_t pageNum)
{
    finishEditing();
    if (pageNum < m_editor.document().pages.size()) {
        m_editor.undoStack().push(new InsertPageCommand(&m_editor, pageNum + 1, m_editor.document().pages.at(pageNum)));
        updateCanvas();
    }
}

void Widget::removePageAt(size_t pageNum)
{
    finishEditing();
    if (m_editor.document().pages.size() > 1 && pageNum < m_editor.document().pages.size()) {
        m_editor.undoStack().push(new RemovePageCommand(&m_editor, pageNum));
        updateCanvas();
    }
}

void Widget::movePage(size_t from, size_t to)
{
    finishEditing();
    const size_t count = m_editor.document().pages.size();
    if (from != to && from < count && to < count) {
        m_editor.undoStack().push(new MovePageCommand(&m_editor, from, to));
        updateCanvas();
    }
}

void Widget::copyPage(size_t pageNum)
{
    finishEditing();
    if (pageNum < m_editor.document().pages.size()) {
        QGuiApplication::clipboard()->setMimeData(QInkDoc::Clipboard::pageData(m_editor.document().pages.at(pageNum)));
        // The clipboard holds a page now, not elements to paste.
        m_clipboard = QInkDoc::Selection();
        emit clipboardChanged();
    }
}

void Widget::pastePage(size_t pageNum)
{
    finishEditing();
    const QMimeData *copied = QGuiApplication::clipboard()->mimeData();
    if (!copied || pageNum > m_editor.document().pages.size()) {
        return;
    }
    // A PDF this document shows already is shared, and its password not asked again.
    const auto known = [this](const QString &entryName) -> QInkDoc::PdfRef {
        for (const QInkDoc::Page &page : m_editor.document().pages) {
            if (page.hasPdf() && page.pdf()->entryName == entryName) {
                return page.pdf();
            }
        }
        return nullptr;
    };
    if (const std::optional<QInkDoc::Page> page = QInkDoc::Clipboard::page(*copied, m_passwordPrompt, known)) {
        m_editor.undoStack().push(new InsertPageCommand(&m_editor, pageNum, *page));
        updateCanvas();
    }
}

bool Widget::clipboardHasPage()
{
    const QMimeData *data = QGuiApplication::clipboard()->mimeData();
    return data && data->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::PageMime));
}

void Widget::scrollDocumentToPageNum(size_t pageNum)
{
    if (pageNum >= m_editor.document().pages.size()) {
        return; // page doesn't exist
    }
    stopGlide(); // it would go on from there
    m_verticalBar->setValue(static_cast<int>(pageLayout().pageTop(pageNum)));
}

void Widget::setCurrentTool(Tool p_tool)
{
    // Choosing a tool always chooses it. A gesture still under way ends where the pen was last
    // seen: a shortcut pressed while drawing, or a pen release the system never delivered (Qt on
    // Wayland drops tablet events it has no window for). Text being written is finished.
    endGesture();
    canvasTool(m_currentTool)->leave();
    if (m_currentState == State::TEXTING) {
        m_textTool.finish();
    }
    if (p_tool == Tool::SELECT && m_currentState == State::SELECTED) {
        letGoSelection();
    }
    m_currentTool = p_tool;
    readyOverlay();
    showCursor(m_cursorBeside);
    emit toolChanged();
}

Widget::Tool Widget::currentTool() const
{
    return m_lentTool.value_or(m_currentTool);
}

Widget::Tool Widget::chosenTool() const
{
    return m_currentTool;
}

void Widget::setDocument(QInkDoc::Document newDocument)
{
    stopGlide();
    finishEditing();
    setRulerShown(false);
    m_editor.setDocument(std::move(newDocument));
    m_renderer.clear();
    m_zoom = 0.0; // otherwise zoomTo() doesn't do anything if zoom == newZoom
    // The first page, shown first: which page is current is not known before there is a zoom.
    fitWidthOf(0);
    pageFirst();
}

void Widget::selectAll()
{
    if (m_currentState == State::TEXTING) {
        return;
    }

    endGesture(); // a shortcut pressed while drawing: what is drawn is selected too
    letGoSelection();

    if (m_editor.selectAll(currentPage())) {
        updateCanvas();
    } else {
        setCurrentState(State::IDLE);
    }
}

void Widget::copy()
{
    if (m_currentState == State::SELECTED) {
        copyElements(m_editor.selection());
    }
    updateCanvas();
}

void Widget::copyElements(const QInkDoc::Selection &elements)
{
    m_clipboard = elements;
    // Kept elements were never shown: other applications get them at their size.
    const qreal zoom = m_clipboard.buffer().isNull() ? 1.0 : m_zoom;
    m_clipboard.dropBuffer(); // drawn again when pasted
    putOnSystemClipboard(m_clipboard, zoom);
    emit clipboardChanged();
}

void Widget::paste()
{
    // What another QInk process copied last; this one's own copy as it was (a turned selection's
    // box and all) while the clipboard is still its own.
    const QClipboard *clipboard = QGuiApplication::clipboard();
    const QMimeData *copied = clipboard->mimeData();
    const bool ours = clipboard->ownsClipboard() && !m_clipboard.elements().empty();
    if (!ours && copied && copied->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime))) {
        if (const std::optional<QInkDoc::Selection> elements = QInkDoc::Clipboard::elements(*copied)) {
            pasteSelection(*elements);
            return;
        }
    }
    pasteSelection(m_clipboard);
}

void Widget::putOnSystemClipboard(const QInkDoc::Selection &elements, qreal zoom)
{
    // A picture on white for other applications, twice as fine as it is seen, beside the elements
    // for any QInk.
    QGuiApplication::clipboard()->setMimeData(QInkDoc::Clipboard::elementsData(elements, elements.picture(2.0 * zoom, Qt::white)));
}

void Widget::pasteSelection(const QInkDoc::Selection &elements)
{
    if (elements.empty() || m_currentState == State::TEXTING) {
        return;
    }
    endGesture(); // a shortcut pressed while drawing: its end would hide what is pasted
    // Centered in the view, on the page in its middle.
    const size_t pageNum = currentPage();
    const QPointF viewCenter = fromView(QPointF(m_viewport->width() / 2, m_viewport->height() / 2));
    QPointF offset = pageLayout().toPage(viewCenter, pageNum) - elements.boundingRect().center();
    if (m_snapToGrid) {
        offset = pagePosToGrid(offset);
    }

    m_editor.paste(elements, pageNum, offset);
}

bool Widget::isInView(QPointF canvasPos) const
{
    return QRectF(m_viewport->rect()).contains(toView(canvasPos));
}

bool Widget::touchesDropArea(QRectF canvasRect) const
{
    if (!m_dropArea || !m_dropArea->isVisible()) {
        return false;
    }
    const QRectF onScreen(toGlobal(canvasRect.topLeft()), canvasRect.size());
    return QRectF(m_dropArea->mapToGlobal(QPointF()), m_dropArea->size()).intersects(onScreen);
}

void Widget::setDropArea(QWidget *area)
{
    m_dropArea = area;
}

void Widget::dragSelectionOut(DragOut phase, QPointF canvasPos, QRectF seen)
{
    const QPoint globalPos = toGlobal(canvasPos).toPoint();
    const QRect seenOnScreen = QRectF(toGlobal(seen.topLeft()), seen.size()).toAlignedRect();
    switch (phase) {
    case DragOut::Moved:
        emit selectionDragMoved(globalPos, seenOnScreen);
        break;
    case DragOut::Dropped:
        emit selectionDragEnded(globalPos, seenOnScreen);
        break;
    case DragOut::Cancelled:
        emit selectionDragCancelled();
        break;
    }
}

void Widget::pasteSelectionAt(const QInkDoc::Selection &elements, QPointF canvasPos)
{
    if (elements.empty()) {
        return;
    }
    // The text being written is finished first, as a click beside it would.
    if (m_currentState == State::TEXTING) {
        finishEditing();
    }
    endGesture(); // dropped with a finger while the pen draws
    const QInkDoc::PageLayout layout = pageLayout();
    const auto &pages = m_editor.document().pages;
    size_t pageNum = layout.pageAt(canvasPos.y());
    // The gap below a page is the page's: nearer the next page, it is the next's.
    if (pageNum + 1 < pages.size()) {
        const qreal bottom = layout.toCanvas(QPointF(0, pages[pageNum].height()), pageNum).y();
        const qreal nextTop = layout.pageTop(pageNum + 1);
        if (canvasPos.y() > bottom && nextTop - canvasPos.y() < canvasPos.y() - bottom) {
            ++pageNum;
        }
    }
    const QInkDoc::Page &page = pages[pageNum];
    QPointF centre = layout.toPage(canvasPos, pageNum);
    centre = QPointF(std::clamp(centre.x(), 0.0, page.width()), std::clamp(centre.y(), 0.0, page.height()));
    QPointF offset = centre - elements.boundingRect().center();
    if (m_snapToGrid) {
        offset = pagePosToGrid(offset);
    }
    m_editor.paste(elements, pageNum, offset);
}

void Widget::pasteImage()
{
    const QMimeData *mimeData = QApplication::clipboard()->mimeData();
    if (mimeData->hasImage()) {
        const QImage image = qvariant_cast<QImage>(mimeData->imageData());
        if (image.isNull()) {
            emit pictureUnreadable(QString());
            return;
        }
        pasteSelection(QInkDoc::Editor::imageSelection(image));
        if (!QInkDoc::Image::fits(image.size())) {
            emit pictureMadeSmaller(image.size(), QInkDoc::Image::fittedSize(image.size()));
        }
    }
}

void Widget::pasteText()
{
    const QMimeData *mimeData = QApplication::clipboard()->mimeData();
    // Nothing, if the text holds only characters a document cannot.
    if (const QString text = QInkDoc::XmlText::cleaned(mimeData->text()); !text.isEmpty()) {
        pasteSelection(QInkDoc::Editor::textSelection(text));
    }
}

void Widget::cut()
{
    endGesture();
    if (!m_editor.isSelectionShown()) {
        return;
    }
    m_editor.cut(m_clipboard);
    if (!m_clipboard.elements().empty()) {
        putOnSystemClipboard(m_clipboard, m_zoom);
    }
    emit clipboardChanged();
}

void Widget::deleteSlot()
{
    endGesture();
    m_editor.deleteSelection();
}

void Widget::toTheBack()
{
    if (m_currentState == State::SELECTED) {
        m_editor.sendSelectionToBack();
    }
}

void Widget::setButtonAction(PenButtons::Button button, const PenButtons::Action &action)
{
    m_buttonActions.at(static_cast<size_t>(button)) = action;
}

PenButtons::Action Widget::buttonAction(PenButtons::Button button) const
{
    return m_buttonActions.at(static_cast<size_t>(button));
}

void Widget::undo()
{
    if (m_currentState != State::IDLE && m_currentState != State::SELECTED) {
        return;
    }
    // What the chosen tool keeps between gestures ends first, so that undo takes it away whole and
    // never the page it waits on: a polygon's corners.
    canvasTool(m_currentTool)->leave();
    if (m_editor.undoStack().canUndo()) {
        m_editor.undoStack().undo();
        if (m_editor.isSelectionShown()) {
            m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        }
        updateAllDirtyBuffers();
    }
}

void Widget::redo()
{
    if (m_currentState != State::IDLE && m_currentState != State::SELECTED) {
        return;
    }
    canvasTool(m_currentTool)->leave(); // as for undo
    if (m_editor.undoStack().canRedo()) {
        m_editor.undoStack().redo();
        if (m_editor.isSelectionShown()) {
            m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
        }
        updateAllDirtyBuffers();
    }
}

void Widget::setCurrentState(State newState)
{
    qCDebug(lcUi) << "State changes from" << static_cast<int>(m_currentState) << "to" << static_cast<int>(newState);
    m_currentState = newState;
    switch (m_currentState) {
    case State::IDLE:
    case State::SELECTED:
        updateAllDirtyBuffers();
        m_updateDirtyTimer->stop();
        break;
    case State::TEXTING:
    case State::MOVING_SELECTION:
    case State::RESIZING_SELECTION:
    case State::ROTATING_SELECTION:
        // Their edits make regions of the pages dirty as the pen moves.
        m_updateDirtyTimer->start();
        break;
    case State::DRAWING:
    case State::HIGHLIGHTING:
    case State::SHAPING:
    case State::SELECTING:
        // These paint what they draw themselves, and edit the document only when they end.
        break;
    }
    emit stateChanged();
}

Widget::State Widget::currentState()
{
    return m_currentState;
}

void Widget::rotateSelection(qreal angle)
{
    if (m_currentState != State::SELECTED) {
        return;
    }
    QTransform rotateTrans;

    qreal dx = m_editor.selection().boundingRect().center().x();
    qreal dy = m_editor.selection().boundingRect().center().y();

    rotateTrans = rotateTrans.translate(dx, dy).rotate(-angle).translate(-dx, -dy);
    TransformSelectionCommand *transCommand = new TransformSelectionCommand(&m_editor, m_editor.selection().pageNum(), rotateTrans);
    m_editor.undoStack().push(transCommand);
    m_editor.selection().finalize();
    m_editor.keepSelectionOnPage();
    m_editor.selection().updateBuffer(m_zoom, devicePixelRatio());
    updateCanvas();
}

void Widget::dragEnterEvent(QDragEnterEvent *event)
{
    qCDebug(lcUi) << "Drag entered with formats" << event->mimeData()->formats();
    if (m_currentState == State::TEXTING) {
        return; // as for a paste
    }
    if (event->mimeData()->hasImage()) {
        event->acceptProposedAction();
    }
    if (event->mimeData()->hasUrls() && event->mimeData()->urls().size() == 1) {
        QString filename = event->mimeData()->urls().at(0).toLocalFile();
        QFileInfo fileInfo(filename);
        auto supportedImageFormats = QImageReader::supportedImageFormats();
        auto suffix = fileInfo.suffix();
        bool imageFormatSupported = false;
        for (auto imageFormat : supportedImageFormats) {
            if (suffix.compare(imageFormat, Qt::CaseInsensitive) == 0) {
                imageFormatSupported = true;
            }
        }
        if (imageFormatSupported) {
            qCDebug(lcUi) << "Dragged file" << filename << "is a supported image";
            event->acceptProposedAction();
        }
    }
}

void Widget::dragMoveEvent(QDragMoveEvent *event)
{
    // Beside the pages nothing can be dropped.
    event->setAccepted(canvasRect().contains(event->position().toPoint()));
}

void Widget::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event)
}

// The picture of a drop, lying at the page's origin: its one file, or the picture itself where there
// is no file or it is none; std::nullopt if it cannot be read.
static std::optional<QInkDoc::Image> droppedPicture(const QMimeData &data, std::optional<QSize> &madeSmallerFrom)
{
    constexpr qint64 LargestFile = qint64(512) << 20; // no picture of a size a document holds needs more
    using Loaded = QInkDoc::Image::Loaded;
    QInkDoc::Image image(QPointF(0, 0));
    if (data.hasUrls() && data.urls().size() == 1) {
        QFile file(data.urls().at(0).toLocalFile());
        if (file.size() <= LargestFile && file.open(QIODevice::ReadOnly)) {
            const QByteArray content = file.readAll();
            const Loaded loaded = image.loadDropped(content); // a photo keeps its data, and is shown upright
            if (loaded == Loaded::MadeSmaller) {
                file.seek(0);
                madeSmallerFrom = QImageReader(&file).size();
            }
            if (loaded != Loaded::No) {
                return image;
            }
        }
    }
    const QImage pixels = data.hasImage() ? qvariant_cast<QImage>(data.imageData()) : QImage();
    if (pixels.isNull()) {
        return std::nullopt;
    }
    image.m_image = QInkDoc::Image::fitted(pixels);
    if (!QInkDoc::Image::fits(pixels.size())) {
        madeSmallerFrom = pixels.size();
    }
    return image;
}

void Widget::dropEvent(QDropEvent *event)
{
    qCDebug(lcUi) << "Drop with formats" << event->mimeData()->formats();
    if (m_currentState == State::TEXTING) {
        return;
    }
    if (event->mimeData()->hasImage() || (event->mimeData()->hasUrls() && event->mimeData()->urls().size() == 1)) {
        // Read before anything changes: what is no picture leaves all as it is.
        std::optional<QSize> madeSmallerFrom;
        const std::optional<QInkDoc::Image> dropped = droppedPicture(*event->mimeData(), madeSmallerFrom);
        if (!dropped) {
            const QList<QUrl> urls = event->mimeData()->urls();
            emit pictureUnreadable(urls.size() == 1 ? urls.first().fileName() : QString());
            return;
        }
        endGesture();
        letGoSelection();

        const QPoint mousePos = fromEvent(event->position()).toPoint();
        auto pageNum = pageLayout().pageAt(mousePos.y());
        auto pagePos = pageLayout().toPage(mousePos, pageNum);

        QInkDoc::Image image = *dropped;
        image.m_transform *= QTransform::fromTranslate(pagePos.x(), pagePos.y());

        // add image as selection
        QInkDoc::Selection tmpSelection;
        tmpSelection.appendElement(image.clone());
        tmpSelection.setPageNum(pageNum);

        // center the selection
        const QSizeF size = image.boundingRect().size(); // upright, as it is shown
        pagePos -= QPointF(size.width(), size.height()) / 2.0;

        if (m_snapToGrid) {
            pagePos = pagePosToGrid(pagePos);
        }

        QTransform myTrans;
        myTrans.scale(0.5, 0.5);
        myTrans = myTrans.translate(pagePos.x(), pagePos.y());

        tmpSelection.transform(myTrans, tmpSelection.pageNum());
        const QInkDoc::Page &page = m_editor.document().pages.at(pageNum);
        const QPointF back = tmpSelection.offsetOntoPage(QSizeF(page.width(), page.height()));
        tmpSelection.transform(QTransform::fromTranslate(back.x(), back.y()), pageNum);

        tmpSelection.finalize();

        m_editor.undoStack().beginMacro("Drop image");
        PasteCommand *pasteCommand = new PasteCommand(&m_editor, tmpSelection);
        m_editor.undoStack().push(pasteCommand);
        m_editor.undoStack().endMacro();

        updateCanvas();

        event->acceptProposedAction();
        if (madeSmallerFrom) {
            emit pictureMadeSmaller(*madeSmallerFrom, image.m_image.size());
        }
    }
}
