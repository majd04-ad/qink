// Review evidence (QInk 1.0 review, area 06 Tools). A Qt6::Test program: links QInkApp and QInkCore,
// runs on the offscreen platform. See README.md beside it.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QRandomGenerator>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTemporaryDir>
#include <QtTest>

using QInkDoc::Stroke;

namespace
{
const QPointingDevice *stylus()
{
    static const QPointingDevice pen(QStringLiteral("test stylus"), 1001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    return &pen;
}

// A Widget in a scroll area, as the project's tests set one up (tests/tst_commands.cpp, Canvas),
// with an empty one-page A4 document at zoom 1.
struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
        widget->setDocument(QInkDoc::Document());
        widget->zoomTo(1.0);
    }
    const QInkDoc::Page &page(size_t n = 0)
    {
        return widget->editor().document().pages[n];
    }
    QUndoStack &stack()
    {
        return widget->editor().undoStack();
    }
    void tablet(QEvent::Type type, QPointF pos, qreal pressure = 1.0)
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type, stylus(), pos, widget->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(widget, &event);
    }
    void mouseStroke(const QList<QPoint> &path)
    {
        QTest::mousePress(widget, Qt::LeftButton, {}, path.first());
        for (const QPoint &p : path) {
            QTest::mouseMove(widget, p);
        }
        QTest::mouseRelease(widget, Qt::LeftButton, {}, path.last());
    }
    size_t count(size_t n = 0)
    {
        return page(n).elements().size();
    }
};
}

class Evidence : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
        PageDrawQueue::setThreaded(false); // pages drawn at once, as tst_commands does
    }
    void lassoAroundAFullPage_data()
    {
        QTest::addColumn<int>("strokes");
        QTest::newRow("500 strokes") << 500;
        QTest::newRow("2000 strokes") << 2000;
        QTest::newRow("4000 strokes") << 4000;
    }
    // A page of handwriting-sized strokes (40 points each): a lasso round all of it, a drag, and
    // letting go. Lifting the pen must not stop the window, and a pen move of the drag must not
    // cost more the more ink is selected.
    void lassoAroundAFullPage()
    {
        QFETCH(int, strokes);
        Canvas c;
        QRandomGenerator random(7);
        for (int s = 0; s < strokes; ++s) {
            Stroke stroke;
            stroke.penWidth = 1.41;
            stroke.color = Qt::black;
            stroke.pattern = QInkDoc::solidLinePattern;
            QPointF p(40 + random.bounded(500.0), 40 + random.bounded(740.0));
            for (int i = 0; i < 40; ++i) {
                stroke.points.append(p);
                stroke.pressures.append(1.0);
                p += QPointF(random.bounded(3.0) - 1.0, random.bounded(3.0) - 1.5);
            }
            c.stack().push(new AddElementCommand(&c.widget->editor(), 0, stroke.clone()));
        }
        c.widget->updateAllPageBuffers(true);
        c.widget->zoomTo(0.6); // the whole page in view
        c.widget->setCurrentTool(Widget::Tool::SELECT);
        // A lasso round the page, 800 points: what a pen reports in three to six seconds.
        const QRectF page(QPointF(5, 5), QSizeF(585, 832) * 0.6);
        QList<QPointF> lasso;
        QPolygonF onPage;
        for (int i = 0; i < 800; ++i) {
            const qreal t = i / 800.0 * 4;
            const int side = int(t);
            const qreal f = t - side;
            lasso.append(side == 0 ? QPointF(page.left() + f * page.width(), page.top())
                             : side == 1 ? QPointF(page.right(), page.top() + f * page.height())
                             : side == 2 ? QPointF(page.right() - f * page.width(), page.bottom())
                                         : QPointF(page.left(), page.bottom() - f * page.height()));
            onPage.append(c.widget->pageLayout().toPage(lasso.last(), 0));
        }
        QElapsedTimer timer;
        // The search alone, as SelectTool::release and CreateSelectionCommand each run it.
        timer.start();
        const auto found = c.widget->editor().document().pages[0].getElements(onPage);
        const qint64 searchMs = timer.elapsed();
        QCOMPARE(int(found.size()), strokes);

        c.tablet(QEvent::TabletPress, lasso.first());
        timer.start();
        for (const QPointF &p : lasso) {
            c.tablet(QEvent::TabletMove, p);
        }
        const qreal lassoMoveMs = timer.nsecsElapsed() / 1e6 / lasso.size();
        timer.start();
        c.tablet(QEvent::TabletRelease, lasso.last(), 0.0);
        const qint64 penUpMs = timer.elapsed();
        QCOMPARE(c.widget->currentState(), Widget::State::SELECTED);
        QCOMPARE(int(c.widget->editor().selection().elements().size()), strokes);

        const QPointF grab = QPointF(page.center());
        c.tablet(QEvent::TabletPress, grab);
        timer.start();
        for (int i = 1; i <= 200; ++i) {
            c.tablet(QEvent::TabletMove, grab + QPointF(i * 0.2, i * 0.1));
        }
        const qreal dragMoveMs = timer.nsecsElapsed() / 1e6 / 200;
        c.tablet(QEvent::TabletRelease, grab + QPointF(40, 20), 0.0);
        timer.start();
        c.widget->letGoSelection();
        const qint64 letGoMs = timer.elapsed();
        QCOMPARE(int(c.widget->editor().document().pages[0].elements().size()), strokes);

        qInfo().noquote() << QStringLiteral("%1 strokes: one search of the page %2 ms; lasso pen move %3 ms; "
                                            "pen-up %4 ms; pen move of the drag %5 ms; letting go %6 ms")
                                 .arg(strokes).arg(searchMs).arg(lassoMoveMs, 0, 'f', 3).arg(penUpMs)
                                 .arg(dragMoveMs, 0, 'f', 3).arg(letGoMs);
        QVERIFY2(penUpMs <= 100, qPrintable(QStringLiteral("the window stood still for %1 ms when the pen was lifted").arg(penUpMs)));
        QVERIFY2(dragMoveMs <= 1.0, qPrintable(QStringLiteral("a pen move of the drag cost %1 ms").arg(dragMoveMs)));
    }
};

QTEST_MAIN(Evidence)
#include "tst_f063.moc"
