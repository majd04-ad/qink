// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// Tests for the toolbars, menus, shortcuts, the status bar and the quick menu: that they choose
// what they say and show what is chosen.

#include "app/appsettings.h"
#include "app/canvas/realsize.h"
#include "app/canvas/widget.h"
#include "app/ui/dropdownbutton.h"
#include "app/ui/mainwindow.h"
#include "app/ui/quickmenu.h"
#include "app/ui/statustext.h"
#include "app/ui/windowactions.h"
#include "apptests.h"
#include "core/model/stroke.h"
#include "inputwindow.h"
#include "testaccess.h"

#include <QApplication>
#include <QFile>
#include <QHash>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QScrollBar>
#include <QSignalSpy>
#include <QStatusBar>
#include <QTest>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>
#include <cmath>
#include <memory>
#include <tuple>
#include <utility>

using QInkDoc::Stroke;
using Tool = Widget::Tool;

namespace
{

// Clicks the button at pos, and says whether that opened a menu. A menu waits for its choice
// before the click returns: a timer that runs while it waits closes it.
bool clickOpensMenu(QToolButton *button, QPoint pos)
{
    bool opened = false;
    QTimer::singleShot(0, button, [&opened] {
        if (auto menu = qobject_cast<QMenu *>(QApplication::activePopupWidget())) {
            opened = true;
            menu->close();
        }
    });
    QTest::mouseClick(button, Qt::LeftButton, {}, pos);
    QCoreApplication::processEvents(); // where no menu opened, the timer runs here
    return opened;
}

// Where a drop-down button's arrow and icon are: the arrow lies right of the icon in a
// horizontal toolbar, below it in a vertical one.
QPoint arrowOf(const QToolButton *button, Qt::Orientation orientation)
{
    const QRect r = button->rect();
    return orientation == Qt::Horizontal ? QPoint(r.right() - 2, r.center().y()) : QPoint(r.center().x(), r.bottom() - 2);
}

QPoint iconOf(const QToolButton *button, Qt::Orientation orientation)
{
    const QRect r = button->rect();
    return orientation == Qt::Horizontal ? QPoint(r.left() + r.height() / 2, r.center().y()) : QPoint(r.center().x(), r.top() + r.width() / 2);
}

// Moves the pointer over a widget, as the window system does, and gives a style's hover animation
// time to end.
void hoverOver(QWidget *widget, QPoint pos)
{
    QHoverEvent enter(QEvent::HoverEnter, pos, widget->mapToGlobal(pos), QPointF(-1, -1));
    QCoreApplication::sendEvent(widget, &enter);
    QHoverEvent move(QEvent::HoverMove, pos, widget->mapToGlobal(pos), pos);
    QCoreApplication::sendEvent(widget, &move);
    QTest::qWait(250);
}

// The part of a widget's picture in rect, in the widget's coordinates.
QImage part(QWidget *widget, QRect rect)
{
    const QImage image = widget->grab().toImage();
    const qreal scale = image.devicePixelRatio();
    return image.copy(QRectF(QRectF(rect).topLeft() * scale, QRectF(rect).size() * scale).toRect());
}

}

class TestToolbars : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase();
    void init();
    void toolActionsChooseTheTool();
    void penActionsSetThePen();
    void penActionsChangeTheSelection();
    void shortcutsWorkWithoutMenuBarAndToolBars();
    void menuButtonShowsWhileTheMenuBarDoesNot();
    void menuButtonOpensEveryMenu();
    void menuButtonIsAtTheEndOfTheTopRow_data();
    void menuButtonIsAtTheEndOfTheTopRow();
    void menuButtonGoesWithTheToolbars();
    void menuButtonIsNotInTheToolbarsMenu();
    void highlighterShortcutIsEight();
    void verticalToolBarsAreAsWideAsHorizontalOnesAreHigh();
    void dropDownButtonsOpenTheirListFromTheArrowOnly_data();
    void dropDownButtonsOpenTheirListFromTheArrowOnly();
    void patternButtonShowsAndAppliesTheLastPattern();
    void dropDownButtonLightsOnlyThePartUnderThePointer();
    void dropDownButtonIsUnlitAfterItsListCloses();
    void windowHoldsEveryShortcut();
    void manualListsEveryShortcut();
    void shapesButtonShowsTheShapeUsedLast();
    void keyTwoChoosesLineAtFirst();
    void toolsMenuHasTheShapesInASubmenu();
    void fillIsChosenOnceForAllShapesMenus();
    void fillChosenIsKept();
    void fillIsOneChoiceForEveryWindow();
    void editActionsFollowTheSelection();
    void statusBarFollowsTheCanvas();
    void statusBarPartsAreInOrder();
    void swatchShowsThePensColor();
    void windowShownAnewShowsTheHint();
    void textBeingTypedIsUnsaved();
    void statusBarFitsANarrowWindow_data();
    void statusBarFitsANarrowWindow();
    void statusBarStaysPutAsNumbersChange();
    void statusBarKeepsUp();
    void paperIsNamed_data();
    void paperIsNamed();
    void widthIsNamed();
    void toolDetailsShowWhatChangesTheDrawing_data();
    void toolDetailsShowWhatChangesTheDrawing();
    void quickMenuChoosesTools();
    void quickMenuSwitchesPressure();
    void quickMenuChoosesColors();
};

void TestToolbars::initTestCase()
{
    prepareAppTests();
}

void TestToolbars::init()
{
    settingsOfANewUser();
    AppSettings().remove(QStringLiteral("MainWindow")); // the toolbars where a new window has them
}

namespace
{

const QStringList colorTexts = {"black", "red", "green", "blue", "gray", "lightblue", "lightgreen", "magenta", "orange", "yellow", "white"};

const QStringList widthTexts = {"Very Fine", "Fine", "Medium", "Thick", "Very Thick"};

const QStringList patternTexts = {"solid line", "dash line", "dash dot line", "dot line"};

const QStringList cursorTexts = {"Pencil Cursor", "Dot Cursor"};

}

void TestToolbars::toolActionsChooseTheTool()
{
    // Each tool action chooses its tool and is then the only tool action checked. The eraser and
    // select buttons show the eraser and the select tool chosen last.
    Window w;
    const QList<std::pair<QString, Tool>> tools = {{"Pen", Tool::PEN},
                                                   {"Highlighter", Tool::HIGHLIGHTER},
                                                   {"Line", Tool::LINE},
                                                   {"Arrow", Tool::ARROW},
                                                   {"Double Arrow", Tool::DOUBLE_ARROW},
                                                   {"Rectangle", Tool::RECT},
                                                   {"Square", Tool::SQUARE},
                                                   {"Ellipse", Tool::ELLIPSE},
                                                   {"Circle", Tool::CIRCLE},
                                                   {"Triangle", Tool::TRIANGLE},
                                                   {"Right Triangle", Tool::RIGHT_TRIANGLE},
                                                   {"Polygon", Tool::POLYGON},
                                                   {"Axes", Tool::AXES},
                                                   {"Text", Tool::TEXT},
                                                   {"Eraser", Tool::ERASER},
                                                   {"Stroke Eraser", Tool::STROKE_ERASER},
                                                   {"Select", Tool::SELECT},
                                                   {"Rectangular Select", Tool::RECT_SELECT},
                                                   {"Hand", Tool::HAND}};
    for (const auto &[text, tool] : tools) {
        QAction *toolAction = w.action(text);
        QVERIFY2(toolAction, qPrintable(text));
        toolAction->trigger();
        QCOMPARE(w.canvas->currentTool(), tool);
        QCOMPARE(w.checkedTool(), text);
    }

    QAction *strokeEraser = w.action(QStringLiteral("Stroke Eraser"));
    QAction *select = w.action(QStringLiteral("Select"));
    QAction *rectSelect = w.action(QStringLiteral("Rectangular Select"));
    QCOMPARE(w.menuButton(strokeEraser)->defaultAction(), strokeEraser);
    QCOMPARE(w.menuButton(select)->defaultAction(), rectSelect);
    select->trigger();
    QCOMPARE(w.menuButton(select)->defaultAction(), select);
}

void TestToolbars::penActionsSetThePen()
{
    // The colour, pen width, line pattern and pen cursor actions each set the pen, and the action
    // for the pen's setting is the only one of its kind checked. A window starts with a black,
    // medium, solid pen.
    Window w;
    QCOMPARE(w.checked(colorTexts), QStringLiteral("black"));
    QCOMPARE(w.checked(widthTexts), QStringLiteral("Medium"));
    QCOMPARE(w.checked(patternTexts), QStringLiteral("solid line"));

    const QList<QColor> colors = {QInkDoc::black,
                                  QInkDoc::red,
                                  QInkDoc::green,
                                  QInkDoc::blue,
                                  QInkDoc::gray,
                                  QInkDoc::lightblue,
                                  QInkDoc::lightgreen,
                                  QInkDoc::magenta,
                                  QInkDoc::orange,
                                  QInkDoc::yellow,
                                  QInkDoc::white};
    for (qsizetype i = colors.size() - 1; i >= 0; --i) {
        QAction *colorAction = w.action(colorTexts.at(i));
        QVERIFY2(colorAction, qPrintable(colorTexts.at(i)));
        colorAction->trigger();
        QCOMPARE(w.canvas->penStyle().color, colors.at(i));
        QCOMPARE(w.checked(colorTexts), colorTexts.at(i));
    }

    const QList<qreal> widths = {0.42, 0.85, 1.41, 2.26, 5.67};
    for (qsizetype i = 0; i < widths.size(); ++i) {
        QAction *widthAction = w.action(widthTexts.at(i));
        QVERIFY2(widthAction, qPrintable(widthTexts.at(i)));
        widthAction->trigger();
        QCOMPARE(w.canvas->penStyle().width, widths.at(i));
        QCOMPARE(w.checked(widthTexts), widthTexts.at(i));
    }

    const QList<QVector<qreal>> patterns = {QInkDoc::solidLinePattern, QInkDoc::dashLinePattern, QInkDoc::dashDotLinePattern, QInkDoc::dotLinePattern};
    for (qsizetype i = patterns.size() - 1; i >= 0; --i) {
        QAction *patternAction = w.action(patternTexts.at(i));
        QVERIFY2(patternAction, qPrintable(patternTexts.at(i)));
        patternAction->trigger();
        QCOMPARE(w.canvas->penStyle().pattern, patterns.at(i));
        QCOMPARE(w.checked(patternTexts), patternTexts.at(i));
    }

    // The pen cursor is the cursor of the pen tool in use: the dot is larger than the pencil.
    w.action(QStringLiteral("Dot Cursor"))->trigger();
    QCOMPARE(w.canvas->penCursor(), Widget::Cursor::DOT);
    QCOMPARE(w.checked(cursorTexts), QStringLiteral("Dot Cursor"));
    QCOMPARE(w.canvas->cursor().pixmap().size(), QSize(48, 48));
    w.action(QStringLiteral("Pencil Cursor"))->trigger();
    QCOMPARE(w.canvas->penCursor(), Widget::Cursor::PENCIL);
    QCOMPARE(w.checked(cursorTexts), QStringLiteral("Pencil Cursor"));
    QCOMPARE(w.canvas->cursor().pixmap().size(), QSize(40, 40));
}

void TestToolbars::penActionsChangeTheSelection()
{
    // With a selection, choosing a colour, width or pattern changes the selection as well, each as
    // one undo step.
    Window w;
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    w.canvas->selectAll();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    const int depth = w.canvas->editor().undoStack().count();

    w.action(QStringLiteral("red"))->trigger();
    w.action(QStringLiteral("Thick"))->trigger();
    w.action(QStringLiteral("dash line"))->trigger();
    QCOMPARE(w.canvas->editor().undoStack().count(), depth + 3);

    w.canvas->letGoSelection();
    const Stroke *stroke = w.stroke(0);
    QVERIFY(stroke);
    QCOMPARE(stroke->color, QInkDoc::red);
    QCOMPARE(stroke->penWidth, 2.26);
    QCOMPARE(stroke->pattern, QInkDoc::dashLinePattern);
}

void TestToolbars::verticalToolBarsAreAsWideAsHorizontalOnesAreHigh()
{
    // As wide as high exactly where the style's toolbar buttons are square, as Breeze's are; Fusion
    // makes them a pixel wider than high, and its vertical toolbars a pixel wider too. Buttons with
    // a list do not make a toolbar thicker either way.
    Window w;
    for (QToolBar *bar : w.window.windowActions().toolBars()) {
        QCOMPARE(bar->orientation(), Qt::Horizontal);
        const int height = bar->height();
        const QSize plain = bar->widgetForAction(bar->actions().constFirst())->size();
        w.window.addToolBar(Qt::LeftToolBarArea, bar);
        QCOMPARE(bar->orientation(), Qt::Vertical);
        QTRY_COMPARE(bar->width(), height + plain.width() - plain.height());
        w.window.addToolBar(Qt::TopToolBarArea, bar);
    }
}

void TestToolbars::dropDownButtonsOpenTheirListFromTheArrowOnly_data()
{
    QTest::addColumn<Qt::ToolBarArea>("area");
    QTest::newRow("horizontal") << Qt::TopToolBarArea;
    QTest::newRow("vertical") << Qt::LeftToolBarArea;
}

void TestToolbars::dropDownButtonsOpenTheirListFromTheArrowOnly()
{
    // Add Page, the shapes, the erasers, the selections and the line patterns: the arrow opens the
    // list, the icon does what it shows.
    QFETCH(Qt::ToolBarArea, area);
    Window w;
    w.window.resize(2000, 1000); // room for every toolbar on one line, in any style
    QList<QToolButton *> dropDowns;
    for (QToolButton *button : w.window.findChildren<QToolButton *>()) {
        if (button->popupMode() == QToolButton::MenuButtonPopup) {
            dropDowns.append(button);
        }
    }
    QCOMPARE(dropDowns.size(), 5);
    for (QToolButton *button : dropDowns) {
        auto bar = qobject_cast<QToolBar *>(button->parentWidget());
        QVERIFY(bar);
        w.window.addToolBar(area, bar);
        QTRY_VERIFY(button->isVisible());
        QCoreApplication::processEvents();
        QVERIFY2(clickOpensMenu(button, arrowOf(button, bar->orientation())), qPrintable(button->objectName()));
        QVERIFY2(!clickOpensMenu(button, iconOf(button, bar->orientation())), qPrintable(button->objectName()));
        w.window.addToolBar(Qt::TopToolBarArea, bar);
    }
}

void TestToolbars::patternButtonShowsAndAppliesTheLastPattern()
{
    // Like the eraser and select buttons, the line pattern button shows the pattern chosen last,
    // and its icon chooses it.
    Window w;
    auto button = w.window.findChild<QToolButton *>(QStringLiteral("patternToolButton"));
    QVERIFY(button);
    QAction *dash = nullptr;
    for (QAction *action : w.window.findChildren<QAction *>()) {
        if (action->text() == QStringLiteral("dash line")) {
            dash = action;
        }
    }
    QVERIFY(dash);
    dash->trigger();
    QCOMPARE(button->icon().cacheKey(), dash->icon().cacheKey());
    QCOMPARE(button->toolTip(), dash->text());

    QSignalSpy chosen(dash, &QAction::triggered);
    QVERIFY(!clickOpensMenu(button, iconOf(button, Qt::Horizontal)));
    QCOMPARE(chosen.count(), 1);
    QVERIFY(clickOpensMenu(button, arrowOf(button, Qt::Horizontal)));
}

void TestToolbars::dropDownButtonLightsOnlyThePartUnderThePointer()
{
    Window w;
    auto button = w.window.findChild<DropDownButton *>(QStringLiteral("selectToolButton"));
    QVERIFY(button);
    const QImage icon = part(button, button->iconRect());
    const QImage arrow = part(button, button->arrowRect());
    hoverOver(button, arrowOf(button, Qt::Horizontal));
    QVERIFY(part(button, button->arrowRect()) != arrow);
    QCOMPARE(part(button, button->iconRect()), icon);
}

void TestToolbars::dropDownButtonIsUnlitAfterItsListCloses()
{
    // Its list takes the pointer: the button is not told when the pointer leaves it.
    Window w;
    auto button = w.window.findChild<DropDownButton *>(QStringLiteral("selectToolButton"));
    QVERIFY(button);
    const QImage unlit = part(button, button->rect());
    hoverOver(button, arrowOf(button, Qt::Horizontal));
    QVERIFY(clickOpensMenu(button, arrowOf(button, Qt::Horizontal)));
    // The test platform leaves the window inactive when a popup closes, which some styles show.
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));
    QTest::qWait(250);
    QCOMPARE(part(button, button->rect()), unlit);
}

void TestToolbars::menuButtonShowsWhileTheMenuBarDoesNot()
{
    // The button is there when the menu bar is not in the window: hidden, as Qt hides it for a
    // desktop that shows it elsewhere, or in full screen.
    Window w;
    auto button = w.window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    QVERIFY(button);
    QVERIFY(w.window.menuBar()->isVisible());
    QVERIFY(!button->isVisible());

    w.window.menuBar()->hide();
    QVERIFY(button->isVisible());
    w.window.menuBar()->show();
    QVERIFY(!button->isVisible());

    QAction *fullscreen = w.window.windowActions().quickMenuActions().fullscreen;
    fullscreen->trigger();
    QVERIFY(button->isVisible());
    fullscreen->trigger();
    QVERIFY(!button->isVisible());

    // A window hidden and shown again has its menu bar still, and one not shown yet will have it.
    w.window.hide();
    w.window.show();
    QVERIFY(!button->isVisible());
    const MainWindow notShown;
    QVERIFY(notShown.findChild<QToolBar *>(QStringLiteral("menuToolBar"))->isHidden());

    // Put at its place again, as when a layout was loaded, it shows as before.
    w.window.menuBar()->hide();
    w.window.windowActions().toolBarsRestored();
    QVERIFY(button->isVisible());
}

void TestToolbars::menuButtonOpensEveryMenu()
{
    // The menus of the menu bar, in its order, and a click anywhere on the button opens them.
    Window w;
    w.window.menuBar()->hide();
    auto button = w.window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    QVERIFY(button);
    QVERIFY(button->menu());
    QCOMPARE(button->menu()->actions(), w.window.menuBar()->actions());
    QCOMPARE(button->menu()->actions().size(), 6);
    QVERIFY(!button->icon().isNull());
    QTRY_VERIFY(button->width() > 0 && w.window.rect().contains(button->mapTo(&w.window, button->rect().center())));
    QVERIFY(clickOpensMenu(button, button->rect().center()));
}

void TestToolbars::menuButtonIsAtTheEndOfTheTopRow_data()
{
    QTest::addColumn<QString>("layout");
    QTest::addColumn<int>("width");
    for (const char *layout : {"new", "older", "kept", "one row", "tools first"}) {
        QTest::addRow("%s, wide", layout) << QString::fromLatin1(layout) << 1900;
        QTest::addRow("%s, narrow", layout) << QString::fromLatin1(layout) << 420;
    }
}

void TestToolbars::menuButtonIsAtTheEndOfTheTopRow()
{
    // At the window's right edge, in the top row, and in sight in a narrow window too. So also with
    // a layout kept from before: by a QInk that had no such button, by this one, and with the
    // toolbars moved.
    QFETCH(QString, layout);
    QFETCH(int, width);
    if (layout != QStringLiteral("new")) {
        Window w;
        auto tools = w.window.findChild<QToolBar *>(QStringLiteral("toolsToolBar"));
        if (layout == QStringLiteral("older")) {
            w.window.removeToolBar(w.window.findChild<QToolBar *>(QStringLiteral("menuToolBar")));
        } else if (layout == QStringLiteral("one row")) {
            w.window.removeToolBarBreak(tools);
        } else if (layout == QStringLiteral("tools first")) {
            auto file = w.window.findChild<QToolBar *>(QStringLiteral("fileToolBar"));
            w.window.insertToolBar(file, tools);
            w.window.insertToolBarBreak(file);
        }
        AppSettings().setValue(QStringLiteral("MainWindow/windowState"), w.window.saveState());
    }
    Window w;
    w.window.resize(width, 600);
    w.window.menuBar()->hide();
    auto button = w.window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    auto first = w.window.findChild<QToolBar *>(layout == QStringLiteral("tools first") ? QStringLiteral("toolsToolBar") : QStringLiteral("fileToolBar"));
    QVERIFY(button && first);
    const auto place = [&w](const QWidget *widget) {
        return QRect(widget->mapTo(&w.window, QPoint(0, 0)), widget->size());
    };
    QTRY_VERIFY2(place(button).right() > w.window.width() - 12 && place(button).right() < w.window.width(), qPrintable(QTest::toString(place(button))));
    QVERIFY(button->visibleRegion().boundingRect() == button->rect());
    QVERIFY2(std::abs(place(button).center().y() - place(first).center().y()) <= 2, qPrintable(QTest::toString(place(button))));
    // As large as the other buttons, and nobody drags it away.
    QCOMPARE(button->iconSize(), first->iconSize());
    auto own = w.window.findChild<QToolBar *>(QStringLiteral("menuToolBar"));
    QVERIFY(!own->isMovable());
    own->setIconSize(QSize(40, 40));
    QCOMPARE(button->iconSize(), QSize(40, 40));
}

void TestToolbars::menuButtonGoesWithTheToolbars()
{
    // Toolbar (T) hides the button with the toolbars, and brings it back; one toolbar hidden alone
    // leaves it. A window that opens with the toolbars hidden has no button either.
    Window w;
    w.window.menuBar()->hide();
    auto button = w.window.findChild<QToolButton *>(QStringLiteral("menuButton"));
    QVERIFY(button);
    QAction *toolbar = w.action(QStringLiteral("&Toolbar"));
    QVERIFY(toolbar);
    toolbar->trigger();
    QVERIFY(!button->isVisible());
    w.window.menuBar()->show();
    w.window.menuBar()->hide();
    QVERIFY(!button->isVisible());
    AppSettings().setValue(QStringLiteral("MainWindow/windowState"), w.window.saveState());
    toolbar->trigger();
    QVERIFY(button->isVisible());
    w.window.findChild<QToolBar *>(QStringLiteral("fileToolBar"))->hide();
    QVERIFY(button->isVisible());

    Window next;
    next.window.menuBar()->hide();
    QVERIFY(!next.window.findChild<QToolButton *>(QStringLiteral("menuButton"))->isVisible());
}

void TestToolbars::menuButtonIsNotInTheToolbarsMenu()
{
    // The menu that shows and hides single toolbars offers the four, not the button's.
    Window w;
    const std::unique_ptr<QMenu> menu(w.window.createPopupMenu());
    QVERIFY(menu);
    QStringList offered;
    for (const QAction *action : menu->actions()) {
        if (action->isVisible() && !action->isSeparator()) {
            offered.append(action->text());
        }
    }
    QVERIFY(offered.contains(QStringLiteral("File")));
    QVERIFY(!offered.contains(QStringLiteral("Menu")));
}

void TestToolbars::highlighterShortcutIsEight()
{
    Window w;
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));
    QTest::keyClick(&w.window, Qt::Key_8);
    QCOMPARE(w.canvas->currentTool(), Tool::HIGHLIGHTER);
    QCOMPARE(w.checkedTool(), QStringLiteral("Highlighter"));
}

void TestToolbars::shortcutsWorkWithoutMenuBarAndToolBars()
{
    // Every tool, colour and pen width shortcut works while the menu bar and the toolbars are
    // hidden, as in full screen.
    Window w;
    w.window.menuBar()->hide();
    for (QToolBar *toolBar : w.window.findChildren<QToolBar *>()) {
        toolBar->hide();
    }
    w.window.activateWindow();
    QVERIFY(QTest::qWaitForWindowActive(&w.window));

    const QStringList toolTexts = {"Pen",
                                   "Highlighter",
                                   "Last Shape",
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
                                   "Hand"};
    int shortcuts = 0;
    for (const QString &text : toolTexts + colorTexts + widthTexts) {
        QAction *textAction = w.action(text);
        QVERIFY2(textAction, qPrintable(text));
        if (textAction->shortcut().isEmpty()) {
            continue;
        }
        ++shortcuts;
        QSignalSpy triggered(textAction, &QAction::triggered);
        QTest::keySequence(&w.window, textAction->shortcut());
        QVERIFY2(triggered.size() == 1, qPrintable(text + QStringLiteral(" (") + textAction->shortcut().toString() + QLatin1Char(')')));
    }
    QCOMPARE(shortcuts, 19);
}

void TestToolbars::editActionsFollowTheSelection()
{
    // Cut, Copy, Delete, To the back and Rotate work on the selection, so they are enabled only
    // while there is one; Paste once something was copied.
    Window w;
    const QStringList selectionTexts = {"Cut", "&Copy", "Delete", "To the Back", "Rotate…"};
    const auto enabled = [&w](const QStringList &texts) {
        QStringList enabledTexts;
        for (const QString &text : texts) {
            if (w.action(text)->isEnabled()) {
                enabledTexts.append(text);
            }
        }
        return enabledTexts;
    };
    w.tabletStroke({{100, 100}, {200, 100}}, {1.0, 1.0});
    QCOMPARE(enabled(selectionTexts), QStringList());

    // A lasso around the stroke.
    w.action(QStringLiteral("Select"))->trigger();
    w.tabletStroke({{80, 80}, {220, 80}, {220, 120}, {80, 120}, {80, 80}}, {1.0, 1.0, 1.0, 1.0, 1.0});
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(enabled(selectionTexts), selectionTexts);

    w.action(QStringLiteral("&Copy"))->trigger();
    QVERIFY(w.action(QStringLiteral("&Paste"))->isEnabled());

    w.action(QStringLiteral("Delete"))->trigger();
    QCOMPARE(w.canvas->currentState(), Widget::State::IDLE);
    QCOMPARE(enabled(selectionTexts), QStringList());

    w.action(QStringLiteral("&Paste"))->trigger();
    QCOMPARE(w.canvas->currentState(), Widget::State::SELECTED);
    QCOMPARE(enabled(selectionTexts), selectionTexts);

    w.canvas->letGoSelection();
    QCOMPARE(enabled(selectionTexts), QStringList());
    w.canvas->selectAll();
    QCOMPARE(enabled(selectionTexts), selectionTexts);
    w.action(QStringLiteral("Cut"))->trigger();
    QCOMPARE(enabled(selectionTexts), QStringList());
    QVERIFY(w.action(QStringLiteral("&Paste"))->isEnabled());
}

void TestToolbars::statusBarFollowsTheCanvas()
{
    // The status bar shows the tool and what changes how it draws, the page in view, its paper
    // and the zoom, and whether the document is saved. It only shows: nothing in it can be used.
    Window w;
    const auto label = [&w](const char *name) {
        QLabel *found = w.window.statusBar()->findChild<QLabel *>(QLatin1String(name));
        return found ? found->text() : QStringLiteral("(no %1)").arg(QLatin1String(name));
    };
    const auto colorShown = [&w] {
        return !w.window.statusBar()->findChild<QLabel *>(QStringLiteral("colorStatus"))->isHidden();
    };
    QCOMPARE(label("toolStatus"), QStringLiteral("Pen"));
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Medium · Pressure"));
    QVERIFY(colorShown());
    // A tool a pen button lends while it is held is not shown: the bar would flicker.
    TestAccess::gestures(w.canvas).lendTool(Tool::ERASER);
    QCOMPARE(label("toolStatus"), QStringLiteral("Pen"));
    QVERIFY(colorShown());
    TestAccess::gestures(w.canvas).stopLendingTool();
    QCOMPARE(label("toolStatus"), QStringLiteral("Pen"));
    w.action(QStringLiteral("Thick"))->trigger();
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Thick · Pressure"));
    w.action(QStringLiteral("Pressure"))->trigger();
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Thick · No Pressure"));
    w.action(QStringLiteral("Pressure"))->trigger();
    w.action(QStringLiteral("Ellipse"))->trigger();
    w.action(QStringLiteral("Light Fill"))->trigger();
    QCOMPARE(label("toolStatus"), QStringLiteral("Ellipse"));
    QCOMPARE(label("toolDetailStatus"), QStringLiteral("Thick · Light Fill"));
    w.action(QStringLiteral("No Fill"))->trigger();
    AppSettings().remove(QStringLiteral("shapeFill"));
    w.action(QStringLiteral("Stroke Eraser"))->trigger();
    QCOMPARE(label("toolStatus"), QStringLiteral("Stroke Eraser"));
    QCOMPARE(label("toolDetailStatus"), QString());
    QVERIFY(!colorShown());

    // Moving the lasso changes only the hint at the left, so the window updates nothing else.
    w.action(QStringLiteral("Select"))->trigger();
    w.tablet(QEvent::TabletPress, {80, 80});
    QSignalSpy tool(w.canvas, &Widget::toolChanged);
    QSignalSpy pen(w.canvas, &Widget::penChanged);
    QSignalSpy state(w.canvas, &Widget::stateChanged);
    QSignalSpy statusText(w.canvas, &Widget::statusTextChanged);
    w.tablet(QEvent::TabletMove, {220, 80});
    w.tablet(QEvent::TabletMove, {220, 120});
    QCOMPARE(tool.size() + pen.size() + state.size(), 0);
    QCOMPARE(statusText.size(), 2);
    QVERIFY(w.statusShows(QStringLiteral("selecting all contained strokes")) || w.statusShows(QStringLiteral("selecting all intersecting strokes")));
    w.tablet(QEvent::TabletRelease, {220, 120}, 0.0);
    QVERIFY(!w.statusShows(QStringLiteral("selecting all contained strokes")) && !w.statusShows(QStringLiteral("selecting all intersecting strokes")));

    const QString paper = StatusText::paperName(QSizeF(w.canvas->editor().document().pages.at(0).width(), w.canvas->editor().document().pages.at(0).height()));
    const auto page = [&](int number, int pages) {
        return QStringLiteral("Page %1 / %2 · %3 · %4%")
            .arg(number)
            .arg(pages)
            .arg(paper)
            .arg(qRound(w.canvas->zoom() / RealSize::zoomFor(w.window.screen()) * 100));
    };
    // An untitled document with nothing to keep is new; saved ones say Saved (tst_windows).
    QCOMPARE(label("pageStatus"), page(1, 1));
    QCOMPARE(label("savedStatus"), QStringLiteral("New"));
    w.action(QStringLiteral("Add Page"))->trigger();
    QCOMPARE(label("pageStatus"), page(1, 2));
    QCOMPARE(label("savedStatus"), QStringLiteral("Unsaved"));
    w.canvas->undo();
    QCOMPARE(label("pageStatus"), page(1, 1));
    QCOMPARE(label("savedStatus"), QStringLiteral("New"));
    // The zoom is of the paper's real size.
    w.canvas->zoomTo(2.0 * RealSize::zoomFor(w.window.screen()));
    QTRY_COMPARE(label("pageStatus"), page(1, 1));
    QVERIFY(label("pageStatus").endsWith(QStringLiteral(" · 200%")));
}

void TestToolbars::statusBarPartsAreInOrder()
{
    // Left to right: the hint; the tool, its colour and its details; the page; whether it is saved.
    Window w;
    w.window.resize(1000, 800);
    TestAccess::setStatusText(w.canvas, QStringLiteral("hint"));
    QStatusBar *bar = w.window.statusBar();
    // Shown as if copies failed: the sign is hidden otherwise.
    bar->findChild<QLabel *>(QStringLiteral("copyStatus"))->show();
    QCoreApplication::processEvents();
    bar->layout()->activate();
    int right = -1;
    for (const char *name : {"hintStatus", "toolStatus", "colorStatus", "toolDetailStatus", "pageStatus", "copyStatus", "savedStatus"}) {
        const auto *part = bar->findChild<QLabel *>(QLatin1String(name));
        QVERIFY2(part && part->isVisible() && part->x() > right, name);
        right = part->geometry().right();
    }
    // The hint, the tool, the page and the rest stand further apart than the tool's own parts.
    const auto between = [bar](const char *left, const char *next) {
        return bar->findChild<QLabel *>(QLatin1String(next))->x() - bar->findChild<QLabel *>(QLatin1String(left))->geometry().right();
    };
    const int close = between("toolStatus", "colorStatus");
    QVERIFY(between("hintStatus", "toolStatus") >= close + 10);
    QVERIFY(between("toolDetailStatus", "pageStatus") >= close + 10);
    QVERIFY(between("pageStatus", "copyStatus") >= close + 10);
}

void TestToolbars::swatchShowsThePensColor()
{
    Window w;
    const auto *swatch = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("colorStatus"));
    for (const QColor color : {QColor(Qt::red), QColor(Qt::blue)}) {
        w.window.setPenColor(color);
        QCOMPARE(swatch->pixmap().toImage().pixelColor(8, 8), color);
    }
}

void TestToolbars::windowShownAnewShowsTheHint()
{
    // Also a hint the canvas set while the window did not hear of it.
    Window w;
    {
        const QSignalBlocker unheard(w.canvas);
        TestAccess::setStatusText(w.canvas, QStringLiteral("hint"));
    }
    w.window.updateGUI();
    QCOMPARE(w.window.statusBar()->findChild<QLabel *>(QStringLiteral("hintStatus"))->text(), QStringLiteral("hint"));
}

void TestToolbars::textBeingTypedIsUnsaved()
{
    // Text being typed is not in the document until the editor closes, but it is work to keep.
    Window w;
    const auto saved = [&w] {
        return w.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"))->text();
    };
    w.action(QStringLiteral("Text"))->trigger();
    w.tablet(QEvent::TabletPress, {200, 200});
    w.tablet(QEvent::TabletRelease, {200, 200}, 0.0);
    auto edit = w.canvas->findChild<QPlainTextEdit *>();
    QVERIFY(edit && edit->isVisible());
    QCOMPARE(saved(), QStringLiteral("New")); // an empty editor holds nothing yet
    edit->insertPlainText(QStringLiteral("Hello"));
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
    w.action(QStringLiteral("Pen"))->trigger(); // closes the editor: the text goes on the page
    QVERIFY(!edit->isVisible());
    QCOMPARE(saved(), QStringLiteral("Unsaved"));
    w.canvas->undo();
    QCOMPARE(saved(), QStringLiteral("New"));
}

void TestToolbars::statusBarFitsANarrowWindow_data()
{
    QTest::addColumn<qreal>("fontScale");
    QTest::newRow("font") << 1.0;
    QTest::newRow("larger font") << 1.4;
}

void TestToolbars::statusBarFitsANarrowWindow()
{
    // In a narrow window the hint keeps its words; the other parts give way, cut short with "…".
    QFETCH(qreal, fontScale);
    const QFont font = QApplication::font();
    const auto restoreFont = qScopeGuard([font] {
        QApplication::setFont(font);
    });
    QFont larger = font;
    larger.setPointSizeF(font.pointSizeF() * fontScale);
    QApplication::setFont(larger);
    Window w;
    w.action(QStringLiteral("Right Triangle"))->trigger();
    w.action(QStringLiteral("Very Thick"))->trigger();
    w.action(QStringLiteral("dash dot line"))->trigger();
    w.action(QStringLiteral("Solid Fill"))->trigger();
    AppSettings().remove(QStringLiteral("shapeFill"));
    TestAccess::setStatusText(w.canvas, QStringLiteral("selecting all intersecting strokes"));
    QCoreApplication::processEvents();
    QStatusBar *bar = w.window.statusBar();
    auto hint = bar->findChild<QLabel *>(QStringLiteral("hintStatus"));
    QVERIFY(hint);
    // Narrow for any font: only a little more than every part needs at its narrowest.
    w.window.resize(bar->minimumSizeHint().width() + 40, 600);
    QCoreApplication::processEvents();
    auto details = bar->findChild<QLabel *>(QStringLiteral("toolDetailStatus"));
    QVERIFY(details->width() < details->sizeHint().width());
    QVERIFY2(hint->width() >= hint->fontMetrics().horizontalAdvance(hint->text()), qPrintable(QString::number(hint->width())));
    QVERIFY(bar->width() <= w.window.width());
    for (QLabel *label : bar->findChildren<QLabel *>()) {
        if (label->isVisible()) {
            QVERIFY2(bar->rect().contains(label->geometry()), qPrintable(label->objectName()));
        }
    }
}

void TestToolbars::statusBarStaysPutAsNumbersChange()
{
    // The page part keeps the widest it has been, and the saved part is as wide as its longest
    // word: the parts left of them do not move as the zoom or the page number grows or shrinks.
    Window w;
    w.window.resize(1400, 800);
    auto page = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("pageStatus"));
    auto saved = w.window.statusBar()->findChild<QLabel *>(QStringLiteral("savedStatus"));
    const qreal realSize = RealSize::zoomFor(w.window.screen());
    w.canvas->zoomTo(Widget::MaxZoom);
    QTRY_VERIFY(page->text().endsWith(QStringLiteral(" %1%").arg(qRound(Widget::MaxZoom / realSize * 100))));
    QCoreApplication::processEvents();
    const int wide = page->width();
    w.canvas->zoomTo(0.5 * realSize);
    QTRY_VERIFY(page->text().endsWith(QStringLiteral(" 50%")));
    QCoreApplication::processEvents();
    QCOMPARE(page->width(), wide);

    const int savedWidth = saved->width();
    w.action(QStringLiteral("Add Page"))->trigger();
    QCOMPARE(saved->text(), QStringLiteral("Unsaved"));
    QCoreApplication::processEvents();
    QCOMPARE(saved->width(), savedWidth);
}

void TestToolbars::statusBarKeepsUp()
{
    Window w;
    QStatusBar *bar = w.window.statusBar();
    auto page = bar->findChild<QLabel *>(QStringLiteral("pageStatus"));
    auto color = bar->findChild<QLabel *>(QStringLiteral("colorStatus"));

    // A pen button lending a tool and giving it back changes nothing shown: the swatch is not
    // made again.
    const qint64 swatch = color->pixmap().cacheKey();
    TestAccess::gestures(w.canvas).lendTool(Tool::ERASER);
    TestAccess::gestures(w.canvas).stopLendingTool();
    QCOMPARE(color->pixmap().cacheKey(), swatch);

    // Each zoom step shows at once, before the pages are drawn sharp; also where the page fits in
    // the view, and the step moves no scroll bar.
    w.window.resize(1000, 1000);
    const qreal realSize = RealSize::zoomFor(w.window.screen());
    w.canvas->zoomTo(0.2 * realSize);
    QTRY_VERIFY(page->text().endsWith(QStringLiteral(" 20%")));
    QCOMPARE(w.canvas->scrollArea()->verticalScrollBar()->maximum(), 0);
    const int before = qRound(w.canvas->zoom() / realSize * 100);
    w.canvas->zoomIn();
    const int after = qRound(w.canvas->zoom() / realSize * 100);
    QVERIFY(after != before);
    QVERIFY2(page->text().endsWith(QStringLiteral(" %1%").arg(after)), qPrintable(page->text()));

    // The page in view is the one in the middle of the view: a taller window can show another.
    w.action(QStringLiteral("Add Page"))->trigger();
    w.canvas->zoomTo(0.25);
    w.window.resize(1000, 400);
    QTRY_VERIFY(w.canvas->scrollArea()->verticalScrollBar()->maximum() > 0);
    w.canvas->scrollArea()->verticalScrollBar()->setValue(0);
    QTRY_VERIFY2(page->text().startsWith(QStringLiteral("Page 1 / 2")), qPrintable(page->text()));
    w.window.resize(1000, 1100);
    QTRY_VERIFY2(page->text().startsWith(QStringLiteral("Page 2 / 2")), qPrintable(page->text()));
}

void TestToolbars::paperIsNamed_data()
{
    QTest::addColumn<QSizeF>("points");
    QTest::addColumn<QString>("name");
    QTest::newRow("A4") << QSizeF(595.276, 841.89) << QStringLiteral("A4");
    QTest::newRow("A4 lying") << QSizeF(841.89, 595.276) << QStringLiteral("A4");
    QTest::newRow("A4 rounded") << QSizeF(595, 842) << QStringLiteral("A4");
    QTest::newRow("A5") << QSizeF(419.528, 595.276) << QStringLiteral("A5");
    QTest::newRow("Letter") << QSizeF(612, 792) << QStringLiteral("Letter");
    QTest::newRow("other") << QSizeF(283.465, 141.732) << QStringLiteral("100 × 50 mm");
}

void TestToolbars::paperIsNamed()
{
    QFETCH(QSizeF, points);
    QFETCH(QString, name);
    QCOMPARE(StatusText::paperName(points), name);
}

void TestToolbars::widthIsNamed()
{
    QCOMPARE(StatusText::widthName(0.42), QStringLiteral("Very Fine"));
    QCOMPARE(StatusText::widthName(1.41), QStringLiteral("Medium"));
    QCOMPARE(StatusText::widthName(5.67), QStringLiteral("Very Thick"));
    QCOMPARE(StatusText::widthName(3.0), QStringLiteral("3 pt"));
}

void TestToolbars::toolDetailsShowWhatChangesTheDrawing_data()
{
    QTest::addColumn<Tool>("tool");
    QTest::addColumn<QVector<qreal>>("pattern");
    QTest::addColumn<int>("fill");
    QTest::addColumn<bool>("pressure");
    QTest::addColumn<QString>("details");
    QTest::addColumn<bool>("colored");

    const QVector<qreal> solid = QInkDoc::solidLinePattern;
    const QVector<qreal> dashed = QInkDoc::dashLinePattern;
    QTest::newRow("pen") << Tool::PEN << solid << -1 << true << QStringLiteral("Medium · Pressure") << true;
    QTest::newRow("pen, dashed, no pressure") << Tool::PEN << dashed << -1 << false << QStringLiteral("Medium · dash line · No Pressure") << true;
    QTest::newRow("highlighter") << Tool::HIGHLIGHTER << dashed << -1 << true << QStringLiteral("Medium") << true;
    QTest::newRow("rectangle") << Tool::RECT << solid << -1 << true << QStringLiteral("Medium") << true;
    QTest::newRow("rectangle, filled") << Tool::RECT << dashed << 128 << true << QStringLiteral("Medium · dash line · Light Fill") << true;
    QTest::newRow("line, fill chosen") << Tool::LINE << solid << 255 << true << QStringLiteral("Medium") /* a line has no inside */ << true;
    QTest::newRow("polygon, filled") << Tool::POLYGON << solid << 255 << true << QStringLiteral("Medium · Solid Fill") << true;
    QTest::newRow("text") << Tool::TEXT << solid << -1 << true << QStringLiteral("Sans Serif 14 pt") << true;
    QTest::newRow("eraser") << Tool::ERASER << solid << -1 << true << QString() << false;
    QTest::newRow("stroke eraser") << Tool::STROKE_ERASER << solid << -1 << true << QString() << false;
    QTest::newRow("select") << Tool::SELECT << solid << -1 << true << QString() << false;
    QTest::newRow("rectangular select") << Tool::RECT_SELECT << solid << -1 << true << QString() << false;
    QTest::newRow("hand") << Tool::HAND << solid << -1 << true << QString() << false;
}

void TestToolbars::toolDetailsShowWhatChangesTheDrawing()
{
    // The tool's name is shown beside them, from its menu entry: a shape's is the shape's.
    QFETCH(Tool, tool);
    QFETCH(QVector<qreal>, pattern);
    QFETCH(int, fill);
    QFETCH(bool, pressure);
    QFETCH(QString, details);
    QFETCH(bool, colored);
    PenStyle pen;
    pen.color = Qt::red;
    pen.width = 1.41;
    pen.pattern = pattern;
    pen.fill = fill;
    pen.font = QFont(QStringLiteral("Sans Serif"), 14);
    QCOMPARE(StatusText::toolDetails(tool, pen, pressure), details);
    QCOMPARE(StatusText::usesColor(tool), colored);
}

void TestToolbars::windowHoldsEveryShortcut()
{
    // A shortcut works while the menu bar and the toolbars are hidden if the window holds its
    // action, as the test above shows for the tools, colours and pen widths. Every action with a
    // shortcut is held by the window.
    Window w;
    QStringList notHeld;
    for (QAction *action : w.window.findChildren<QAction *>()) {
        if (!action->shortcut().isEmpty() && !w.window.actions().contains(action)) {
            notHeld.append(action->text() + QStringLiteral(" (") + action->shortcut().toString() + QLatin1Char(')'));
        }
    }
    QCOMPARE(notHeld, QStringList());
    // Every key the system has for it, as Ctrl+W beside Ctrl+F4 on Windows.
    QAction *close = w.action(QStringLiteral("Close Tab"));
    QCOMPARE(close->shortcuts(), QKeySequence::keyBindings(QKeySequence::Close));
}

// The manual says its tables list every shortcut, so they do, under the names the menus show.
void TestToolbars::manualListsEveryShortcut()
{
    QFile manual(QStringLiteral(QINK_TEST_DATA_DIR "/../../docs/QInkDoc.md"));
    QVERIFY(manual.open(QIODevice::ReadOnly | QIODevice::Text));
    const QString text = QString::fromUtf8(manual.readAll());
    const QString tables = text.mid(text.indexOf(QStringLiteral("\n## Keyboard shortcuts")));
    QHash<QString, QString> names; // by shortcut
    const QRegularExpression row(QStringLiteral("^\\| ([^|]+) \\| (<kbd>.*) \\|$"), QRegularExpression::MultilineOption);
    const QRegularExpression keys(QStringLiteral("<kbd>[^<]+</kbd>(?:\\+<kbd>[^<]+</kbd>)*"));
    QStringList notOnWindows;
    for (const QRegularExpressionMatch &found : row.globalMatch(tables)) {
        const QString name = found.captured(1).section(QStringLiteral(" ("), 0, 0);
        if (found.captured(2).contains(QStringLiteral("mouse wheel"))) {
            continue; // no key
        }
        if (found.captured(2).contains(QStringLiteral("(not on Windows)"))) {
            notOnWindows.append(name);
        }
        for (const QRegularExpressionMatch &key : keys.globalMatch(found.captured(2))) {
            const QString shortcut = key.captured().remove(QStringLiteral("<kbd>")).remove(QStringLiteral("</kbd>"));
            QVERIFY2(!names.contains(shortcut), qPrintable(shortcut));
            names.insert(shortcut, name);
        }
    }
    QVERIFY(names.size() > 40);

    Window w;
    QStringList missing;
    QStringList listed;
    for (const QAction *action : w.window.actions()) {
        if (action->shortcuts().isEmpty()) {
            continue;
        }
        // Without what is in brackets: Page Down is "Page Down (Add Page)" on the last page.
        QString name = action->text().remove(QLatin1Char('&')).remove(QStringLiteral("…")).section(QStringLiteral(" ("), 0, 0);
        if (name == QStringLiteral("Last Shape")) {
            name = QStringLiteral("The shape chosen last"); // in no menu
        }
        const QList<QKeySequence> shortcuts = action->shortcuts();
        // One the manual gives is enough: some systems have more for the same.
        const bool there = std::any_of(shortcuts.cbegin(), shortcuts.cend(), [&](const QKeySequence &shortcut) {
            // Shift+Tab has a name of its own in Qt.
            return names.value(shortcut.toString().replace(QStringLiteral("Backtab"), QStringLiteral("Tab"))).compare(name, Qt::CaseInsensitive) == 0;
        });
        if (there) {
            listed.append(name.toLower());
        } else {
            missing.append(name + QStringLiteral(" (") + QKeySequence::listToString(shortcuts) + QLatin1Char(')'));
        }
    }
    QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QStringLiteral(", "))));
    // Nor does it list one there is not.
    QStringList gone;
    for (const QString &name : std::as_const(names)) {
        if (!listed.contains(name.toLower()) && !notOnWindows.contains(name)) {
            gone.append(name);
        }
    }
    QVERIFY2(gone.isEmpty(), qPrintable(gone.join(QStringLiteral(", "))));
}

void TestToolbars::shapesButtonShowsTheShapeUsedLast()
{
    // The Shapes button shows the shape chosen last, and 2 chooses it again.
    Window w;
    QAction *line = w.action(QStringLiteral("Line"));
    QAction *ellipse = w.action(QStringLiteral("Ellipse"));
    QToolButton *button = w.menuButton(ellipse);
    QVERIFY(button);
    QCOMPARE(button->actions().size(), 15); // the eleven, then the fills
    QCOMPARE(button->defaultAction(), line);
    ellipse->trigger();
    QCOMPARE(button->defaultAction(), ellipse);
    w.action(QStringLiteral("Pen"))->trigger();
    QCOMPARE(button->defaultAction(), ellipse);
    w.action(QStringLiteral("Last Shape"))->trigger();
    QCOMPARE(w.canvas->currentTool(), Tool::ELLIPSE);
    QCOMPARE(w.checkedTool(), QStringLiteral("Ellipse"));
    // A shape a pen button lends is not chosen: the button keeps showing the one chosen.
    TestAccess::gestures(w.canvas).lendTool(Tool::AXES);
    QCOMPARE(button->defaultAction(), ellipse);
}

void TestToolbars::keyTwoChoosesLineAtFirst()
{
    Window w;
    QAction *lastShape = w.action(QStringLiteral("Last Shape"));
    QVERIFY(lastShape);
    QCOMPARE(lastShape->shortcut(), QKeySequence(Qt::Key_2));
    lastShape->trigger();
    QCOMPARE(w.canvas->currentTool(), Tool::LINE);
    QVERIFY(w.action(QStringLiteral("Line"))->shortcut().isEmpty());
    QCOMPARE(w.action(QStringLiteral("Circle"))->shortcut(), QKeySequence(Qt::Key_3));
    QCOMPARE(w.action(QStringLiteral("Rectangle"))->shortcut(), QKeySequence(Qt::Key_4));
}

void TestToolbars::toolsMenuHasTheShapesInASubmenu()
{
    // Tools › Shapes holds the eleven, in the menu's order; Tools itself none of them.
    Window w;
    QMenu *tools = nullptr;
    for (QAction *action : w.window.menuBar()->actions()) {
        if (action->text() == QStringLiteral("&Tools")) {
            tools = action->menu();
        }
    }
    QVERIFY(tools);
    QMenu *shapes = nullptr;
    QStringList inTools;
    for (QAction *action : tools->actions()) {
        if (action->menu() && action->text() == QStringLiteral("Shapes")) {
            shapes = action->menu();
        }
        inTools.append(action->text());
    }
    QVERIFY(shapes);
    QStringList inShapes;
    for (QAction *action : shapes->actions()) {
        inShapes.append(action->text());
    }
    const QStringList eleven = {"Line", "Arrow", "Double Arrow", "Rectangle", "Square", "Ellipse", "Circle", "Triangle", "Right Triangle", "Polygon", "Axes"};
    QCOMPARE(inShapes, eleven + QStringList({"", "No Fill", "Light Fill", "Solid Fill"}));
    for (const QString &shape : eleven) {
        QVERIFY2(!inTools.contains(shape), qPrintable(shape));
    }
    QCOMPARE(inTools.indexOf(QStringLiteral("Shapes")), inTools.indexOf(QStringLiteral("Highlighter")) + 1);
}

void TestToolbars::fillIsChosenOnceForAllShapesMenus()
{
    // Tools › Shapes and the Shapes button offer the same three fills: choosing one in either
    // chooses it in both. A pen button's menu has none: what it lists are choices of the button.
    Window w;
    QAction *none = w.action(QStringLiteral("No Fill"));
    QAction *light = w.action(QStringLiteral("Light Fill"));
    QAction *solid = w.action(QStringLiteral("Solid Fill"));
    QVERIFY(none && light && solid);
    QVERIFY(none->isChecked());
    QCOMPARE(w.canvas->penStyle().fill, -1);
    QToolButton *button = w.menuButton(w.action(QStringLiteral("Ellipse")));
    QVERIFY(button->actions().contains(light));
    auto penButtons = w.window.findChild<QMenu *>(QStringLiteral("penButtonsMenu"));
    for (QAction *entry : penButtons->actions()) {
        QVERIFY(!allActions(entry->menu()).contains(light));
    }

    light->trigger();
    QVERIFY(light->isChecked());
    QVERIFY(!none->isChecked());
    QCOMPARE(w.canvas->penStyle().fill, 128);
    solid->trigger();
    QVERIFY(!light->isChecked());
    QCOMPARE(w.canvas->penStyle().fill, 255);
    none->trigger();
    QCOMPARE(w.canvas->penStyle().fill, -1);
    // Choosing a fill chooses no tool and changes no pen button.
    QCOMPARE(w.canvas->currentTool(), Tool::PEN);
    AppSettings().remove(QStringLiteral("shapeFill"));
}

void TestToolbars::fillChosenIsKept()
{
    {
        Window w;
        w.action(QStringLiteral("Solid Fill"))->trigger();
    }
    Window again;
    QVERIFY(again.action(QStringLiteral("Solid Fill"))->isChecked());
    QCOMPARE(again.canvas->penStyle().fill, 255);
    AppSettings().remove(QStringLiteral("shapeFill"));
}

void TestToolbars::fillIsOneChoiceForEveryWindow()
{
    // As pressure: the fill chosen in one window is the fill of every window open.
    Window first;
    Window second;
    first.action(QStringLiteral("Solid Fill"))->trigger();
    QVERIFY(second.action(QStringLiteral("Solid Fill"))->isChecked());
    QCOMPARE(second.canvas->penStyle().fill, 255);
    AppSettings().remove(QStringLiteral("shapeFill"));
}

void TestToolbars::quickMenuSwitchesPressure()
{
    // The quick menu's Pressure button shows and switches the window's Pressure action, and leaves
    // the menu open, as the grid buttons do.
    Window w;
    QuickMenu *menu = w.openQuickMenu();
    QVERIFY(menu);
    auto button = menu->findChild<QToolButton *>(QStringLiteral("pressureButton"));
    QVERIFY(button);
    QVERIFY(button->isChecked());
    button->click();
    QVERIFY(!w.canvas->pressureEnabled());
    QVERIFY(!w.window.findChild<QAction *>(QStringLiteral("pressureAction"))->isChecked());
    QVERIFY(!button->isChecked());
    QVERIFY(menu->isVisible());
    menu->close();
    QTRY_VERIFY(!w.window.findChild<QuickMenu *>());

    menu = w.openQuickMenu();
    QVERIFY(menu);
    button = menu->findChild<QToolButton *>(QStringLiteral("pressureButton"));
    QVERIFY(!button->isChecked());
    button->click(); // and back on
    QVERIFY(w.canvas->pressureEnabled());
    QVERIFY(button->isChecked());
    menu->close();
}

void TestToolbars::quickMenuChoosesTools()
{
    // The quick menu's tool buttons choose a tool as the main window's actions do, and close the
    // menu. The button of the tool in use is checked.
    Window w;
    const QList<std::tuple<QString, Tool, QString>> tools = {{"penButton", Tool::PEN, "Pen"},
                                                             {"highlighterButton", Tool::HIGHLIGHTER, "Highlighter"},
                                                             {"rulerButton", Tool::LINE, "Line"},
                                                             {"circleButton", Tool::CIRCLE, "Circle"},
                                                             {"rectButton", Tool::RECT, "Rectangle"},
                                                             {"textButton", Tool::TEXT, "Text"},
                                                             {"eraserButton", Tool::ERASER, "Eraser"},
                                                             {"strokeEraserButton", Tool::STROKE_ERASER, "Stroke Eraser"},
                                                             {"selectButton", Tool::SELECT, "Select"},
                                                             {"rectSelectButton", Tool::RECT_SELECT, "Rectangular Select"},
                                                             {"handButton", Tool::HAND, "Hand"}};
    for (const auto &[name, tool, text] : tools) {
        QuickMenu *menu = w.openQuickMenu();
        QVERIFY(menu);
        auto button = menu->findChild<QToolButton *>(name);
        QVERIFY2(button, qPrintable(name));
        button->click();
        QCOMPARE(w.canvas->currentTool(), tool);
        QCOMPARE(w.checkedTool(), text);
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());

        menu = w.openQuickMenu();
        QVERIFY(menu);
        QVERIFY2(menu->findChild<QToolButton *>(name)->isChecked(), qPrintable(name));
        menu->close();
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());
    }
}

void TestToolbars::quickMenuChoosesColors()
{
    // The quick menu's colour buttons choose a colour as the main window's actions do, and close
    // the menu. The button of the colour in use is checked.
    Window w;
    const QList<std::tuple<QString, QColor, QString>> colors = {{"redButton", QInkDoc::red, "red"},
                                                                {"greenButton", QInkDoc::green, "green"},
                                                                {"blueButton", QInkDoc::blue, "blue"},
                                                                {"grayButton", QInkDoc::gray, "gray"},
                                                                {"lightblueButton", QInkDoc::lightblue, "lightblue"},
                                                                {"blackButton", QInkDoc::black, "black"}};
    for (const auto &[name, color, text] : colors) {
        QuickMenu *menu = w.openQuickMenu();
        QVERIFY(menu);
        auto button = menu->findChild<QToolButton *>(name);
        QVERIFY2(button, qPrintable(name));
        button->click();
        QCOMPARE(w.canvas->penStyle().color, color);
        QCOMPARE(w.checked(colorTexts), text);
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());

        menu = w.openQuickMenu();
        QVERIFY(menu);
        QVERIFY2(menu->findChild<QToolButton *>(name)->isChecked(), qPrintable(name));
        menu->close();
        QTRY_VERIFY(!w.window.findChild<QuickMenu *>());
    }
}

QTEST_MAIN(TestToolbars)

#include "tst_toolbars.moc"
