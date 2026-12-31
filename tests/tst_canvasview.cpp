// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for what the canvas shows and where: pages on the desk, scrolling, the ruler's layer, and
// the page buffers.

#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/pagerenderer.h"
#include "app/canvas/ruler.h"
#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "apptests.h"
#include "canvasview.h"
#include "core/editing/commands.h"
#include "core/formats/qinkdoc.h"
#include "core/model/stroke.h"
#include "core/view/canvasplace.h"
#include "savingwindow.h"
#include "testcanvas.h"

#include <QApplication>
#include <QRegularExpression>
#include <QScrollArea>
#include <QScrollBar>
#include <QTest>

#include <algorithm>
#include <cmath>
#include <memory>
#include <tuple>
#include <utility>

using State = Widget::State;

class TestCanvasView : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void pageTooLargeForItsPictureIsWrittenOn();
    void movedPageKeepsItsBuffer();
    void rulerStaysOnItsMovedPage();
    void narrowerPageIsCentred();
    void removedPageIsReplacedInView();
    void documentShownWithoutCopyingItsElements();
    void pagesLieOnADeskWithAShadow_data();
    void pagesLieOnADeskWithAShadow();
    void theDeskIsNotPaintedUnderPages();
    void shadowsLeaveNothingBehind();
    void viewCentredOnThePages();
    void undoingPageChangesResizesCanvas();
    void pageChangesKeepCanvasInPlace();
    void pageBufferShowsTheBackground();
    void erasedStrokeShowsTheBackgroundAgain();
    void pageChangedOutOfViewIsDrawnWhenItComesIntoView();
    void positionsInTheViewAndOnTheCanvas_data();
    void positionsInTheViewAndOnTheCanvas();
    void canvasIsAsLargeAsTheView();
    void strokeGoesOnWhereThePenIsAsTheViewScrolls();
    void resizedAtTheEndStaysAtTheEnd();
    void scrollBarsComeAndGoAtOnce();
    void clonedWindowShowsTheSamePlace_data();
    void clonedWindowShowsTheSamePlace();
    void arrowKeysScrollTheirWayInARightToLeftWindow();
    void longDocumentZoomsNoFurtherThanItsLastPageShows();
    void pagesAddedAtTheLargestZoomCanBeReached();
    void farDownALongDocument();
    void rulerShowsAtTheMiddleOfTheView();
    void rulerMeasuresThePage_data();
    void rulerMeasuresThePage();
    void rulerStaysOnItsPageWhenZoomed();
    void rulerIsPaintedOverThePage();
    void rulerShowsOverTheDeskBesideThePage();
    void rulerScrollsWithItsPageLeavingNothingBehind();
    void rulerShowsWhereItLiesAfterTheViewChanges();
    void rulerIsPlacedOncePerZoomStep();
    void rulerGoesWithTheCanvas();
    void rulerFollowsPagesAddedAndRemoved();
    void newDocumentHidesTheRuler();
    void otherPagesStayVisibleWhileDrawing();
    void pagesFillTheirPlace();
    void drawingIsSmoothWhileItIsDrawn_data();
    void drawingIsSmoothWhileItIsDrawn();
    void widgetLivesInItsScrollArea();
    void rendererKeepsBuffersForPagesInView();
    void rendererRedrawsDirtyRegions();
    void regionsDrawnAgainLeaveNoSeams_data();
    void regionsDrawnAgainLeaveNoSeams();
    void rendererLeavesPagesOutOfViewAlone();
    void pagePositionsWithMixedPageSizes();
};

void TestCanvasView::initTestCase()
{
    prepareAppTests();
}

void TestCanvasView::narrowerPageIsCentred()
{
    // A page 300 wide above an A4 page (595 wide) lies in the middle of the canvas, 147 from its
    // left: painted there, and drawn on there, while the pen is down and after.
    Canvas canvas{QString()};
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.page(0).setWidth(300);
    canvas.page(0).setBackgroundColor(QInkDoc::yellow);
    canvas.widget->zoomTo(1.0);
    canvas.widget->updateAllPageBuffers(true);

    const auto paintedOnlyOnThePage = [&canvas] {
        const CanvasPicture image = pictureOfAll(*canvas.widget);
        const auto at = [&image](qreal x) {
            return image.pixelColor((QPointF(x, 300) * image.devicePixelRatio()).toPoint()); // the image has device pixels
        };
        return at(140) != QInkDoc::yellow && at(150) == QInkDoc::yellow && at(445) == QInkDoc::yellow && at(450) != QInkDoc::yellow;
    };
    QVERIFY(paintedOnlyOnThePage());

    QTest::mousePress(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(200, 100)).toPoint());
    QTest::mouseMove(canvas.widget, onWidget(*canvas.widget, QPoint(225, 100)).toPoint());
    QTest::mouseMove(canvas.widget, onWidget(*canvas.widget, QPoint(250, 100)).toPoint());
    QCOMPARE(canvas.widget->currentState(), State::DRAWING);
    QVERIFY(paintedOnlyOnThePage());
    QTest::mouseRelease(canvas.widget, Qt::LeftButton, {}, onWidget(*canvas.widget, QPoint(250, 100)).toPoint());

    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    const QRectF drawn = canvas.page(0).elements().at(0)->boundingRect();
    QVERIFY2(qAbs(drawn.center().x() - 78.0) < 2.0, qPrintable(QString::number(drawn.center().x()))); // (200 + 250) / 2 - 147
}

// A document handed to the canvas is taken as it is: its elements are not copied, which for a
// document of a million strokes took most of a second after opening it.
void TestCanvasView::documentShownWithoutCopyingItsElements()
{
    Canvas canvas{QString()};
    QInkDoc::Document document;
    document.pages.edit(0).appendElement(strokeAt(10, 10));
    const QInkDoc::Element *read = document.pages.at(0).elements().at(0).get();
    canvas.widget->setDocument(std::move(document));
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.page(0).elements().at(0).get(), read);
}

void TestCanvasView::removedPageIsReplacedInView()
{
    // Removing the page in view shows the next page in its place right away. That page was
    // off-screen before, so it had no page buffer drawn yet.
    Canvas canvas{QString()};
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.widget->zoomTo(1.0); // page 0 is 842 high, so the 600 high view shows only page 0
    canvas.page(1).setBackgroundColor(QInkDoc::yellow);
    canvas.widget->updateAllPageBuffers(true);

    canvas.widget->pageRemove();
    QCOMPARE(canvas.document().pages.size(), size_t(1));
    QCOMPARE(canvas.page(0).backgroundColor(), QInkDoc::yellow);
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    QCOMPARE(image.pixelColor(300, 300), QInkDoc::yellow);

    // The same when undoing an added page brings the next page into view.
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 0));
    canvas.page(0).setBackgroundColor(QInkDoc::white);
    canvas.widget->updateAllPageBuffers(true); // as after scrolling: the hidden yellow page loses its buffer
    QCOMPARE(pictureOfAll(*canvas.widget).pixelColor(300, 300), QInkDoc::white);
    canvas.stack().undo();
    QCOMPARE(pictureOfAll(*canvas.widget).pixelColor(300, 300), QInkDoc::yellow);
}

void TestCanvasView::undoingPageChangesResizesCanvas()
{
    // Undo and redo (Ctrl+Z, Ctrl+Y) of adding or removing a page resize the canvas like the page
    // buttons do, so there is no empty space below the last page and no page is cut off.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    const int onePage = canvas.widget->canvasRect().height();

    canvas.widget->pageAddEnd();
    const int twoPages = canvas.widget->canvasRect().height();
    QVERIFY(twoPages > onePage);

    canvas.widget->undo();
    QCOMPARE(canvas.widget->canvasRect().height(), onePage);
    canvas.widget->redo();
    QCOMPARE(canvas.widget->canvasRect().height(), twoPages);

    canvas.widget->pageRemove();
    QCOMPARE(canvas.widget->canvasRect().height(), onePage);
    canvas.widget->undo();
    QCOMPARE(canvas.widget->canvasRect().height(), twoPages);
    canvas.widget->redo();
    QCOMPARE(canvas.widget->canvasRect().height(), onePage);
}

void TestCanvasView::pageChangesKeepCanvasInPlace()
{
    // Adding or removing a page, and undoing or redoing that, keeps the pages centered in the view
    // (MainWindow centers them horizontally) and keeps the view where it was scrolled to.
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0); // pages are 595 wide, narrower than the 800 wide view
    canvas.widget->pageAddEnd();
    canvas.area.verticalScrollBar()->setValue(300);
    const int centered = canvas.widget->canvasRect().x();
    QVERIFY(centered > 0);

    const auto check = [&](const char *step) {
        QVERIFY2(canvas.widget->canvasRect().x() == centered,
                 qPrintable(QStringLiteral("%1: x is %2, not %3").arg(QLatin1String(step)).arg(canvas.widget->canvasRect().x()).arg(centered)));
        QVERIFY2(canvas.area.verticalScrollBar()->value() == 300, step);
        QVERIFY2(canvas.widget->canvasRect().y() == -300,
                 qPrintable(QStringLiteral("%1: y is %2, scrolled to %3")
                                .arg(QLatin1String(step))
                                .arg(canvas.widget->canvasRect().y())
                                .arg(canvas.area.verticalScrollBar()->value())));
    };
    canvas.widget->pageAddEnd();
    check("add");
    canvas.widget->undo();
    check("undo add");
    canvas.widget->redo();
    check("redo add");
    canvas.widget->pageRemove();
    check("remove");
    canvas.widget->undo();
    check("undo remove");
}

namespace
{

// The colour of a page buffer at a page position, at zoom 1.
QColor bufferAt(Canvas &canvas, QPointF pos)
{
    const QImage image = canvas.widget->pageBuffers().at(0).toImage();
    return image.pixelColor((pos * image.devicePixelRatio()).toPoint());
}

bool greyish(QColor color)
{
    return std::abs(color.red() - 0xbd) < 30 && std::abs(color.green() - 0xbd) < 30 && std::abs(color.blue() - 0xbd) < 30;
}

}

// The page's paper is drawn into its buffer, under the ink.
void TestCanvasView::pageBufferShowsTheBackground()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.page(0).setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u"lw=2"));
    canvas.widget->updateAllPageBuffers(true);
    QVERIFY(greyish(bufferAt(canvas, {4 * 14.17, 100})));
    QCOMPARE(bufferAt(canvas, {4.5 * 14.17, 7.5 * 14.17}), QColor(Qt::white));
}

// Erasing a stroke draws the paper under it again.
void TestCanvasView::erasedStrokeShowsTheBackgroundAgain()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    canvas.page(0).setBackground(QInkDoc::PageBackground::fromXournal(u"graph", u"lw=2"));
    canvas.widget->updateAllPageBuffers(true);
    const QPointF onLine(4 * 14.17, 7.5 * 14.17);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.draw({onLine - QPointF(20, 0), onLine + QPointF(20, 0)});
    QVERIFY(!greyish(bufferAt(canvas, onLine)));

    canvas.widget->setCurrentTool(Widget::Tool::STROKE_ERASER);
    canvas.draw({onLine - QPointF(0, 10), onLine, onLine + QPointF(0, 10)});
    QVERIFY(canvas.page(0).elements().empty());
    QTRY_VERIFY(greyish(bufferAt(canvas, onLine))); // when the page is drawn again where it changed
}

// A page changed out of view, as by Apply to all pages, is drawn when it comes into view, not
// before: each page drawn costs time and memory, the more so on a paper of many lines.
void TestCanvasView::pageChangedOutOfViewIsDrawnWhenItComesIntoView()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    for (int i = 0; i < 4; ++i) {
        canvas.widget->pageAddEnd();
    }
    canvas.area.verticalScrollBar()->setValue(0);
    canvas.widget->updateAllPageBuffers();
    QVERIFY(canvas.widget->pageBuffers().at(4).isNull());

    canvas.stack().push(
        new ChangePageSettingsCommand(&canvas.widget->editor(), 4, QSizeF(595, 842), Qt::white, QInkDoc::PageBackground::fromXournal(u"graph", u"lw=2")));
    QVERIFY(canvas.widget->pageBuffers().at(4).isNull());

    canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->maximum());
    canvas.widget->updateAllPageBuffers();
    const QImage image = canvas.widget->pageBuffers().at(4).toImage();
    QVERIFY(!image.isNull());
    QVERIFY(greyish(image.pixelColor((QPointF(4 * 14.17, 100) * image.devicePixelRatio()).toPoint())));
}

namespace
{

QInkDoc::Document tallPages(int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    for (int i = 0; i < count; ++i) {
        QInkDoc::Page page;
        page.setWidth(100);
        page.setHeight(QInkDoc::Page::MaxSide);
        document.pages.push_back(page);
    }
    return document;
}

}

void TestCanvasView::longDocumentZoomsNoFurtherThanItsLastPageShows()
{
    // A canvas can be CanvasPlace::MaxSide pixels high, half of what an int holds: taller, its last
    // pages could not be reached. The zoom stops before, and says so.
    Canvas canvas{QString()};
    canvas.widget->setDocument(tallPages(13000)); // 187,200,000 points
    canvas.widget->zoomTo(5.0);
    QCOMPARE(canvas.widget->zoom(), 5.0);
    QCOMPARE(canvas.widget->statusText(), QString());
    canvas.widget->zoomTo(8.0);
    QVERIFY(canvas.widget->zoom() > 5.7);
    QVERIFY(canvas.widget->canvasRect().height() < QInkDoc::CanvasPlace::MaxSide); // not cut
    QVERIFY(canvas.widget->canvasRect().height() > QInkDoc::CanvasPlace::MaxSide * 0.999);
    QVERIFY(canvas.widget->statusText().contains(QStringLiteral("too long")));
    canvas.widget->pageLast();
    QCOMPARE(canvas.widget->currentPage(), size_t(12999));
    const qreal largest = canvas.widget->zoom();
    canvas.widget->zoomIn();
    QCOMPARE(canvas.widget->zoom(), largest);
    QVERIFY(!canvas.widget->statusText().isEmpty());
    canvas.widget->zoomOut();
    QVERIFY(canvas.widget->zoom() < largest);
    QCOMPARE(canvas.widget->statusText(), QString());
    // A short document zooms as far as ever.
    canvas.widget->setDocument(QInkDoc::Document());
    canvas.widget->zoomTo(20.0);
    QCOMPARE(canvas.widget->zoom(), Widget::MaxZoom);
    QCOMPARE(canvas.widget->statusText(), QString());
}

void TestCanvasView::pagesAddedAtTheLargestZoomCanBeReached()
{
    Canvas canvas{QString()};
    canvas.widget->setDocument(tallPages(8000));
    canvas.widget->zoomTo(10.0);
    const qreal before = canvas.widget->zoom();
    canvas.widget->pageLast();
    for (int i = 0; i < 5; ++i) {
        canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), canvas.document().pages.size()));
        const size_t added = canvas.document().pages.size() - 1;
        canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(),
                                                          static_cast<int>(added),
                                                          QSizeF(100, QInkDoc::Page::MaxSide),
                                                          Qt::white,
                                                          QInkDoc::PageBackground()));
    }
    QVERIFY(canvas.widget->zoom() < before);
    QVERIFY(canvas.widget->canvasRect().height() < QInkDoc::CanvasPlace::MaxSide);
    canvas.widget->pageLast();
    QCOMPARE(canvas.widget->currentPage(), size_t(8004));
}

namespace
{

// The middle of the canvas's view, on the canvas.
QPointF viewMiddle(const Widget &widget, const QAbstractScrollArea &area)
{
    return widget.fromView(QRectF(area.viewport()->rect()).center());
}

}

// View › Ruler shows the ruler at the middle of the view, level, in the page's millimetres, and
// hides it again.
void TestCanvasView::rulerShowsAtTheMiddleOfTheView()
{
    MainWindow window;
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));
    auto widget = window.findChild<Widget *>();
    QAction *ruler = actionNamed(window, u"&Ruler");
    QVERIFY(ruler && ruler->isCheckable());
    QVERIFY(!widget->rulerShown());

    ruler->trigger();
    QVERIFY(widget->rulerShown());
    QVERIFY(ruler->isChecked());
    QCOMPARE(widget->rulerPlace()->angle, 0.0);
    const QPointF middle = viewMiddle(*widget, *widget->scrollArea());
    QVERIFY(QLineF(widget->ruler().centre, middle).length() <= 1.0);
    QVERIFY(qFuzzyCompare(widget->ruler().pixelsPerMm, widget->zoom() * 72.0 / 25.4));

    ruler->trigger();
    QVERIFY(!widget->rulerShown());
    QVERIFY(!ruler->isChecked());
}

void TestCanvasView::rulerMeasuresThePage_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("0.5") << 0.5;
    QTest::newRow("1.5") << 1.5;
    QTest::newRow("4") << 4.0;
}

// The ruler's millimetres are the page's, zoomed with it: real ones at 100%.
void TestCanvasView::rulerMeasuresThePage()
{
    QFETCH(qreal, zoom);
    Canvas canvas;
    canvas.widget->setRulerShown(true);
    canvas.widget->zoomTo(zoom);
    QCOMPARE(canvas.widget->zoom(), zoom);
    QVERIFY(qFuzzyCompare(canvas.widget->ruler().pixelsPerMm, zoom * 72.0 / 25.4));
}

// The ruler lies on its page: a zoom keeps it on the same page point.
void TestCanvasView::rulerStaysOnItsPageWhenZoomed()
{
    Canvas canvas;
    canvas.widget->setRulerShown(true);
    const Widget::RulerPlace before = *canvas.widget->rulerPlace();
    canvas.widget->zoomTo(2.0);
    const Widget::RulerPlace after = *canvas.widget->rulerPlace();
    QCOMPARE(after.pageNum, before.pageNum);
    QCOMPARE(after.pagePos, before.pagePos);
    QVERIFY(QLineF(canvas.widget->ruler().centre, canvas.widget->pageLayout().toCanvas(after.pagePos, after.pageNum)).length() < 1e-6);
}

namespace
{

// The view as it shows: the pages, the desk around them and the ruler over both.
QImage viewImage(Canvas &canvas)
{
    return canvas.area.viewport()->grab().toImage();
}

QRgb pixelAt(const QImage &image, QPointF inView)
{
    return image.pixel((inView * image.devicePixelRatio()).toPoint());
}

}

void TestCanvasView::positionsInTheViewAndOnTheCanvas_data()
{
    QTest::addColumn<qreal>("width");
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("narrower than the view") << 300.0 << 1.0;
    QTest::newRow("narrower, zoomed in") << 300.0 << 2.0;
    QTest::newRow("wider than the view") << 1500.0 << 1.0;
    QTest::newRow("wider, zoomed in") << 1500.0 << 2.0;
}

// A canvas position converted to the view is where the view shows it, and back again the same.
void TestCanvasView::positionsInTheViewAndOnTheCanvas()
{
    QFETCH(qreal, width);
    QFETCH(qreal, zoom);
    Canvas canvas{QString()};
    canvas.widget->editor().setPageSettings(0, QSizeF(width, 2000), QInkDoc::yellow, QInkDoc::PageBackground());
    QInkDoc::Stroke dot;
    dot.points = QPolygonF({QPointF(140, 400), QPointF(160, 400)});
    dot.pressures = {1.0, 1.0};
    dot.penWidth = 20;
    dot.color = QInkDoc::black;
    canvas.page(0).appendElement(dot.clone());
    canvas.widget->zoomTo(zoom);
    canvas.area.horizontalScrollBar()->setValue(37);
    canvas.area.verticalScrollBar()->setValue(301);
    canvas.widget->updateAllPageBuffers(true);

    const QPointF onCanvas = canvas.widget->pageLayout().toCanvas(QPointF(150, 400), 0);
    const QPointF inView = canvas.widget->toView(onCanvas);
    QCOMPARE(canvas.widget->fromView(inView), onCanvas);
    QCOMPARE(canvas.widget->fromGlobal(canvas.widget->toGlobal(onCanvas)), onCanvas);
    QCOMPARE(canvas.widget->toGlobal(onCanvas), canvas.area.viewport()->mapToGlobal(inView));
    QCOMPARE(QPointF(canvas.widget->canvasRect().topLeft()), canvas.widget->toView(QPointF(0, 0)));
    QCOMPARE(canvas.widget->canvasRect().size(), canvas.widget->pageLayout().canvasSize());

    QVERIFY(canvas.area.viewport()->rect().contains(inView.toPoint()));
    const QImage view = viewImage(canvas);
    QCOMPARE(QColor(pixelAt(view, inView)).lightness(), 0);
    QCOMPARE(QColor(pixelAt(view, inView + QPointF(0, 15) * zoom)), QInkDoc::yellow);
}

// However long the document, the canvas is a widget as large as the view.
void TestCanvasView::canvasIsAsLargeAsTheView()
{
    Canvas canvas{QString()};
    const QWidget *viewport = canvas.area.viewport();
    for (int i = 0; i < 30; ++i) {
        canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    }
    canvas.widget->zoomTo(3.0);
    QCOMPARE(canvas.widget->geometry(), viewport->rect());
    canvas.area.resize(700, 900);
    QCoreApplication::processEvents();
    QCOMPARE(canvas.widget->geometry(), viewport->rect());
    canvas.widget->zoomTo(0.1);
    canvas.area.verticalScrollBar()->setValue(50);
    QCoreApplication::processEvents();
    QCOMPARE(canvas.widget->geometry(), viewport->rect());
}

// The wheel or a finger moves the view while the pen is down: the stroke goes on where the pen is on
// the page now, without the pen having moved on the screen.
void TestCanvasView::strokeGoesOnWhereThePenIsAsTheViewScrolls()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.pen(QEvent::MouseButtonPress, {100, 100});
    canvas.pen(QEvent::MouseMove, {150, 110});
    const QPointF pen = canvas.widget->toView({150, 110});
    canvas.area.verticalScrollBar()->setValue(120);
    canvas.pen(QEvent::MouseMove, canvas.widget->fromView(pen));
    canvas.pen(QEvent::MouseButtonRelease, canvas.widget->fromView(pen));
    QCOMPARE(canvas.page(0).elements().size(), size_t(1));
    QCOMPARE(canvas.stroke(0, 0)->points.first(), QPointF(100, 100));
    QCOMPARE(canvas.stroke(0, 0)->points.last(), QPointF(150, 230));
}

// Scrolled to the document's end, a view made higher or lower shows its end still, with nothing
// below it.
void TestCanvasView::resizedAtTheEndStaysAtTheEnd()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    QScrollBar *bar = canvas.area.verticalScrollBar();
    const auto atTheEnd = [&] {
        QCoreApplication::processEvents();
        return bar->value() == bar->maximum() && canvas.widget->canvasRect().bottom() == canvas.area.viewport()->rect().bottom()
            && canvas.widget->currentPage() == 1;
    };
    bar->setValue(bar->maximum());
    QVERIFY(atTheEnd());
    canvas.area.resize(800, 800);
    QVERIFY(atTheEnd());
    canvas.area.resize(800, 500);
    bar->setValue(bar->maximum());
    QVERIFY(atTheEnd());
}

namespace
{

// Counts how often a widget comes and goes.
class ShownCounter : public QObject
{
public:
    int changes = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        changes += event->type() == QEvent::Show || event->type() == QEvent::Hide ? 1 : 0;
        return QObject::eventFilter(watched, event);
    }
};

}

// Zooming across the size at which the document fits the view: each scroll bar comes or goes once,
// not back and forth, as one takes the room the other axis needs.
void TestCanvasView::scrollBarsComeAndGoAtOnce()
{
    Canvas canvas{QString()};
    QVERIFY(QTest::qWaitForWindowExposed(&canvas.area));
    canvas.widget->editor().setPageSettings(0, QSizeF(800, 600), Qt::white, QInkDoc::PageBackground()); // the view's shape
    ShownCounter vertical;
    ShownCounter horizontal;
    canvas.area.verticalScrollBar()->installEventFilter(&vertical);
    canvas.area.horizontalScrollBar()->installEventFilter(&horizontal);
    bool cameAndWent = false;
    for (int i = 0; i <= 120; ++i) {
        const qreal zoom = 0.97 + 0.001 * (i <= 60 ? i : 120 - i);
        vertical.changes = 0;
        horizontal.changes = 0;
        canvas.widget->zoomTo(zoom);
        QCoreApplication::processEvents();
        QVERIFY2(vertical.changes <= 1 && horizontal.changes <= 1, qPrintable(QString::number(zoom)));
        cameAndWent |= vertical.changes == 1;
        const QSize size = canvas.widget->pageLayout().canvasSize();
        const QSize view = canvas.area.viewport()->size();
        QCOMPARE(canvas.area.verticalScrollBar()->isVisible(), size.height() > view.height());
        QCOMPARE(canvas.area.horizontalScrollBar()->isVisible(), size.width() > view.width());
        QCOMPARE(canvas.area.verticalScrollBar()->maximum(), std::max(0, size.height() - view.height()));
    }
    QVERIFY(cameAndWent);
}

void TestCanvasView::clonedWindowShowsTheSamePlace_data()
{
    QTest::addColumn<qreal>("zoom");
    QTest::newRow("fitting the width, as a document opens") << 0.0;
    QTest::newRow("50 %") << 0.5;
    QTest::newRow("200 %") << 2.0;
}

void TestCanvasView::clonedWindowShowsTheSamePlace()
{
    QFETCH(qreal, zoom);
    Window w(60000, 60000);
    w.draw(100);
    for (int i = 0; i < 3; ++i) {
        w.widget->pageAddEnd();
    }
    if (zoom > 0.0) {
        w.widget->zoomTo(zoom);
    }
    auto *area = qobject_cast<QAbstractScrollArea *>(w.window.centralWidget());
    QVERIFY(area);
    area->verticalScrollBar()->setValue(area->verticalScrollBar()->maximum() / 3);
    area->horizontalScrollBar()->setValue(area->horizontalScrollBar()->maximum() / 2);
    const QList<QWidget *> before = QApplication::topLevelWidgets();
    QVERIFY(QMetaObject::invokeMethod(&w.window, "cloneWindow"));
    const QList<MainWindow *> clones = otherWindows(before);
    QCOMPARE(clones.size(), 1);
    const std::unique_ptr<MainWindow> clone(clones.first());
    QVERIFY(QTest::qWaitForWindowExposed(clone.get()));
    QCOMPARE(clone->size(), w.window.size());
    auto *itsArea = qobject_cast<QAbstractScrollArea *>(clone->centralWidget());
    auto *itsCanvas = clone->findChild<Widget *>();
    QCOMPARE(itsCanvas->zoom(), w.widget->zoom());
    QCOMPARE(itsArea->verticalScrollBar()->maximum(), area->verticalScrollBar()->maximum());
    QCOMPARE(itsArea->verticalScrollBar()->value(), area->verticalScrollBar()->value());
    QCOMPARE(itsArea->horizontalScrollBar()->value(), area->horizontalScrollBar()->value());
    QCOMPARE(itsCanvas->canvasRect(), w.widget->canvasRect());
}

// Left goes left, whichever way the window's language reads.
void TestCanvasView::arrowKeysScrollTheirWayInARightToLeftWindow()
{
    Window w(60000, 60000);
    w.window.setLayoutDirection(Qt::RightToLeft);
    w.widget->zoomTo(4.0);
    auto *area = w.widget->scrollArea();
    area->horizontalScrollBar()->setValue(300);
    QTest::keyClick(area, Qt::Key_Left);
    QCOMPARE(area->horizontalScrollBar()->value(), 280);
    QTest::keyClick(area, Qt::Key_Right);
    QTest::keyClick(area, Qt::Key_Right);
    QCOMPARE(area->horizontalScrollBar()->value(), 320);
    w.window.setLayoutDirection(Qt::LeftToRight);
    QTest::keyClick(area, Qt::Key_Left);
    QCOMPARE(area->horizontalScrollBar()->value(), 300);
}

void TestCanvasView::pagesLieOnADeskWithAShadow_data()
{
    // Breeze's window colours: the desk is darker than a light one, lighter than a dark one.
    QTest::addColumn<QColor>("window");
    QTest::addColumn<QColor>("desk");
    QTest::newRow("light") << QColor(0xef, 0xf0, 0xf1) << QColor(0xef, 0xf0, 0xf1).darker(112);
    QTest::newRow("dark") << QColor(0x20, 0x23, 0x26) << QColor(0x20, 0x23, 0x26).lighter(130);
}

// Around the pages and between them lies a desk set apart from the theme's window, and each page
// casts a small shadow on it, below more than beside.
void TestCanvasView::pagesLieOnADeskWithAShadow()
{
    QFETCH(QColor, window);
    QFETCH(QColor, desk);
    Canvas canvas{QString()};
    QPalette palette = canvas.area.palette();
    palette.setColor(QPalette::Window, window);
    canvas.area.setPalette(palette);
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    canvas.widget->zoomTo(0.5); // A4 pages 298 wide, 421 high, in an 800 wide view
    const QImage image = viewImage(canvas);
    const auto inView = [&canvas](QPointF onCanvas) {
        return canvas.widget->toView(onCanvas.toPoint());
    };
    const auto darkness = [](QRgb rgb) {
        return 255 * 3 - qRed(rgb) - qGreen(rgb) - qBlue(rgb);
    };

    QCOMPARE(pixelAt(image, QPointF(10, 100)), desk.rgb()); // beside the pages
    QCOMPARE(pixelAt(image, inView(QPointF(150, 200))), qRgb(255, 255, 255)); // the paper
    const QRgb deskRgb = desk.rgb();
    // Just below the first page, and just beside it: darker than the desk, below more.
    const QRgb below = pixelAt(image, inView(QPointF(150, 422)));
    const QRgb beside = pixelAt(image, inView(QPointF(299, 200)));
    QVERIFY(darkness(below) > darkness(deskRgb));
    QVERIFY(darkness(beside) > darkness(deskRgb));
    QVERIFY(darkness(below) >= darkness(beside));
    // Farther than the shadow reaches, the desk again.
    QCOMPARE(pixelAt(image, inView(QPointF(306, 200))), desk.rgb());
}

// Every frame of a scroll repaints the view: the desk and its shadows are not painted where a page
// covers them, nor the window's background under the canvas, which paints all of the view.
// See-through paper, which older files may hold, shows the desk.
void TestCanvasView::theDeskIsNotPaintedUnderPages()
{
    Canvas canvas{QString()};
    QVERIFY(canvas.widget->testAttribute(Qt::WA_OpaquePaintEvent));
    QVERIFY(canvas.area.viewport()->testAttribute(Qt::WA_OpaquePaintEvent));
    canvas.widget->zoomTo(0.5); // an A4 page 298 wide, 421 high, in an 800 wide view
    const QRect view = canvas.area.viewport()->rect();
    const QPoint page = canvas.widget->canvasRect().topLeft();
    const auto deskAt = [&](QPoint inView) {
        return canvas.widget->deskIn(view).bare.contains(inView);
    };
    QVERIFY(!deskAt(page + QPoint(150, 200)));
    QVERIFY(!deskAt(page + QPoint(3, 3)));
    // Up to the page's edges and just within them, which may lie between pixels at other scales.
    QVERIFY(deskAt(page + QPoint(-1, 200)));
    QVERIFY(deskAt(page + QPoint(0, 200)));
    QVERIFY(deskAt(page + QPoint(297, 200)));
    QVERIFY(deskAt(QPoint(10, 100)));
    // Under the pen, in the middle of a page, there is none to paint.
    QVERIFY(canvas.widget->deskIn(QRect(page + QPoint(100, 100), QSize(30, 30))).bare.isEmpty());

    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(),
                                                      0,
                                                      QSizeF(595, 842),
                                                      QColor(255, 255, 255, 128),
                                                      canvas.widget->editor().document().pages[0].background()));
    QVERIFY(deskAt(page + QPoint(150, 200)));
}

// What the view shows once a page shrinks or moves is what a full repaint would show: its old
// shadow, outside the canvas, is painted over too.
void TestCanvasView::shadowsLeaveNothingBehind()
{
    Canvas canvas{QString()};
    canvas.area.setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn); // the view keeps its size
    canvas.area.setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 1));
    QWidget *viewport = canvas.area.viewport();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas.area));
    if (canvas.area.screen()->grabWindow(canvas.area.winId()).width() < qRound(canvas.area.width() * canvas.area.devicePixelRatio())) {
        // The offscreen platform grabs at one pixel per unit at any scale, so it does not hold
        // the pixels a stale shadow leaves; the canvas is placed alike at any scale.
        QSKIP("the platform's window grab is not at the display's scale");
    }
    // What the window holds (the offscreen platform's backing store), and what a full repaint
    // would show.
    const auto shownAndRepainted = [&canvas, viewport] {
        QCoreApplication::processEvents();
        QWidget *window = canvas.area.window();
        const QImage whole = canvas.area.screen()->grabWindow(window->winId()).toImage();
        const qreal scale = qreal(whole.width()) / window->width(); // pixels per unit, as grabbed
        const QRect inWindow(viewport->mapTo(window, QPoint(0, 0)), viewport->size());
        QImage shown = whole.copy(QRectF(QPointF(inWindow.topLeft()) * scale, QSizeF(inWindow.size()) * scale).toRect());
        QImage repainted = viewport->grab().toImage();
        shown.setDevicePixelRatio(repainted.devicePixelRatio());
        return std::pair{shown.convertToFormat(QImage::Format_RGB32), repainted.convertToFormat(QImage::Format_RGB32)};
    };
    canvas.widget->zoomTo(0.5);
    shownAndRepainted();
    canvas.widget->zoomTo(0.25); // narrower and shorter
    auto [shown, repainted] = shownAndRepainted();
    QCOMPARE(shown, repainted);
    canvas.widget->zoomTo(0.5);
    shownAndRepainted();
    canvas.area.verticalScrollBar()->setValue(200); // moved
    std::tie(shown, repainted) = shownAndRepainted();
    QCOMPARE(shown, repainted);
}

// Pages much wider and narrower than the first (A0 and small paper among A3 pages): a document
// shown fits its first page to the view, in its middle, and wider pages reach past it on both
// sides alike. Fit Width puts the view back there after scrolling sideways.
void TestCanvasView::viewCentredOnThePages()
{
    Canvas canvas{QString()};
    QInkDoc::Document document;
    document.pages.edit(0).setWidth(842);
    document.pages.edit(0).setHeight(1191);
    QInkDoc::Page wide;
    wide.setWidth(2384);
    wide.setHeight(3370);
    document.pages.push_back(wide);
    QInkDoc::Page narrow;
    narrow.setWidth(300);
    narrow.setHeight(300);
    document.pages.push_back(narrow);
    canvas.widget->setDocument(std::move(document));
    QCoreApplication::processEvents();
    QWidget *viewport = canvas.area.viewport();
    const auto firstPageInView = [&canvas] {
        const QRectF onCanvas(canvas.widget->pageLayout().pageLeft(0), 0, canvas.page(0).pixelWidth(canvas.widget->zoom()), 10);
        return QRectF(canvas.widget->toView(onCanvas.topLeft().toPoint()), onCanvas.size());
    };
    const auto centred = [&] {
        const QRectF page = firstPageInView();
        // As wide as the view, give or take a pixel, and in its middle.
        return qAbs(page.width() - viewport->width()) <= 2.0 && qAbs(page.center().x() - viewport->width() / 2.0) <= 1.0;
    };
    QVERIFY2(centred(),
             qPrintable(QStringLiteral("first page at %1 to %2, view %3").arg(firstPageInView().left()).arg(firstPageInView().right()).arg(viewport->width())));
    canvas.area.horizontalScrollBar()->setValue(0);
    canvas.widget->zoomFitWidth();
    QVERIFY(centred());
}

// The ruler is painted over the page, and nothing else changes.
void TestCanvasView::rulerIsPaintedOverThePage()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(1.0);
    const QPointF middle = QRectF(canvas.area.viewport()->rect()).center();
    // In its body, between the angle in the middle and the ticks of the bottom edge.
    const QPointF inBody = middle + QPointF(30.0, 7.0 * 72.0 / 25.4);
    const QPointF outside = middle + QPointF(0.0, 150.0);
    const QImage before = viewImage(canvas);

    canvas.widget->setRulerShown(true);
    const QImage after = viewImage(canvas);
    QVERIFY(pixelAt(before, inBody) != pixelAt(after, inBody));
    QCOMPARE(pixelAt(after, outside), pixelAt(before, outside));
}

// Millions of pixels down, past what a widget can be and what a float counts in whole pixels, the
// pen draws where it is, and the ruler lies where it shows.
void TestCanvasView::farDownALongDocument()
{
    Canvas canvas{QString()};
    canvas.widget->setDocument(tallPages(8000));
    canvas.widget->zoomTo(9.0); // 1,036,880,000 pixels
    QCOMPARE(canvas.widget->zoom(), 9.0);
    canvas.widget->pageLast();
    canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->value() + 3001);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.widget->setPenWidth(1.0);
    const double pageTop = 7999.0 * (QInkDoc::Page::MaxSide * 9.0 + 10.0);
    QCOMPARE(canvas.widget->pageLayout().pageTop(7999), pageTop);

    // By the scroll bar: the page's points under places in the view.
    const double above = canvas.area.verticalScrollBar()->value() - pageTop;
    const QPointF left = canvas.widget->toView(QPointF(0, 0));
    const auto onPage = [&](QPointF inView) {
        return QPointF(inView.x() - left.x(), inView.y() + above) / 9.0;
    };
    const QPointF from(300.25, 200.5);
    const QPointF to(420.75, 200.5);
    canvas.pen(QEvent::MouseButtonPress, canvas.widget->fromView(from));
    canvas.pen(QEvent::MouseMove, canvas.widget->fromView(to));
    canvas.pen(QEvent::MouseButtonRelease, canvas.widget->fromView(to));
    const auto stroke = canvas.stroke(7999, 0);
    QVERIFY(stroke);
    QVERIFY(QLineF(stroke->points.first(), onPage(from)).length() < 0.01);
    QVERIFY(QLineF(stroke->points.last(), onPage(to)).length() < 0.01);

    // Its ink is there and nowhere else, as drawn and once the page is drawn sharp.
    const auto inkAt = [&](QPointF inView) {
        const QRect around(canvas.widget->fromView(inView).toPoint(), QSize(1, 1));
        return pictureOf(*canvas.widget, around).pixelColor(0, 0).lightness() < 128;
    };
    for (const bool sharp : {false, true}) {
        if (sharp) {
            canvas.widget->updateAllPageBuffers(true);
            QTRY_COMPARE(canvas.widget->drawQueue().unfinished(), 0);
        }
        QVERIFY(inkAt({360, 200}));
        QVERIFY(!inkAt({360, 180}));
        QVERIFY(!inkAt({360, 220}));
        QVERIFY(!inkAt({280, 200}));
        QVERIFY(!inkAt({440, 200}));
    }

    // The ruler comes to the middle of the view, and shows there.
    const QPointF middle = QRectF(canvas.area.viewport()->rect()).center();
    // In its body, between the angle in the middle and the ticks of the bottom edge.
    const QPointF inBody = middle + QPointF(30.0, 7.0 * 72.0 / 25.4);
    const QImage without = viewImage(canvas);
    canvas.widget->setRulerShown(true);
    QVERIFY(QLineF(canvas.widget->toView(canvas.widget->ruler().centre), middle).length() <= 1.0);
    QVERIFY(pixelAt(viewImage(canvas), inBody) != pixelAt(without, inBody));
}

// The pages lie on a desk: the ruler shows whole over the desk beside the page too, not cut off
// where the page ends. Its outline, ticks and numbers show there; its see-through body may be the
// desk's own colour.
void TestCanvasView::rulerShowsOverTheDeskBesideThePage()
{
    Canvas canvas{QString()};
    canvas.widget->zoomTo(0.5); // a page 298 pixels wide, in a view 800 wide
    QCoreApplication::processEvents();
    QVERIFY(canvas.widget->canvasRect().x() > 150);
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({0, QPointF(0.0, 200.0), 0.0}); // its middle on the page's left edge
    // Its left half, 105 mm long and 25 mm across at half size, all on the desk.
    const qreal mm = 0.5 * 72.0 / 25.4;
    const QPointF middle = canvas.widget->toView(canvas.widget->ruler().centre);
    const QRectF onDesk(middle + QPointF(-100.0 * mm, -12.5 * mm), middle + QPointF(-5.0 * mm, 12.5 * mm));
    QVERIFY(!onDesk.intersects(canvas.widget->canvasRect()));

    const QImage shown = viewImage(canvas);
    canvas.widget->setRulerShown(false);
    const QImage hidden = viewImage(canvas);
    int changed = 0;
    for (qreal y = onDesk.top(); y < onDesk.bottom(); y += 1.0) {
        for (qreal x = onDesk.left(); x < onDesk.right(); x += 1.0) {
            changed += pixelAt(shown, QPointF(x, y)) != pixelAt(hidden, QPointF(x, y)) ? 1 : 0;
        }
    }
    // Ticks every millimetre on both edges, and numbers: far more than an outline alone.
    QVERIFY2(changed > 200, qPrintable(QString::number(changed)));
}

// The ruler moves with its page as the view scrolls, and leaves nothing where it was.
void TestCanvasView::rulerScrollsWithItsPageLeavingNothingBehind()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.area.show();
    QVERIFY(QTest::qWaitForWindowExposed(&canvas.area));
    const QPointF middle = QRectF(canvas.area.viewport()->rect()).center();
    const QPointF inBody = middle + QPointF(30.0, 7.0 * 72.0 / 25.4);
    const QImage page = viewImage(canvas);
    canvas.widget->setRulerShown(true);
    QVERIFY(pixelAt(viewImage(canvas), inBody) != pixelAt(page, inBody));

    canvas.area.verticalScrollBar()->setValue(canvas.area.verticalScrollBar()->value() + 200);
    QCoreApplication::processEvents();
    const QImage scrolled = viewImage(canvas);
    QCOMPARE(pixelAt(scrolled, inBody), pixelAt(page, inBody)); // white paper again
    QVERIFY(pixelAt(scrolled, inBody - QPointF(0, 200)) != pixelAt(page, inBody));
}

namespace
{

// The layer the ruler shows on: the viewport's other child, beside the canvas.
QWidget *rulerLayer(Canvas &canvas)
{
    const QList<QWidget *> children = canvas.area.viewport()->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
    for (QWidget *child : children) {
        if (child != canvas.widget) {
            return child;
        }
    }
    return nullptr;
}

// The ruler shows where it lies now: its layer is over it, in the view.
bool rulerShowsWhereItLies(Canvas &canvas)
{
    const QWidget *layer = rulerLayer(canvas);
    const QRect expected = canvas.widget->rulerRect().translated(canvas.widget->canvasRect().topLeft());
    if (!layer || !layer->isVisible() || layer->geometry() != expected) {
        qWarning() << "layer" << (layer ? layer->geometry() : QRect()) << "ruler" << expected;
        return false;
    }
    return true;
}

// Counts the moves and resizes of a widget.
class GeometryCounter : public QObject
{
public:
    int moves = 0;
    int resizes = 0;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        moves += event->type() == QEvent::Move ? 1 : 0;
        resizes += event->type() == QEvent::Resize ? 1 : 0;
        return QObject::eventFilter(watched, event);
    }
};

}

// Whatever moves the pages in the view, the ruler shows where it lies on its page: after a zoom,
// a page before it growing, and a page before it removed.
void TestCanvasView::rulerShowsWhereItLiesAfterTheViewChanges()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({1, QPointF(300.0, 100.0), 20.0});
    QVERIFY(rulerShowsWhereItLies(canvas));

    canvas.widget->zoomTo(0.5);
    QCoreApplication::processEvents();
    QVERIFY(rulerShowsWhereItLies(canvas));

    // Taller only: the canvas grows and does not move.
    canvas.stack().push(new ChangePageSettingsCommand(&canvas.widget->editor(), 0, QSizeF(595, 1190), Qt::white, canvas.page(0).background()));
    QCoreApplication::processEvents();
    QVERIFY(rulerShowsWhereItLies(canvas));

    canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), 0));
    QCoreApplication::processEvents();
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    QVERIFY(rulerShowsWhereItLies(canvas));
}

// A zoom step moves the ruler once, not once for each thing it changes (the canvas's size, the
// scroll bars): it is painted once at its new place.
void TestCanvasView::rulerIsPlacedOncePerZoomStep()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.area.verticalScrollBar()->setValue(300);
    canvas.widget->setRulerShown(true);
    QWidget *layer = rulerLayer(canvas);
    QVERIFY(layer);
    GeometryCounter counter;
    layer->installEventFilter(&counter);

    canvas.widget->zoomTo(1.5); // anchored at the middle of the view: it scrolls as well
    QVERIFY(rulerShowsWhereItLies(canvas));
    QCOMPARE(counter.moves, 1);
    QCOMPARE(counter.resizes, 1);
}

// The ruler goes with its canvas: taken out of the view and deleted, it leaves nothing behind.
void TestCanvasView::rulerGoesWithTheCanvas()
{
    Canvas canvas{QString()};
    canvas.widget->setRulerShown(true);
    QWidget *viewport = canvas.area.viewport();
    delete canvas.widget;
    QVERIFY(viewport->findChildren<QWidget *>(Qt::FindDirectChildrenOnly).isEmpty());
    viewport->grab(); // nothing left to paint a ruler of a canvas gone
}

// The ruler stays on the page it lies on when pages are added before it or removed, and on the last
// page when its own goes.
void TestCanvasView::rulerFollowsPagesAddedAndRemoved()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 2));
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({1, QPointF(100, 200), 30.0});

    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 0));
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(2));
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 4));
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(2));
    canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), 0));
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(1));
    while (canvas.document().pages.size() > 1) {
        canvas.stack().push(new RemovePageCommand(&canvas.widget->editor(), canvas.document().pages.size() - 1));
    }
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    QCOMPARE(canvas.widget->rulerPlace()->pagePos, QPointF(100, 200));
    QCOMPARE(canvas.widget->rulerPlace()->angle, 30.0);
}

// Another document in the window puts the ruler away.
void TestCanvasView::newDocumentHidesTheRuler()
{
    MainWindow window;
    auto widget = window.findChild<Widget *>();
    QAction *ruler = actionNamed(window, u"&Ruler");
    QVERIFY(ruler);
    ruler->trigger();
    QVERIFY(widget->rulerShown());
    actionNamed(window, u"&New File")->trigger();
    QVERIFY(!widget->rulerShown());
    QVERIFY(!ruler->isChecked());
}

// Converting between canvas and page positions when the pages above have other heights than the
// page itself. The canvas stacks pages with a 10 pixel gap.
void TestCanvasView::pagePositionsWithMixedPageSizes()
{
    Canvas canvas{QString()};
    canvas.page(0).setHeight(400);
    QInkDoc::Page tall;
    tall.setHeight(1000);
    QInkDoc::Page shortPage;
    shortPage.setHeight(300);
    QInkDoc::Document document = canvas.document();
    document.pages.push_back(tall);
    document.pages.push_back(shortPage);
    canvas.widget->setDocument(document);
    canvas.widget->zoomTo(1.0);

    const QPointF onLastPage(30, 1460); // 400 + 10 + 1000 + 10 + 40
    QCOMPARE(canvas.widget->pageLayout().pageAt(onLastPage.y()), size_t(2));
    QCOMPARE(canvas.widget->pageLayout().toPage(onLastPage, 2), QPointF(30, 40));
    QCOMPARE(canvas.widget->pageLayout().toCanvas(QPointF(30, 40), 2), onLastPage);
}

void TestCanvasView::otherPagesStayVisibleWhileDrawing()
{
    // While the pen is down, a repaint of the canvas (here: grabbing all of it) shows every
    // page, not only the one being drawn on. The view shows the bottom of page 0 and the top
    // of page 1 (only visible pages have their buffers drawn).
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.page(1).setBackgroundColor(QInkDoc::yellow);
    canvas.area.verticalScrollBar()->setValue(500);
    canvas.widget->updateAllPageBuffers(true);

    canvas.pen(QEvent::MouseButtonPress, {100, 800});
    canvas.pen(QEvent::MouseMove, {100, 830});
    canvas.pen(QEvent::MouseMove, {100, 900});
    QCOMPARE(canvas.widget->currentState(), State::DRAWING);
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {100, 900});

    const qreal scale = image.devicePixelRatio(); // the image has device pixels
    QCOMPARE(image.pixelColor((QPointF(100, 900) * scale).toPoint()), QInkDoc::yellow); // under the pen
    QCOMPARE(image.pixelColor((QPointF(300, 1050) * scale).toPoint()), QInkDoc::yellow); // away from the pen
}

void TestCanvasView::drawingIsSmoothWhileItIsDrawn_data()
{
    QTest::addColumn<Widget::Tool>("tool");
    QTest::newRow("pen") << Widget::Tool::PEN;
    QTest::newRow("line") << Widget::Tool::LINE;
    // Not the rectangle: its edges run along the pixels, and at some display scales end between
    // two of them, with nothing to smooth.
    QTest::newRow("circle") << Widget::Tool::CIRCLE;
}

// A stroke or shape is drawn smooth while the pen is still down, as it is once it is lifted: its
// slanted edges have pixels between the ink and the page, on every system.
void TestCanvasView::drawingIsSmoothWhileItIsDrawn()
{
    QFETCH(Widget::Tool, tool);
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.widget->setPenColor(Qt::black);
    canvas.widget->setPenWidth(3.0);
    canvas.widget->setCurrentTool(tool);
    canvas.pen(QEvent::MouseButtonPress, {100, 300});
    canvas.pen(QEvent::MouseMove, {200, 340});
    canvas.pen(QEvent::MouseMove, {300, 380});
    const CanvasPicture image = pictureOfAll(*canvas.widget);
    canvas.pen(QEvent::MouseButtonRelease, {300, 380});

    const qreal scale = image.devicePixelRatio();
    const QRect drawn = QRectF(QPointF(90, 290) * scale, QPointF(310, 390) * scale).toRect();
    int ink = 0;
    int between = 0;
    for (int y = drawn.top(); y <= drawn.bottom(); ++y) {
        for (int x = drawn.left(); x <= drawn.right(); ++x) {
            const int grey = qGray(image.pixel(x, y));
            ink += grey < 16 ? 1 : 0;
            between += grey >= 16 && grey < 240 ? 1 : 0;
        }
    }
    QVERIFY(ink > 0);
    QVERIFY2(between > ink / 4, qPrintable(QStringLiteral("%1 ink pixels, %2 between").arg(ink).arg(between)));
}

void TestCanvasView::pagesFillTheirPlace()
{
    // Each page's buffer covers the page's whole place on the canvas, at any display scale (ctest
    // runs these tests at 125% too). At 125%, buffers of 595 by 842 pixels used to cover only 476
    // by 674 points of an A4 page, cutting off its right and bottom.
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.page(0).setBackgroundColor(QInkDoc::yellow);
    canvas.area.verticalScrollBar()->setValue(275); // from above y 300 to below the page's end
    canvas.widget->updateAllPageBuffers(true);

    const CanvasPicture image = pictureOfAll(*canvas.widget);
    const qreal scale = image.devicePixelRatio();
    QCOMPARE(image.pixelColor((QPointF(593, 300) * scale).toPoint()), QInkDoc::yellow); // right edge
    QCOMPARE(image.pixelColor((QPointF(300, 840) * scale).toPoint()), QInkDoc::yellow); // bottom edge
}

// How a Widget is set up: it puts itself into the scroll area it is made for.
void TestCanvasView::widgetLivesInItsScrollArea()
{
    Canvas canvas;
    QCOMPARE(canvas.widget->parentWidget(), canvas.area.viewport());
    QCOMPARE(canvas.widget->scrollArea(), &canvas.area);
}

// The page buffers without a canvas: pages in view are rendered at the zoom and display scale,
// the others keep an empty buffer.
void TestCanvasView::rendererKeepsBuffersForPagesInView()
{
    QInkDoc::Document document;
    document.pages.push_back(QInkDoc::Page());
    document.pages.push_back(QInkDoc::Page());
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.5, 2.0};

    renderer.requestPages(settings, 1, 1, 1, 1);
    QCOMPARE(renderer.buffers().size(), size_t(3));
    QVERIFY(renderer.buffers().at(0).isNull());
    QCOMPARE(renderer.buffers().at(1).size(), QSize(1785, 2526)); // 595 x 842 x 1.5 x 2
    QCOMPARE(renderer.buffers().at(1).devicePixelRatio(), 2.0);
    QVERIFY(renderer.buffers().at(2).isNull());

    renderer.insertPage(0);
    QCOMPARE(renderer.buffers().size(), size_t(4));
    QVERIFY(renderer.buffers().at(0).isNull());
    renderer.removePage(0);
    QCOMPARE(renderer.buffers().at(1).size(), QSize(1785, 2526));
    QCOMPARE(renderer.emptyOverlay(1).size(), QSize(1785, 2526));
}

void TestCanvasView::rendererRedrawsDirtyRegions()
{
    QInkDoc::Document document;
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 0, 0, 0);
    QCOMPARE(renderer.buffers().at(0).toImage().pixelColor(105, 102), QColor(Qt::white));

    document.pages.edit(0).appendElement(strokeAt(100, 100)); // marks its dirty rect
    QVERIFY(!document.pages[0].dirtyRect().isNull());
    renderer.renderDirty(settings);
    QVERIFY(document.pages[0].dirtyRect().isNull());
    QVERIFY(renderer.buffers().at(0).toImage().pixelColor(105, 102) != QColor(Qt::white));
}

void TestCanvasView::regionsDrawnAgainLeaveNoSeams_data()
{
    QTest::addColumn<QString>("style");
    QTest::addColumn<qreal>("devicePixelRatio");
    for (const char *style : {"ruled", "lined", "staves", "graph", "dotted", "isograph"}) {
        for (const qreal ratio : {1.0, 1.25}) {
            QTest::addRow("%s at %g", style, ratio) << QString::fromLatin1(style) << ratio;
        }
    }
}

// Regions drawn again, as where the pen lifts or the eraser passes, look as the page drawn whole:
// no lighter notch in a line where a region ends.
void TestCanvasView::regionsDrawnAgainLeaveNoSeams()
{
    QFETCH(QString, style);
    QFETCH(qreal, devicePixelRatio);
    QInkDoc::Document document;
    document.pages.edit(0).setBackground(QInkDoc::PageBackground::fromXournal(style, u""));
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.5, devicePixelRatio};
    renderer.requestPages(settings, 0, 0, 0, 0);
    const QImage whole = renderer.buffers().at(0).toImage();

    for (int i = 0; i < 40; ++i) {
        // Odd sizes and places, across lines.
        const QRectF region(37.3 + 23.7 * i, 61.9 + 29.1 * i, 13.37 + 2.1 * (i % 7), 17.71 + 1.3 * (i % 5));
        renderer.renderRegion(0, region, settings);
    }
    const QImage patched = renderer.buffers().at(0).toImage();
    int worst = 0;
    for (int y = 0; y < whole.height(); ++y) {
        for (int x = 0; x < whole.width(); ++x) {
            const QColor a = whole.pixelColor(x, y);
            const QColor b = patched.pixelColor(x, y);
            worst = std::max({worst, std::abs(a.red() - b.red()), std::abs(a.green() - b.green()), std::abs(a.blue() - b.blue())});
        }
    }
    QVERIFY2(worst <= 8, qPrintable(QStringLiteral("a pixel %1 off").arg(worst)));
}

void TestCanvasView::rendererLeavesPagesOutOfViewAlone()
{
    // An edit on a page out of view (which has no buffer) is not rendered then, and not painted
    // into the empty buffer; the page is rendered whole, with the edit, when it comes into view.
    QTest::failOnWarning(QRegularExpression(QStringLiteral("QPainter")));
    QInkDoc::Document document;
    document.pages.push_back(document.pages.at(0));
    PageRenderer renderer(document);
    const PageRenderer::Settings settings{1.0, 1.0};
    renderer.requestPages(settings, 0, 0, 0, 0);
    QVERIFY(renderer.buffers().at(1).isNull());

    document.pages.edit(1).appendElement(strokeAt(100, 100));
    renderer.renderDirty(settings);
    QVERIFY(renderer.buffers().at(1).isNull());
    QVERIFY(document.pages[1].dirtyRect().isNull());

    renderer.requestPages(settings, 1, 1, 1, 1);
    QVERIFY(renderer.buffers().at(1).toImage().pixelColor(105, 102) != QColor(Qt::white));
}

// A page moved takes its drawn buffer with it.
void TestCanvasView::movedPageKeepsItsBuffer()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 2));
    canvas.draw({QPointF(100, 100), QPointF(300, 300)});
    canvas.widget->zoomTo(0.2); // all three pages in view, so all have buffers
    canvas.widget->updateAllPageBuffers(true);
    QVERIFY(!canvas.widget->pageBuffers().at(2).isNull());
    const QImage drawn = canvas.widget->pageBuffers().at(0).toImage();
    canvas.widget->movePage(0, 2);
    QCOMPARE(canvas.document().pages.at(2).elements().size(), size_t(1));
    QCOMPARE(canvas.widget->pageBuffers().at(2).toImage(), drawn);
    QCOMPARE(canvas.stack().undoText(), QStringLiteral("Move Page"));
}

void TestCanvasView::rulerStaysOnItsMovedPage()
{
    Canvas canvas{QString()};
    canvas.twoPages();
    canvas.stack().push(new AddPageCommand(&canvas.widget->editor(), 2));
    canvas.widget->setRulerShown(true);
    canvas.widget->setRulerPlace({1, QPointF(100, 200), 30.0});
    canvas.widget->movePage(1, 0); // its page moves
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    canvas.widget->movePage(2, 0); // another page moves before it
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(1));
    canvas.widget->movePage(0, 2); // a page before it moves after it
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    canvas.widget->movePage(1, 2); // pages after it change places
    QCOMPARE(canvas.widget->rulerPlace()->pageNum, size_t(0));
    QCOMPARE(canvas.widget->rulerPlace()->pagePos, QPointF(100, 200));
}

void TestCanvasView::pageTooLargeForItsPictureIsWrittenOn()
{
    // Its picture is coarser than the screen and shown stretched (F-059): what is written
    // and undone shows where it is, and the page is drawn once, not over and over.
    if (qEnvironmentVariableIsSet("QT_SCALE_FACTOR")) {
        QSKIP("a page of 256 MB: once is enough");
    }
    Canvas canvas((QString()));
    canvas.widget->editor().setPageSettings(0, QSizeF(14400, 1200), Qt::white, QInkDoc::PageBackground());
    canvas.widget->setMaxZoom(10.0);
    canvas.widget->zoomTo(3.0);
    canvas.area.horizontalScrollBar()->setValue(0); // the page's corner in view
    canvas.area.verticalScrollBar()->setValue(0);
    canvas.widget->setCurrentTool(Widget::Tool::PEN);
    canvas.widget->setPenColor(Qt::black);
    canvas.widget->setPenWidth(4.0);
    const PageRenderer &renderer = canvas.widget->pageRenderer();
    const auto settled = [&] {
        return renderer.current(0, {canvas.widget->zoom(), canvas.widget->devicePixelRatio()});
    };
    QTRY_VERIFY_WITH_TIMEOUT(settled(), 30000);
    const QPixmap &buffer = renderer.buffers().at(0);
    QVERIFY(qint64(buffer.width()) * buffer.height() <= PageRenderer::MaxPicturePixels);
    QVERIFY(renderer.pictureZoom(0) < 0.9 * canvas.widget->zoom());

    const auto inkAt = [&](QPoint at) {
        const QImage image = pictureOf(*canvas.widget, QRect(at - QPoint(10, 10), QSize(21, 21)));
        return image.pixelColor(image.width() / 2, image.height() / 2).lightness() < 100;
    };
    canvas.pen(QEvent::MouseButtonPress, QPointF(100, 300));
    canvas.pen(QEvent::MouseMove, QPointF(500, 300));
    QVERIFY(inkAt(QPoint(300, 300))); // while it is drawn
    QVERIFY(!inkAt(QPoint(300, 330)));
    // The small areas repainted around the pen fit what is beside them: no seams.
    const QRect large(250, 280, 100, 40);
    const QImage whole = pictureOf(*canvas.widget, large);
    for (int y = 290; y < 310; ++y) {
        const QImage small = pictureOf(*canvas.widget, QRect(290, y, 21, 5));
        QCOMPARE(small, whole.copy(QRect(QPoint(290, y) - large.topLeft(), QSize(21, 5))));
    }
    canvas.pen(QEvent::MouseButtonRelease, QPointF(500, 300));
    QVERIFY(inkAt(QPoint(300, 300)));

    canvas.widget->undo();
    QTRY_VERIFY_WITH_TIMEOUT(!inkAt(QPoint(300, 300)), 30000);
    canvas.widget->redo();
    QTRY_VERIFY_WITH_TIMEOUT(inkAt(QPoint(300, 300)), 30000);
    QTRY_VERIFY_WITH_TIMEOUT(settled(), 30000);
    QTRY_COMPARE_WITH_TIMEOUT(canvas.widget->drawQueue().unfinished(), 0, 30000);
    const int drawn = PageDrawQueue::drawnToTheEnd();
    canvas.widget->updateAllPageBuffers();
    QCOMPARE(canvas.widget->drawQueue().unfinished(), 0);
    QCOMPARE(PageDrawQueue::drawnToTheEnd(), drawn);

    // Come into view, with its paper alone, it can be written on at once.
    QInkDoc::Document document = canvas.document();
    PageRenderer coming(document);
    PageDrawQueue queue;
    coming.setQueue(&queue);
    const PageRenderer::Settings settings{canvas.widget->zoom(), canvas.widget->devicePixelRatio()};
    coming.requestPages(settings, 0, 0, 0, 0);
    QCOMPARE(coming.pictureZoom(0), 0.0);
    QCOMPARE(coming.bufferZoom(0), PageRenderer::pictureSettings(document.pages.at(0), settings).zoom);
}

QTEST_MAIN(TestCanvasView)

#include "tst_canvasview.moc"
