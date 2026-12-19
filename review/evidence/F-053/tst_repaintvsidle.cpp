// Review evidence for F-053, added by the verifier (v05).
// While a pen stroke or a shape is being drawn, what the window shows of the writing that was
// already there is compared with what the window showed before the gesture began (the idle
// picture). Only pixels the gesture itself does not touch are counted. The screen is read back
// from the offscreen platform's backing store (at a scale other than 1 that returns the top left
// 800 x 600 device pixels of the window).
// plainQt() is a control without any QInk code: a picture of dpr pixels a point painted by a
// plain QWidget in a QScrollArea, (1) whole with the paint event's clip cutting it, as QInk's idle
// branch does, (2) cut out, as QInk's State::DRAWING branch does, (3) whole, with its top left
// put on a whole device pixel of the window: the proposed fix.
//
// Links QInkApp:  qink_add_test(tst_repaintvsidle QInkApp)  plus cursors.qrc as tst_commands has.
// Run on the offscreen platform with QT_SCALE_FACTOR=1, 1.25, 1.5, 1.75; V05_SX=114 (the
// horizontal scroll of the control; 33 and 114 give different results).
#include "app/canvas/pagedrawqueue.h"
#include "app/canvas/widget.h"
#include "core/model/document.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QPainter>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QStandardPaths>
#include <QTabletEvent>
#include <QTest>

#include <cmath>

namespace
{
const QPointingDevice *stylus()
{
    static const QPointingDevice pen(QStringLiteral("test stylus"), 1001, QInputDevice::DeviceType::Stylus, QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure, 1, 3);
    return &pen;
}
struct Canvas {
    QScrollArea area;
    Widget *widget;
    Canvas()
    {
        area.resize(800, 600);
        widget = new Widget(&area);
        area.show();
    }
    void tablet(QEvent::Type type, QPointF pos, qreal pressure)
    {
        const Qt::MouseButtons buttons = type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : Qt::LeftButton;
        QTabletEvent event(type, stylus(), pos, widget->mapToGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(widget, &event);
    }
    QImage screen()
    {
        QCoreApplication::processEvents();
        return QGuiApplication::primaryScreen()->grabWindow(area.winId()).toImage().convertToFormat(QImage::Format_RGB32);
    }
};
int chanDiff(QRgb a, QRgb b)
{
    return std::max({std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)), std::abs(qBlue(a) - qBlue(b))});
}
QInkDoc::Document pageWithStrokes(int count)
{
    QInkDoc::Document document;
    document.pages.clear();
    document.pages.push_back(QInkDoc::Page());
    QInkDoc::Page &page = document.pages.edit(0);
    for (int s = 0; s < count; ++s) {
        QInkDoc::Stroke stroke;
        stroke.pattern = QInkDoc::solidLinePattern;
        stroke.penWidth = 0.42;
        stroke.color = Qt::darkBlue;
        const qreal x0 = 20 + (s % 40) * 13.7;
        const qreal y0 = 20 + (s / 40) * 9.3;
        for (int i = 0; i < 30; ++i) {
            stroke.points.append(QPointF(x0 + i * 0.4, y0 + 3 * std::sin(i * 0.5)));
            stroke.pressures.append(1.0);
        }
        page.appendElement(stroke.clone());
    }
    return document;
}

// A plain Qt widget that shows a picture of dpr pixels a point, whole (as QInk idle) or cut out (as QInk drawing).
class Plain : public QWidget
{
public:
    QPixmap picture;
    bool cutOut = false;
    bool snapped = false;
    int left = 0;
    explicit Plain(QWidget *parent) : QWidget(parent) {}
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        const qreal dpr = devicePixelRatio();
        const QRectF pageRect(left, 0, picture.width() / dpr, picture.height() / dpr);
        if (snapped) {
            // The picture's top left on a whole device pixel of the window.
            const QPointF origin = QPointF(mapTo(window(), QPoint(0, 0))) * dpr;
            const QPointF want(std::round(origin.x() + left * dpr), std::round(origin.y()));
            painter.translate((want - origin) / dpr);
            painter.drawPixmap(QRectF(0, 0, pageRect.width(), pageRect.height()), picture, QRectF(0, 0, picture.width(), picture.height()));
        } else if (cutOut) {
            const QRectF t = pageRect.intersected(event->rect());
            const QRectF s((t.left() - pageRect.left()) * dpr, (t.top() - pageRect.top()) * dpr, t.width() * dpr, t.height() * dpr);
            painter.drawPixmap(t, picture, s);
        } else {
            painter.translate(left, 0);
            painter.drawPixmap(QRectF(0, 0, pageRect.width(), pageRect.height()), picture, QRectF(0, 0, picture.width(), picture.height()));
        }
    }
};
}

class TestRepaintVsIdle : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
        PageDrawQueue::setThreaded(false);
    }

    void qink_data()
    {
        QTest::addColumn<qreal>("zoom");
        QTest::addColumn<int>("tool");
        QTest::addColumn<int>("per");
        QTest::newRow("pen zoom1.7") << 1.7 << int(Tool::PEN) << 1;
        QTest::newRow("pen zoom1.0") << 1.0 << int(Tool::PEN) << 1;
        QTest::newRow("pen zoom1.7, 3 moves a paint") << 1.7 << int(Tool::PEN) << 3;
        QTest::newRow("pen zoom1.0, 3 moves a paint") << 1.0 << int(Tool::PEN) << 3;
        QTest::newRow("highlighter zoom1.7") << 1.7 << int(Tool::HIGHLIGHTER) << 1;
        QTest::newRow("line zoom1.7") << 1.7 << int(Tool::LINE) << 1;
        QTest::newRow("rect zoom1.7") << 1.7 << int(Tool::RECT) << 1;
        QTest::newRow("ellipse zoom1.7") << 1.7 << int(Tool::ELLIPSE) << 1;
        QTest::newRow("ellipse zoom1.0") << 1.0 << int(Tool::ELLIPSE) << 1;
    }
    void qink()
    {
        QFETCH(qreal, zoom);
        QFETCH(int, tool);
        QFETCH(int, per);
        Canvas canvas;
        canvas.widget->setDocument(pageWithStrokes(600));
        canvas.widget->zoomTo(zoom);
        canvas.widget->setCurrentTool(Tool(tool));
        canvas.widget->setPenWidth(1.41);
        QTest::qWait(400);
        const QImage s0 = canvas.screen(); // idle, full
        QWidget *viewport = canvas.area.viewport();
        const QPointF centre = canvas.widget->mapFrom(viewport, viewport->rect().center());
        const QPointF amp = zoom > 1.5 ? QPointF(250, 180) : QPointF(180, 180);
        const auto at = [&](int i) {
            const qreal t = i * 0.05;
            return centre + QPointF(amp.x() * std::sin(1.3 * t), amp.y() * std::sin(0.9 * t + 0.5));
        };
        canvas.tablet(QEvent::TabletPress, at(0), 0.5);
        for (int i = 1; i <= 120; ++i) {
            canvas.tablet(QEvent::TabletMove, at(i), 0.5);
            if (i % per == 0) {
                QCoreApplication::processEvents();
            }
        }
        const QImage sSmall = canvas.screen();
        const int stateDown = int(canvas.widget->currentState());
        canvas.widget->update();
        const QImage sFullDrawing = canvas.screen();
        canvas.tablet(QEvent::TabletRelease, at(120), 0.0);
        canvas.widget->update();
        const QImage s1 = canvas.screen(); // idle, full, with the new stroke

        int shapeEdge = 0;
        for (int y = 1; y < s1.height() - 1; ++y) {
            for (int x = 1; x < s1.width() - 1; ++x) {
                shapeEdge += s0.pixel(x, y) != s1.pixel(x, y) && sSmall.pixel(x, y) != sFullDrawing.pixel(x, y);
            }
        }
        qInfo() << "  state while down" << stateDown << "; pixels of the new shape that differ, small repaints vs update() while down:" << shapeEdge;
        int reviewer = 0, fullDrawingVsIdle = 0, moved = 0, movedStrong = 0, movedFaint = 0, untouched = 0;
        int shiftHit[3][3] = {};
        for (int y = 1; y < s1.height() - 1; ++y) {
            for (int x = 1; x < s1.width() - 1; ++x) {
                reviewer += sSmall.pixel(x, y) != sFullDrawing.pixel(x, y);
                if (s0.pixel(x, y) != s1.pixel(x, y)) {
                    continue; // the new stroke's own pixels: left out
                }
                ++untouched;
                fullDrawingVsIdle += sFullDrawing.pixel(x, y) != s1.pixel(x, y);
                if (sSmall.pixel(x, y) != s1.pixel(x, y)) {
                    ++moved;
                    const int d = chanDiff(sSmall.pixel(x, y), s1.pixel(x, y));
                    movedStrong += d >= 96;
                    movedFaint += d < 32;
                    for (int dy = -1; dy <= 1; ++dy) {
                        for (int dx = -1; dx <= 1; ++dx) {
                            shiftHit[dy + 1][dx + 1] += sSmall.pixel(x, y) == s1.pixel(x + dx, y + dy);
                        }
                    }
                }
            }
        }
        qInfo() << "dpr" << canvas.area.devicePixelRatioF() << "zoom" << zoom << "scroll" << canvas.area.horizontalScrollBar()->value() << canvas.area.verticalScrollBar()->value()
                << "window px" << s1.width() * s1.height();
        qInfo() << "  reviewer's count (small repaints vs update() with pen down):" << reviewer;
        qInfo() << "  pixels the new stroke did not touch:" << untouched << "; of these differ: update() with pen down vs idle:" << fullDrawingVsIdle
                << "; small repaints vs idle:" << moved << "(strong >=96:" << movedStrong << ", faint <32:" << movedFaint << ")";
        for (int dy = -1; dy <= 1 && qEnvironmentVariableIsSet("V05_SHIFTS"); ++dy) {
            qInfo() << "  moved pixels equal to idle picture shifted by dy" << dy << ": dx-1" << shiftHit[dy + 1][0] << "dx0" << shiftHit[dy + 1][1] << "dx+1" << shiftHit[dy + 1][2];
        }
        // At scale 1 and 2 the only differences are faint ones (below 32) beside the new stroke.
        QCOMPARE(movedStrong, 0);
        const QString save = qEnvironmentVariable("V05_SAVE");
        if (!save.isEmpty()) {
            const QPoint c = (viewport->rect().center() * canvas.area.devicePixelRatioF());
            const QRect crop(c.x() + int(at(60).x() - centre.x()) - 60, c.y() + int(at(60).y() - centre.y()) - 45, 120, 90);
            sSmall.copy(crop).scaled(crop.size() * 6).save(save + QStringLiteral("-small.png"));
            s1.copy(crop).scaled(crop.size() * 6).save(save + QStringLiteral("-idle.png"));
        }
    }

    // Plain Qt: is a whole picture painted through small clips the same as painted at once? And a cut-out copy?
    void plainQt_data()
    {
        QTest::addColumn<bool>("cutOut");
        QTest::addColumn<int>("rectsPerEvent");
        QTest::newRow("whole picture, clip cuts") << false << 1;
        QTest::newRow("cut-out source rect") << true << 1;
        QTest::newRow("whole picture, clip cuts, 2 rects an event") << false << 2;
        QTest::newRow("whole picture, clip cuts, 3 rects an event") << false << 3;
        QTest::newRow("snapped to device pixels, 1 rect an event") << false << -1;
        QTest::newRow("snapped to device pixels, 3 rects an event") << false << -3;
    }
    void plainQt()
    {
        QFETCH(bool, cutOut);
        QFETCH(int, rectsPerEvent);
        const bool snapped = rectsPerEvent < 0;
        rectsPerEvent = std::abs(rectsPerEvent);
        QScrollArea area;
        area.resize(800, 600);
        auto *plain = new Plain(nullptr);
        const qreal dpr = area.devicePixelRatioF();
        QImage image(int(std::ceil(1011 * dpr)), int(std::ceil(1431 * dpr)), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if ((x % 7 == 0) || (y % 5 == 0)) {
                    image.setPixel(x, y, qRgb(0, 0, 120));
                }
            }
        }
        plain->picture = QPixmap::fromImage(image);
        plain->cutOut = false;
        plain->snapped = snapped;
        plain->resize(1011, 1431);
        area.setWidget(plain);
        area.show();
        area.verticalScrollBar()->setValue(87);
        area.horizontalScrollBar()->setValue(qEnvironmentVariableIntValue("V05_SX"));
        QTest::qWait(50);
        const auto grab = [&] {
            QCoreApplication::processEvents();
            return QGuiApplication::primaryScreen()->grabWindow(area.winId()).toImage().convertToFormat(QImage::Format_RGB32);
        };
        plain->update();
        const QImage wholeFull = grab();
        plain->cutOut = cutOut;
        for (int i = 0; i < 120; ++i) {
            const int x = 100 + (i * 37) % 500, y = 150 + (i * 23) % 300;
            plain->update(QRect(x, y, 41 + i % 5, 37 + i % 4));
            if (i % rectsPerEvent == rectsPerEvent - 1) {
                QCoreApplication::processEvents();
            }
        }
        const QImage small = grab();
        plain->update();
        const QImage full = grab();
        int smallVsWhole = 0, fullVsWhole = 0;
        for (int y = 0; y < small.height(); ++y) {
            for (int x = 0; x < small.width(); ++x) {
                smallVsWhole += small.pixel(x, y) != wholeFull.pixel(x, y);
                fullVsWhole += full.pixel(x, y) != wholeFull.pixel(x, y);
            }
        }
        qInfo() << "dpr" << dpr << "scroll" << area.horizontalScrollBar()->value() << area.verticalScrollBar()->value() << (cutOut ? "cut-out" : "whole") << ": small repaints vs whole picture painted at once:" << smallVsWhole
                << "; one update() of the view vs the same:" << fullVsWhole;
        if (snapped) {
            QCOMPARE(smallVsWhole, 0);
            QCOMPARE(fullVsWhole, 0);
        }
    }
};

QTEST_MAIN(TestRepaintVsIdle)
#include "tst_repaintvsidle.moc"
