// Added by the verifier of area 06: the same finding with the events a tablet sends (proximity, press,
// moves with pressure, release). Builds as the other test of this folder does.
// Review evidence (QInk 1.0 review, area 06 Tools). A Qt6::Test program: links QInkApp and QInkCore,
// runs on the offscreen platform. See README.md beside it.
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/editing/commands.h"
#include "core/formats/recovery.h"
#include "core/model/stroke.h"
#include "core/model/text.h"

#include <QApplication>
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

class EvidenceTap : public QObject
{
    Q_OBJECT
    static void proximity(QEvent::Type type)
    {
        QTabletEvent event(type, stylus(), QPointF(), QPointF(), 0, 0, 0, 0, 0, 0, Qt::NoModifier, Qt::NoButton, Qt::NoButton);
        QApplication::sendEvent(qApp, &event);
    }
    // A pen stroke as a tablet sends it: light at first, heavier, lighter, release at 0.
    static void penStroke(Canvas &c, const QList<QPointF> &path)
    {
        proximity(QEvent::TabletEnterProximity);
        c.tablet(QEvent::TabletPress, path.first(), 0.15);
        for (qsizetype i = 1; i < path.size(); ++i) {
            c.tablet(QEvent::TabletMove, path.at(i), i + 1 == path.size() ? 0.3 : 0.6);
        }
        c.tablet(QEvent::TabletRelease, path.last(), 0.0);
        proximity(QEvent::TabletLeaveProximity);
    }
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        static QTemporaryDir recovery;
        QInkDoc::Recovery::setDefaultFolder(recovery.path());
        PageDrawQueue::setThreaded(false);
    }

    // F-047 with a tap as a tablet sends it, at the pen widths the toolbar offers.
    void f047Tap_data()
    {
        QTest::addColumn<qreal>("width");
        QTest::addColumn<qreal>("zoom");
        for (qreal width : {0.85, 1.41, 2.26, 5.67}) {
            for (qreal zoom : {1.0, 2.0, 4.0}) {
                QTest::addRow("width %.2f zoom %.0f", width, zoom) << width << zoom;
            }
        }
    }
    void f047Tap()
    {
        QFETCH(qreal, width);
        QFETCH(qreal, zoom);
        Canvas c;
        c.widget->setCurrentTool(Widget::Tool::PEN);
        c.widget->setPenWidth(width);
        c.widget->zoomTo(zoom);
        const QImage blank = c.widget->pageBuffers().at(0).toImage();
        const QPointF pos(300, 300);
        proximity(QEvent::TabletEnterProximity);
        c.tablet(QEvent::TabletPress, pos, 0.15);
        c.tablet(QEvent::TabletMove, pos + QPointF(0.2, 0.1), 0.45);
        c.tablet(QEvent::TabletMove, pos + QPointF(0.2, 0.2), 0.6);
        c.tablet(QEvent::TabletMove, pos + QPointF(0.1, 0.2), 0.3);
        c.tablet(QEvent::TabletRelease, pos + QPointF(0.1, 0.2), 0.0);
        proximity(QEvent::TabletLeaveProximity);
        QCOMPARE(c.count(), size_t(1));
        const auto *s = dynamic_cast<const Stroke *>(c.page().elements().at(0).get());
        const QString dot = QStringLiteral("%1 point(s), pressure %2, box %3 wide, drawn %4 wide").arg(s->points.size()).arg(s->pressures.at(0))
                                .arg(s->boundingRect().width()).arg(s->penWidth);
        const QImage drawn = c.widget->pageBuffers().at(0).toImage();
        c.widget->undo();
        QCoreApplication::processEvents();
        const QImage after = c.widget->pageBuffers().at(0).toImage();
        int inked = 0, left = 0, darkest = 255;
        for (int y = 270; y < 330; ++y) {
            for (int x = 270; x < 330; ++x) {
                inked += drawn.pixel(x, y) != blank.pixel(x, y);
                if (after.pixel(x, y) != blank.pixel(x, y)) {
                    ++left;
                    darkest = qMin(darkest, qGray(after.pixel(x, y)));
                }
            }
        }
        qInfo().noquote() << dot << "; pixels inked" << inked << ", still inked after undo" << left << ", darkest grey left" << (left ? darkest : -1);
        QCOMPARE(left, 0);
    }
};

QTEST_MAIN(EvidenceTap)
#include "tst_f047_tap.moc"
