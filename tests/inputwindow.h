// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// The window the input tests work in: a real main window, so that its tools, quick menu and touch
// handling are wired as in the application, with pen, mouse and fingers to send it.

#ifndef INPUTWINDOW_H
#define INPUTWINDOW_H

#include "app/canvas/widget.h"
#include "app/ui/mainwindow.h"
#include "app/ui/quickmenu.h"
#include "canvasview.h"
#include "core/model/stroke.h"

#include <QApplication>
#include <QLabel>
#include <QMenu>
#include <QPaintEvent>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QScrollArea>
#include <QScrollBar>
#include <QStatusBar>
#include <QTabletEvent>
#include <QTest>
#include <QToolButton>
#include <QWheelEvent>

// A stylus of the given end: the pen tip or the eraser end.
inline const QPointingDevice *stylus(QPointingDevice::PointerType end)
{
    static const QPointingDevice pen(QStringLiteral("test stylus"),
                                     1001,
                                     QInputDevice::DeviceType::Stylus,
                                     QPointingDevice::PointerType::Pen,
                                     QInputDevice::Capability::Position | QInputDevice::Capability::Pressure,
                                     1,
                                     3);
    static const QPointingDevice eraser(QStringLiteral("test stylus eraser"),
                                        1002,
                                        QInputDevice::DeviceType::Stylus,
                                        QPointingDevice::PointerType::Eraser,
                                        QInputDevice::Capability::Position | QInputDevice::Capability::Pressure,
                                        1,
                                        3);
    return end == QPointingDevice::PointerType::Eraser ? &eraser : &pen;
}

// Records the parts of a widget that are painted.
class PaintRecorder : public QObject
{
public:
    explicit PaintRecorder(QWidget *widget)
    {
        widget->installEventFilter(this);
    }

    QRegion painted;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::Paint) {
            painted += static_cast<QPaintEvent *>(event)->region();
        }
        return QObject::eventFilter(watched, event);
    }
};

// Whether the canvas shows ink, not paper, at a canvas position.
inline bool showsInk(Widget *canvas, QPointF pos)
{
    const QImage image = pictureOf(*canvas, QRect(pos.toPoint() - QPoint(1, 1), QSize(3, 3)));
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y).lightness() < 128) {
                return true;
            }
        }
    }
    return false;
}

// A turn of the mouse wheel over the canvas at a canvas position, by notches (down is negative).
inline void wheel(Widget *canvas, QPointF pos, int notches, Qt::KeyboardModifiers modifiers)
{
    QWheelEvent event(onWidget(*canvas, pos), canvas->toGlobal(pos), QPoint(), QPoint(0, 120 * notches), Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
    QApplication::sendEvent(canvas, &event);
}

struct Window {
    MainWindow window;
    Widget *canvas;

    Window()
        : canvas(window.findChild<Widget *>())
    {
        window.resize(1000, 800);
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        canvas->zoomTo(1.0); // canvas positions are page 0's positions
        canvas->setCurrentTool(Widget::Tool::PEN);
    }

    QAbstractScrollArea *scrollArea()
    {
        return canvas->scrollArea();
    }

    // A document of blank pages in place of the window's one.
    void showPages(int count)
    {
        QInkDoc::Document document;
        document.pages.clear();
        for (int i = 0; i < count; ++i) {
            document.pages.push_back(QInkDoc::Page());
        }
        canvas->setDocument(document);
        canvas->zoomTo(1.0);
        QCoreApplication::processEvents();
    }

    // The page position in the middle of the view.
    QPointF middleOfView()
    {
        QWidget *viewport = scrollArea()->viewport();
        const QPointF canvasPos = canvas->fromView(viewport->rect().center());
        const QInkDoc::PageLayout layout = canvas->pageLayout();
        return layout.toPage(canvasPos, layout.pageAt(canvasPos.y()));
    }

    auto elements(size_t pageNum = 0)
    {
        return canvas->editor().document().pages.at(pageNum).elements();
    }

    const QInkDoc::Stroke *stroke(size_t index)
    {
        return dynamic_cast<const QInkDoc::Stroke *>(elements().at(index).get());
    }

    // Sends a tablet event of the given end at a canvas position.
    void tablet(QEvent::Type type,
                QPointF pos,
                qreal pressure = 1.0,
                QPointingDevice::PointerType end = QPointingDevice::PointerType::Pen,
                Qt::MouseButton button = Qt::LeftButton,
                Qt::MouseButtons held = Qt::NoButton) // other buttons down all along, such as a side button
    {
        const Qt::MouseButtons buttons = (type == QEvent::TabletRelease ? Qt::MouseButtons() : Qt::MouseButtons(button)) | held;
        const Qt::MouseButton changed = type == QEvent::TabletMove ? Qt::NoButton : button;
        QTabletEvent event(type, stylus(end), onWidget(*canvas, pos), canvas->toGlobal(pos), pressure, 0, 0, 0, 0, 0, Qt::NoModifier, changed, buttons);
        QApplication::sendEvent(canvas, &event);
    }

    // A pen (or eraser) stroke through canvas positions, each with its pressure.
    void tabletStroke(const QList<QPointF> &path, const QList<qreal> &pressures, QPointingDevice::PointerType end = QPointingDevice::PointerType::Pen)
    {
        tablet(QEvent::TabletPress, path.first(), pressures.first(), end);
        for (qsizetype i = 1; i < path.size(); ++i) {
            tablet(QEvent::TabletMove, path.at(i), pressures.at(i), end);
        }
        tablet(QEvent::TabletRelease, path.last(), 0.0, end);
    }

    void mouse(QEvent::Type type, QPointF pos, Qt::MouseButton button = Qt::LeftButton)
    {
        const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : button;
        const Qt::MouseButtons buttons = type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::MouseButtons(button);
        QMouseEvent event(type, onWidget(*canvas, pos), canvas->toGlobal(pos), changed, buttons, Qt::NoModifier);
        QApplication::sendEvent(canvas, &event);
    }

    void mouseStroke(const QList<QPointF> &path)
    {
        mouse(QEvent::MouseButtonPress, path.first());
        for (qsizetype i = 1; i < path.size(); ++i) {
            mouse(QEvent::MouseMove, path.at(i));
        }
        mouse(QEvent::MouseButtonRelease, path.last());
    }

    // The pen comes near the screen or leaves it, as the system tells the application.
    static void proximity(bool near)
    {
        QTabletEvent event(near ? QEvent::TabletEnterProximity : QEvent::TabletLeaveProximity,
                           stylus(QPointingDevice::PointerType::Pen),
                           QPointF(),
                           QPointF(),
                           0,
                           0,
                           0,
                           0,
                           0,
                           0,
                           Qt::NoModifier,
                           Qt::NoButton,
                           Qt::NoButton);
        QApplication::sendEvent(qApp, &event);
    }

    // The canvas's glides, the end of a zoom and taps keep to this clock, in milliseconds, which the
    // test moves on.
    qint64 now = 0;
    void useTestClock()
    {
        canvas->setClockForTests([this] {
            return now;
        });
    }

    // One finger lands in the viewport at from, moves by step every interval milliseconds count
    // times, and lifts where it is rest milliseconds after its last move.
    void fingerDrag(QPointingDevice *screen, QPoint from, QPoint step, int count, int interval = 10, int rest = 0)
    {
        QWidget *viewport = scrollArea()->viewport();
        QTest::touchEvent(viewport, screen).press(0, from, viewport);
        QPoint at = from;
        for (int i = 0; i < count; ++i) {
            now += interval;
            at += step;
            QTest::touchEvent(viewport, screen).move(0, at, viewport);
        }
        now += rest;
        QTest::touchEvent(viewport, screen).release(0, at, viewport);
    }

    // A quick flick of one finger upwards, 100 pixels in 50 ms (2000 pixels a second), which
    // glides 1000 pixels further.
    void flickUp(QPointingDevice *screen)
    {
        fingerDrag(screen, QPoint(300, 400), QPoint(0, -20), 5);
    }

    // Moves the test clock on by ms and waits for the glide to end there.
    void glideOn(qint64 ms = 3000)
    {
        now += ms;
        QTRY_VERIFY(!canvas->isGliding());
    }

    QScrollBar *verticalScrollBar()
    {
        return canvas->scrollArea()->verticalScrollBar();
    }

    // The window's action with this text, such as the toolbar's "Eraser".
    QAction *action(const QString &text)
    {
        for (QAction *action : window.findChildren<QAction *>()) {
            if (action->text() == text) {
                return action;
            }
        }
        return nullptr;
    }

    // The toolbar button that holds an action in its menu, such as the eraser button.
    QToolButton *menuButton(QAction *action)
    {
        for (QToolButton *button : window.findChildren<QToolButton *>()) {
            if (button->popupMode() == QToolButton::MenuButtonPopup && button->actions().contains(action)) {
                return button;
            }
        }
        return nullptr;
    }

    // The texts of those of these actions that are checked, such as the one tool the toolbar shows
    // as chosen.
    QString checked(const QStringList &texts)
    {
        QStringList checked;
        for (const QString &text : texts) {
            QAction *textAction = action(text);
            if (textAction && textAction->isChecked()) {
                checked.append(text);
            }
        }
        return checked.join(QStringLiteral(", "));
    }

    QString checkedTool()
    {
        return checked({"Pen",
                        "Highlighter",
                        "Line",
                        "Arrow",
                        "Double Arrow",
                        "Rectangle",
                        "Square",
                        "Ellipse",
                        "Circle",
                        "Triangle",
                        "Right Triangle",
                        "Polygon",
                        "Axes",
                        "Text",
                        "Eraser",
                        "Stroke Eraser",
                        "Select",
                        "Rectangular Select",
                        "Hand"});
    }

    // Whether the status bar shows this text in one of its labels.
    bool statusShows(const QString &text)
    {
        for (QLabel *label : window.statusBar()->findChildren<QLabel *>()) {
            if (label->text() == text) {
                return true;
            }
        }
        return false;
    }

    // Opens the quick menu with the pen's side button.
    QuickMenu *openQuickMenu()
    {
        tablet(QEvent::TabletPress, {300, 300}, 0.5, QPointingDevice::PointerType::Pen, Qt::RightButton);
        tablet(QEvent::TabletRelease, {300, 300}, 0.0, QPointingDevice::PointerType::Pen, Qt::RightButton);
        return window.findChild<QuickMenu *>();
    }
};

// The checked choice in Tools › Pen Buttons › the button's menu.
// A menu's actions, and those of its submenus.
inline QList<QAction *> allActions(QMenu *menu)
{
    QList<QAction *> actions;
    for (QAction *action : menu->actions()) {
        actions.append(action->menu() ? allActions(action->menu()) : QList<QAction *>{action});
    }
    return actions;
}

// The ruler shown at the middle of the view (595 × 71 pixels at the window's zoom of 1); its centre
// in the viewport.
inline QPoint showRuler(Window &w)
{
    w.canvas->setRulerShown(true);
    return w.canvas->toView(w.canvas->ruler().centre).toPoint();
}

inline QPlainTextEdit *shownEditor(Window &w)
{
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    return edit && edit->isVisible() ? edit : nullptr;
}

#endif // INPUTWINDOW_H
