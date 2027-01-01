// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/windowactions.h"
#include "app/appsettings.h"
#include "app/canvas/tools/shapetool.h"
#include "app/panels/sidepanel.h"
#include "app/penpresets.h"
#include "app/ui/documentsession.h"
#include "app/ui/dropdownbutton.h"
#include "app/ui/icons.h"
#include "app/ui/mainwindow.h"
#include "app/ui/menubutton.h"
#include "core/formats/clipboardformat.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QClipboard>
#include <QMenu>
#include <QMenuBar>
#include <QMimeData>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>

#include <algorithm>
#include <tuple>

namespace
{

// The shapes of the Shapes button and the Tools › Shapes menu, in their order.
constexpr std::array ShapeTools{Widget::Tool::LINE,
                                Widget::Tool::ARROW,
                                Widget::Tool::DOUBLE_ARROW,
                                Widget::Tool::RECT,
                                Widget::Tool::SQUARE,
                                Widget::Tool::ELLIPSE,
                                Widget::Tool::CIRCLE,
                                Widget::Tool::TRIANGLE,
                                Widget::Tool::RIGHT_TRIANGLE,
                                Widget::Tool::POLYGON,
                                Widget::Tool::AXES};

bool isShape(Widget::Tool tool)
{
    return shapeOf(tool).has_value();
}

// Adds a tool's action to a menu, a shape's to the menu's Shapes submenu, which is made where the
// first shape comes.
void addToolAction(QMenu *menu, QMenu *&shapes, Widget::Tool tool, QAction *action)
{
    if (!isShape(tool)) {
        menu->addAction(action);
        return;
    }
    if (!shapes) {
        shapes = menu->addMenu(QCoreApplication::translate("WindowActions", "Shapes"));
    }
    shapes->addAction(action);
}

// The action of this value, or nullptr if none chooses it.
template<typename T>
QAction *actionOf(const std::vector<std::pair<T, QAction *>> &choices, const T &value)
{
    for (const auto &[choice, action] : choices) {
        if (choice == value) {
            return action;
        }
    }
    return nullptr;
}

// The pen buttons as Tools › Pen Buttons names them, in the order of PenButtons::Button.
const struct {
    PenButtons::Button button;
    const char *name;
} penButtons[] = {
    {PenButtons::Button::EraserEnd, QT_TRANSLATE_NOOP("WindowActions", "Eraser End")},
    {PenButtons::Button::First, QT_TRANSLATE_NOOP("WindowActions", "First Side Button")},
    {PenButtons::Button::Second, QT_TRANSLATE_NOOP("WindowActions", "Second Side Button")},
    {PenButtons::Button::PressAndHold, QT_TRANSLATE_NOOP("WindowActions", "Press and Hold")},
};

// Checks the action of the current value, and no other.
template<typename T>
void checkCurrent(const std::vector<std::pair<T, QAction *>> &choices, const T &current)
{
    for (const auto &[choice, action] : choices) {
        action->setChecked(choice == current);
    }
}

// What penpresets.h names its presets.
QString presetText(const char *text)
{
    return QCoreApplication::translate("MainWindow", text);
}

}

WindowActions::WindowActions(MainWindow &window, SidePanel &sidePanel)
    : QObject(&window)
    , m_window(window)
{
    createFileActions();
    createEditActions();
    createZoomActions();
    createPageActions();
    createToolActions();
    createStrokeActions();
    createPenButtonActions();
    createPenActions();
    createViewActions(sidePanel);
    createColorActions();
    createRotateAction();
    createHelpActions();
    createMenus();
    createToolBars();
}

Widget &WindowActions::canvas() const
{
    return m_window.canvas();
}

void WindowActions::createFileActions()
{
    m_newWindowAct = new QAction(tr("New &Window"), &m_window);
    m_newWindowAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Modifier::SHIFT | Qt::Key_N));
    m_newWindowAct->setStatusTip(tr("New Window"));
    connect(m_newWindowAct, &QAction::triggered, &m_window, &MainWindow::newWindow);
    m_window.addAction(m_newWindowAct);

    m_cloneWindowAct = new QAction(tr("Clone Window"), &m_window);
    m_cloneWindowAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Modifier::SHIFT | Qt::Key_C));
    m_cloneWindowAct->setStatusTip(tr("Clone Window"));
    connect(m_cloneWindowAct, &QAction::triggered, &m_window, &MainWindow::cloneWindow);
    m_window.addAction(m_cloneWindowAct);

    m_closeTabAct = new QAction(tr("Close Tab"), &m_window);
    m_closeTabAct->setShortcuts(QKeySequence::Close);
    m_closeTabAct->setStatusTip(tr("Close the document shown, and the window with the last one"));
    connect(m_closeTabAct, &QAction::triggered, &m_window, &MainWindow::closeTab);
    m_window.addAction(m_closeTabAct);

    m_closeWindowAct = new QAction(tr("Close Window"), &m_window);
    m_closeWindowAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Modifier::SHIFT | Qt::Key_W));
    m_closeWindowAct->setStatusTip(tr("Close Window"));
    connect(m_closeWindowAct, &QAction::triggered, &m_window, &MainWindow::close);
    m_window.addAction(m_closeWindowAct);

    m_newFileAct = new QAction(Icons::themed("document-new"), tr("&New File"), &m_window);
    m_newFileAct->setShortcuts(QKeySequence::New);
    m_newFileAct->setStatusTip(tr("New File"));
    connect(m_newFileAct, &QAction::triggered, &m_window, &MainWindow::newFile);
    m_window.addAction(m_newFileAct); // add to make shortcut work if menubar is hidden

    m_openFileAct = new QAction(Icons::themed("document-open"), tr("&Open File…"), &m_window);
    m_openFileAct->setShortcuts(QKeySequence::Open);
    m_openFileAct->setStatusTip(tr("Open File"));
    connect(m_openFileAct, &QAction::triggered, &m_window, &MainWindow::openFile);
    m_window.addAction(m_openFileAct);

    m_saveFileAct = new QAction(Icons::themed("document-save"), tr("&Save File"), &m_window);
    m_saveFileAct->setShortcuts(QKeySequence::Save);
    m_saveFileAct->setStatusTip(tr("Save File"));
    connect(m_saveFileAct, &QAction::triggered, this, [this]() {
        m_window.saveFile();
    });
    m_window.addAction(m_saveFileAct);

    m_saveFileAsAct = new QAction(tr("Save File &As…"), &m_window);
    m_saveFileAsAct->setShortcuts(QKeySequence::SaveAs);
    m_saveFileAsAct->setStatusTip(tr("Save File as"));
    connect(m_saveFileAsAct, &QAction::triggered, this, [this]() {
        m_window.saveFileAs();
    });
    m_window.addAction(m_saveFileAsAct);

    m_exportPDFAct = new QAction(Icons::themed("document-export"), tr("Export PDF…"), &m_window);
    m_exportPDFAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Key_E));
    m_exportPDFAct->setStatusTip(tr("Export PDF"));
    connect(m_exportPDFAct, &QAction::triggered, this, [this] {
        m_window.session().exportPDF();
    });
    m_window.addAction(m_exportPDFAct); // add to make shortcut work if menubar is hidden

    m_importXournalAct = new QAction(tr("Import Xournal++ or Xournal File…"), &m_window);
    m_importXournalAct->setStatusTip(tr("Import a Xournal++ (.xopp) or Xournal (.xoj) file"));
    connect(m_importXournalAct, &QAction::triggered, this, [this] {
        m_window.importXournal();
    });

    m_insertPdfAct = new QAction(tr("Insert PDF…"), &m_window);
    m_insertPdfAct->setStatusTip(tr("Insert the pages of a PDF after the current page"));
    connect(m_insertPdfAct, &QAction::triggered, this, [this] {
        m_window.session().insertPdfFile();
    });

    m_exportXournalppAct = new QAction(tr("Export Xournal++ File…"), &m_window);
    m_exportXournalppAct->setStatusTip(tr("Export a Xournal++ (.xopp) file"));
    connect(m_exportXournalppAct, &QAction::triggered, this, [this] {
        m_window.session().exportXournalpp();
    });

    m_exitAct = new QAction(tr("E&xit"), &m_window);
    m_exitAct->setShortcuts(QKeySequence::Quit);
    m_exitAct->setStatusTip(tr("Exit QInk"));
    connect(m_exitAct, &QAction::triggered, &m_window, &MainWindow::exit);
    m_window.addAction(m_exitAct); // add to make shortcut work if menubar is hidden
}

void WindowActions::createEditActions()
{
    m_undoGroup.addStack(&canvas().editor().undoStack());
    m_undoGroup.setActiveStack(&canvas().editor().undoStack());
    m_undoAct = m_undoGroup.createUndoAction(&m_window);
    m_undoAct->setIcon(Icons::themed("edit-undo"));
    m_undoAct->setShortcut(QKeySequence::Undo);
    m_undoAct->setStatusTip(tr("Undo"));
    disconnect(m_undoAct, &QAction::triggered, nullptr, nullptr);
    connect(m_undoAct, &QAction::triggered, this, [this] {
        canvas().undo();
    });
    m_window.addAction(m_undoAct); // add to make shortcut work if menubar is hidden

    m_redoAct = m_undoGroup.createRedoAction(&m_window);
    m_redoAct->setIcon(Icons::themed("edit-redo"));
    m_redoAct->setShortcut(QKeySequence::Redo);
    m_redoAct->setStatusTip(tr("Redo"));
    disconnect(m_redoAct, &QAction::triggered, nullptr, nullptr);
    connect(m_redoAct, &QAction::triggered, this, [this] {
        canvas().redo();
    });
    m_window.addAction(m_redoAct); // add to make shortcut work if menubar is hidden

    m_saveToPanelAct = new QAction(tr("Save to Si&de Panel"), &m_window);
    m_saveToPanelAct->setObjectName(QStringLiteral("saveToSidePanelAction"));
    m_saveToPanelAct->setStatusTip(tr("Keep the selection in the Side Panel's Saved tab"));
    connect(m_saveToPanelAct, &QAction::triggered, &m_window, &MainWindow::saveToSidePanel);

    m_selectAllAct = new QAction(tr("Select &All"), &m_window);
    m_selectAllAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Key_A));
    m_selectAllAct->setToolTip(tr("Select All"));
    connect(m_selectAllAct, &QAction::triggered, this, [this] {
        canvas().selectAll();
    });
    m_window.addAction(m_selectAllAct);

    m_copyAct = new QAction(Icons::themed("edit-copy"), tr("&Copy"), &m_window);
    m_copyAct->setShortcuts(QKeySequence::Copy);
    m_copyAct->setStatusTip(tr("Copy"));
    connect(m_copyAct, &QAction::triggered, this, [this] {
        canvas().copy();
    });
    m_window.addAction(m_copyAct); // add to make shortcut work if menubar is hidden

    m_pasteAct = new QAction(Icons::themed("edit-paste"), tr("&Paste"), &m_window);
    m_pasteAct->setShortcuts(QKeySequence::Paste);
    m_pasteAct->setStatusTip(tr("Paste"));
    connect(m_pasteAct, &QAction::triggered, this, [this] {
        canvas().paste();
    });
    m_window.addAction(m_pasteAct); // add to make shortcut work if menubar is hidden

    m_pasteImageAct = new QAction(tr("Paste &Image"), &m_window);
    m_pasteImageAct->setStatusTip(tr("Paste Image"));
    connect(m_pasteImageAct, &QAction::triggered, this, [this] {
        canvas().pasteImage();
    });

    m_pasteTextAct = new QAction(tr("Paste &Text"), &m_window);
    m_pasteTextAct->setStatusTip(tr("Paste Text"));
    connect(m_pasteTextAct, &QAction::triggered, this, [this] {
        canvas().pasteText();
    });

    m_cutAct = new QAction(Icons::themed("edit-cut"), tr("Cut"), &m_window);
    m_cutAct->setShortcuts(QKeySequence::Cut);
    m_cutAct->setStatusTip(tr("Cut"));
    connect(m_cutAct, &QAction::triggered, this, [this] {
        canvas().cut();
    });
    m_window.addAction(m_cutAct); // add to make shortcut work if menubar is hidden

    m_deleteAct = new QAction(Icons::themed("edit-delete"), tr("Delete"), &m_window);
    m_deleteAct->setShortcut(QKeySequence::Delete);
    m_deleteAct->setStatusTip(tr("Delete"));
    connect(m_deleteAct, &QAction::triggered, this, [this] {
        canvas().deleteSlot();
    });
    m_window.addAction(m_deleteAct); // add to make shortcut work if menubar is hidden

    m_toTheBackAct = new QAction(tr("To the Back"), &m_window);
    m_toTheBackAct->setStatusTip(tr("To the back"));
    connect(m_toTheBackAct, &QAction::triggered, this, [this] {
        canvas().toTheBack();
    });
}

void WindowActions::createZoomActions()
{
    m_zoomInAct = new QAction(Icons::themed("zoom-in"), tr("Zoom &In"), &m_window);
    m_zoomInAct->setShortcut(QKeySequence::ZoomIn);
    m_zoomInAct->setStatusTip(tr("Zoom In"));
    connect(m_zoomInAct, &QAction::triggered, this, [this] {
        canvas().zoomIn();
    });
    m_window.addAction(m_zoomInAct); // add to make shortcut work if menubar is hidden

    m_zoomOutAct = new QAction(Icons::themed("zoom-out"), tr("Zoom &Out"), &m_window);
    m_zoomOutAct->setShortcut(QKeySequence::ZoomOut);
    m_zoomOutAct->setStatusTip(tr("Zoom Out"));
    connect(m_zoomOutAct, &QAction::triggered, this, [this] {
        canvas().zoomOut();
    });
    m_window.addAction(m_zoomOutAct); // add to make shortcut work if menubar is hidden

    m_zoomFitWidthAct = new QAction(Icons::themed("zoom-fit-width"), tr("Zoom to Fit Width"), &m_window);
    m_zoomFitWidthAct->setStatusTip(tr("Zoom to fit width"));
    m_zoomFitWidthAct->setShortcut(QKeySequence(Qt::Key_Z));
    connect(m_zoomFitWidthAct, &QAction::triggered, this, [this] {
        canvas().zoomFitWidth();
    });
    m_window.addAction(m_zoomFitWidthAct); // add to make shortcut work if menubar is hidden

    m_zoomFitHeightAct = new QAction(Icons::themed("zoom-fit-height"), tr("Zoom to Fit Height"), &m_window);
    m_zoomFitHeightAct->setStatusTip(tr("Zoom to fit Height"));
    m_zoomFitHeightAct->setShortcut(QKeySequence(Qt::Key_X));
    connect(m_zoomFitHeightAct, &QAction::triggered, this, [this] {
        canvas().zoomFitHeight();
    });
    m_window.addAction(m_zoomFitHeightAct); // add to make shortcut work if menubar is hidden

    m_realSizeAct = new QAction(tr("&Real Size"), &m_window);
    m_realSizeAct->setStatusTip(tr("Zoom to the Paper's Real Size"));
    m_realSizeAct->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_0));
    connect(m_realSizeAct, &QAction::triggered, &m_window, &MainWindow::zoomRealSize);
    m_window.addAction(m_realSizeAct); // add to make shortcut work if menubar is hidden

    m_calibrateRealSizeAct = new QAction(tr("Calibrate Real &Size…"), &m_window);
    m_calibrateRealSizeAct->setStatusTip(tr("Correct Real Size with a Ruler"));
    connect(m_calibrateRealSizeAct, &QAction::triggered, &m_window, &MainWindow::calibrateRealSize);
}

void WindowActions::createPageActions()
{
    m_pageFirstAct = new QAction(Icons::themed("go-top"), tr("First Page"), &m_window);
    m_pageFirstAct->setStatusTip(tr("First Page"));
    connect(m_pageFirstAct, &QAction::triggered, this, [this] {
        canvas().pageFirst();
    });

    m_pageLastAct = new QAction(Icons::themed("go-bottom"), tr("Last Page"), &m_window);
    m_pageLastAct->setStatusTip(tr("Last Page"));
    connect(m_pageLastAct, &QAction::triggered, this, [this] {
        canvas().pageLast();
    });

    m_pageUpAct = new QAction(Icons::themed("go-up"), tr("Page &Up"), &m_window);
    m_pageUpAct->setStatusTip(tr("Page Up"));
    m_pageUpAct->setShortcut(QKeySequence(Qt::Key_Up));
    connect(m_pageUpAct, &QAction::triggered, this, [this] {
        canvas().pageUp();
    });
    m_window.addAction(m_pageUpAct);

    m_pageDownAct = new QAction(Icons::themed("go-down"), tr("Page &Down"), &m_window);
    m_pageDownAct->setStatusTip(tr("Page Down"));
    m_pageDownAct->setShortcut(QKeySequence(Qt::Key_Down));
    connect(m_pageDownAct, &QAction::triggered, this, [this] {
        canvas().pageDown();
    });
    m_window.addAction(m_pageDownAct);

    m_pageAddBeforeAct = new QAction(tr("New Page &Before"), &m_window);
    m_pageAddBeforeAct->setStatusTip(tr("New Page before current Page"));
    connect(m_pageAddBeforeAct, &QAction::triggered, this, [this] {
        canvas().pageAddBefore();
    });

    m_pageAddAfterAct = new QAction(tr("New Page &After"), &m_window);
    m_pageAddAfterAct->setStatusTip(tr("New Page after current Page"));
    connect(m_pageAddAfterAct, &QAction::triggered, this, [this] {
        canvas().pageAddAfter();
    });

    m_pageAddEndAct = new QAction(tr("New Page at &End"), &m_window);
    m_pageAddEndAct->setStatusTip(tr("New Page after last Page"));
    connect(m_pageAddEndAct, &QAction::triggered, this, [this] {
        canvas().pageAddEnd();
    });

    m_pageAddBeginningAct = new QAction(tr("New Page at Beginning"), &m_window);
    m_pageAddBeginningAct->setStatusTip(tr("New Page before first Page"));
    connect(m_pageAddBeginningAct, &QAction::triggered, this, [this] {
        canvas().pageAddBeginning();
    });

    m_pageAddAct = new QAction(Icons::themed("list-add"), tr("Add Page"), &m_window);
    m_pageAddAct->setToolTip(tr("Add a page after the current page (the arrow offers other places)"));
    m_pageAddAct->setStatusTip(tr("New Page after current Page"));
    connect(m_pageAddAct, &QAction::triggered, this, [this] {
        canvas().pageAddAfter();
    });

    m_pageRemoveAct = new QAction(Icons::themed("list-remove"), tr("Remove Current Page"), &m_window);
    m_pageRemoveAct->setStatusTip(tr("Remove Current Page"));
    connect(m_pageRemoveAct, &QAction::triggered, this, [this] {
        canvas().pageRemove();
    });

    m_pageSettingsAct = new QAction(tr("Page Settings…"), &m_window);
    m_pageSettingsAct->setStatusTip(tr("Page Settings"));
    connect(m_pageSettingsAct, &QAction::triggered, &m_window, &MainWindow::pageSettings);
}

void WindowActions::createToolActions()
{
    // In the order of the Tools menu.
    const struct {
        Widget::Tool tool;
        const char *icon;
        const char *name;
        const char *statusTip;
        QKeySequence shortcut;
    } tools[] = {
        {Widget::Tool::PEN, "draw-freehand", QT_TR_NOOP("Pen"), QT_TR_NOOP("Pen Tool"), QKeySequence(Qt::Key_1)},
        {Widget::Tool::HIGHLIGHTER, "draw-highlight", QT_TR_NOOP("Highlighter"), QT_TR_NOOP("Highlighter Tool"), QKeySequence(Qt::Key_8)},
        {Widget::Tool::LINE, "draw-line", QT_TR_NOOP("Line"), QT_TR_NOOP("Line Tool"), {}},
        {Widget::Tool::ARROW, "draw-arrow", QT_TR_NOOP("Arrow"), QT_TR_NOOP("Arrow Tool"), {}},
        {Widget::Tool::DOUBLE_ARROW, "draw-arrow-double", QT_TR_NOOP("Double Arrow"), QT_TR_NOOP("Double Arrow Tool"), {}},
        {Widget::Tool::RECT, "draw-rectangle", QT_TR_NOOP("Rectangle"), QT_TR_NOOP("Rectangle Tool"), QKeySequence(Qt::Key_4)},
        {Widget::Tool::SQUARE, "draw-square", QT_TR_NOOP("Square"), QT_TR_NOOP("Square Tool"), {}},
        {Widget::Tool::ELLIPSE, "draw-ellipse", QT_TR_NOOP("Ellipse"), QT_TR_NOOP("Ellipse Tool"), {}},
        {Widget::Tool::CIRCLE, "draw-circle", QT_TR_NOOP("Circle"), QT_TR_NOOP("Circle Tool"), QKeySequence(Qt::Key_3)},
        {Widget::Tool::TRIANGLE, "draw-triangle3", QT_TR_NOOP("Triangle"), QT_TR_NOOP("Triangle Tool"), {}},
        {Widget::Tool::RIGHT_TRIANGLE, "draw-triangle", QT_TR_NOOP("Right Triangle"), QT_TR_NOOP("Right Triangle Tool"), {}},
        {Widget::Tool::POLYGON, "draw-polygon", QT_TR_NOOP("Polygon"), QT_TR_NOOP("Polygon Tool"), {}},
        {Widget::Tool::AXES, "labplot-xy-plot-two-axes", QT_TR_NOOP("Axes"), QT_TR_NOOP("Axes Tool"), {}},
        {Widget::Tool::TEXT, "draw-text", QT_TR_NOOP("Text"), QT_TR_NOOP("Text Tool"), {}},
        {Widget::Tool::ERASER, "draw-eraser", QT_TR_NOOP("Eraser"), QT_TR_NOOP("Eraser Tool"), QKeySequence(Qt::Key_5)},
        {Widget::Tool::STROKE_ERASER,
         "draw-eraser-delete-objects",
         QT_TR_NOOP("Stroke Eraser"),
         QT_TR_NOOP("Stroke Eraser Tool"),
         QKeySequence(Qt::SHIFT | Qt::Key_5)},
        {Widget::Tool::SELECT, "edit-select-lasso", QT_TR_NOOP("Select"), QT_TR_NOOP("Select Tool"), QKeySequence(Qt::Key_6)},
        {Widget::Tool::RECT_SELECT,
         "select-rectangular",
         QT_TR_NOOP("Rectangular Select"),
         QT_TR_NOOP("Rectangular Select Tool"),
         QKeySequence(Qt::SHIFT | Qt::Key_6)},
        {Widget::Tool::HAND, "transform-browse", QT_TR_NOOP("Hand"), QT_TR_NOOP("Hand Tool"), QKeySequence(Qt::Key_7)},
    };
    for (const auto &preset : tools) {
        auto action = new QAction(Icons::themed(preset.icon), tr(preset.name), &m_window);
        action->setStatusTip(tr(preset.statusTip));
        action->setShortcut(preset.shortcut);
        action->setCheckable(true);
        const Widget::Tool tool = preset.tool;
        connect(action, &QAction::triggered, this, [this, tool] {
            m_window.setTool(tool);
        });
        m_window.addAction(action); // so that its shortcut works while the menu bar and toolbars are hidden
        m_toolActions.emplace_back(tool, action);
    }

    m_lastShapeAct = new QAction(tr("Last Shape"), &m_window);
    m_lastShapeAct->setStatusTip(tr("The Shape Chosen Last"));
    m_lastShapeAct->setShortcut(QKeySequence(Qt::Key_2));
    connect(m_lastShapeAct, &QAction::triggered, this, [this] {
        m_window.setTool(m_chosenShape);
    });
    m_window.addAction(m_lastShapeAct); // so that its shortcut works while the menu bar and toolbars are hidden
}

void WindowActions::createStrokeActions()
{
    m_fontAct = new QAction(tr("Select Font…"), &m_window);
    m_fontAct->setStatusTip(tr("Select Font"));
    connect(m_fontAct, &QAction::triggered, &m_window, &MainWindow::font);

    for (const PenPresets::Pattern &preset : PenPresets::patterns()) {
        auto action = new QAction(Icons::linePattern(preset.pattern), presetText(preset.name), &m_window);
        action->setStatusTip(presetText(preset.name));
        action->setCheckable(true);
        const QVector<qreal> pattern = preset.pattern;
        connect(action, &QAction::triggered, this, [this, pattern] {
            canvas().setPenPattern(pattern);
        });
        m_patternActions.emplace_back(pattern, action);
    }

    // How the shapes with an inside are filled: one choice for every window, kept as pressure is.
    // The Shapes menus share these three actions.
    auto fillGroup = new QActionGroup(&m_window);
    for (const auto &[fill, name, tip] : {std::tuple{-1, QT_TR_NOOP("No Fill"), QT_TR_NOOP("Shapes Without Fill")},
                                          std::tuple{128, QT_TR_NOOP("Light Fill"), QT_TR_NOOP("Shapes Filled Lightly in the Pen's Color")},
                                          std::tuple{255, QT_TR_NOOP("Solid Fill"), QT_TR_NOOP("Shapes Filled in the Pen's Color")}}) {
        auto action = new QAction(Icons::shapeFill(fill), tr(name), fillGroup);
        action->setStatusTip(tr(tip));
        action->setCheckable(true);
        action->setData(fill);
        const int value = fill;
        connect(action, &QAction::triggered, this, [value] {
            AppSettings().setValue(QStringLiteral("shapeFill"), value);
            for (MainWindow *window : MainWindow::all()) {
                window->windowActions().applyShapeFill(value);
            }
        });
        m_fillActions.push_back(action);
    }
    applyShapeFill(AppSettings().value(QStringLiteral("shapeFill"), -1).toInt());

    for (const PenPresets::Width &preset : PenPresets::widths()) {
        auto action = new QAction(Icons::penWidth(preset.width), presetText(preset.name), &m_window);
        action->setStatusTip(presetText(preset.statusTip));
        action->setShortcut(preset.shortcut);
        action->setCheckable(true);
        const qreal width = preset.width;
        connect(action, &QAction::triggered, this, [this, width] {
            canvas().setPenWidth(width);
        });
        m_window.addAction(action); // so that its shortcut works while the menu bar and toolbars are hidden
        m_widthActions.emplace_back(width, action);
    }
}

void WindowActions::createPenButtonActions()
{
    // What each pen button does: lend a tool, or open the quick menu, undo, or nothing. One choice
    // for every window, kept as soon as it is made, as pressure is.
    for (const auto &entry : penButtons) {
        const PenButtons::Button button = entry.button;
        Choices<PenButtons::Action> &choices = m_penButtonActions.at(static_cast<size_t>(button));
        for (const auto &[tool, toolAction] : m_toolActions) {
            if (!PenButtons::canLend(tool)) {
                continue;
            }
            choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::LendTool, tool}, new QAction(toolAction->icon(), toolAction->text(), &m_window));
        }
        choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::QuickMenu}, new QAction(tr("Quick Menu"), &m_window));
        choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::Undo}, new QAction(tr("Undo"), &m_window));
        choices.emplace_back(PenButtons::Action{PenButtons::Action::Kind::Nothing}, new QAction(tr("Nothing"), &m_window));
        for (const auto &[choice, action] : choices) {
            action->setCheckable(true);
            connect(action, &QAction::triggered, this, [button, choice] {
                AppSettings settings;
                PenButtons::save(settings, button, choice);
                for (MainWindow *window : MainWindow::all()) {
                    window->windowActions().applyButtonAction(button, choice);
                }
            });
        }
        applyButtonAction(button, PenButtons::load(AppSettings(), button));
    }
}

void WindowActions::createPenActions()
{
    // Pen pressure on or off: one choice for every window, kept as soon as it is made, so that
    // another window closing later does not undo it. A window takes it when it is made.
    m_pressureAct = new QAction(Icons::themed("draw-brush"), tr("Pressure"), &m_window);
    m_pressureAct->setObjectName(QStringLiteral("pressureAction"));
    m_pressureAct->setStatusTip(tr("Pen Pressure"));
    m_pressureAct->setCheckable(true);
    applyPressure(AppSettings().value("pressure", true).toBool());
    connect(m_pressureAct, &QAction::triggered, this, [](bool checked) {
        AppSettings().setValue("pressure", checked);
        for (MainWindow *window : MainWindow::all()) {
            window->windowActions().applyPressure(checked);
        }
    });

    const struct {
        Widget::Cursor cursor;
        const char *icon;
        const char *name;
    } cursors[] = {{Widget::Cursor::PENCIL, "draw-calligraphic", QT_TR_NOOP("Pencil Cursor")},
                   {Widget::Cursor::DOT, "highlight-pointer-spot", QT_TR_NOOP("Dot Cursor")}};
    for (const auto &preset : cursors) {
        auto action = new QAction(Icons::themed(preset.icon), tr(preset.name), &m_window);
        action->setStatusTip(tr(preset.name));
        action->setCheckable(true);
        const Widget::Cursor cursor = preset.cursor;
        connect(action, &QAction::triggered, this, [cursor] {
            AppSettings().setValue(QStringLiteral("cursorIcon"), static_cast<int>(cursor));
            for (MainWindow *window : MainWindow::all()) {
                window->windowActions().applyPenCursor(cursor);
            }
        });
        m_cursorActions.emplace_back(cursor, action);
    }
}

void WindowActions::createViewActions(SidePanel &sidePanel)
{
    m_toolbarAct = new QAction(tr("&Toolbar"), &m_window);
    m_toolbarAct->setShortcut(QKeySequence(Qt::Key_T));
    m_toolbarAct->setCheckable(true);
    m_toolbarAct->setChecked(true);
    connect(m_toolbarAct, &QAction::triggered, this, &WindowActions::toggleToolBars);
    m_window.addAction(m_toolbarAct); // add to make shortcut work if menubar is hidden

    m_statusbarAct = new QAction(tr("&Status Bar"), &m_window);
    m_statusbarAct->setShortcut(QKeySequence(Qt::Key_S));
    m_statusbarAct->setCheckable(true);
    m_statusbarAct->setChecked(true);
    connect(m_statusbarAct, &QAction::triggered, this, &WindowActions::toggleStatusBar);
    m_window.addAction(m_statusbarAct); // add to make shortcut work if menubar is hidden

    m_nextTabAct = new QAction(tr("Next Tab"), &m_window);
    m_nextTabAct->setShortcuts(QKeySequence::NextChild);
    m_nextTabAct->setStatusTip(tr("Show the next document open in this window"));
    connect(m_nextTabAct, &QAction::triggered, &m_window, &MainWindow::nextTab);
    m_window.addAction(m_nextTabAct);

    m_previousTabAct = new QAction(tr("Previous Tab"), &m_window);
    m_previousTabAct->setShortcuts(QKeySequence::PreviousChild);
    m_previousTabAct->setStatusTip(tr("Show the document before this one"));
    connect(m_previousTabAct, &QAction::triggered, &m_window, &MainWindow::previousTab);
    m_window.addAction(m_previousTabAct);

    m_fullscreenAct = new QAction(Icons::themed("view-fullscreen"), tr("&Full Screen"), &m_window);
    m_fullscreenAct->setShortcut(QKeySequence(Qt::Key_F));
    m_fullscreenAct->setCheckable(true);
    m_fullscreenAct->setChecked(false);
    connect(m_fullscreenAct, &QAction::triggered, &m_window, &MainWindow::fullscreen);
    m_window.addAction(m_fullscreenAct); // add to make shortcut work if menubar is hidden

    m_maximizeAct = new QAction(tr("Maximize"), &m_window);
    m_maximizeAct->setShortcut(QKeySequence(Qt::Key_M));
    connect(m_maximizeAct, &QAction::triggered, &m_window, &MainWindow::maximize);
    m_window.addAction(m_maximizeAct);

    m_rulerAct = new QAction(Icons::themed("tool-measure"), tr("&Ruler"), &m_window);
    m_rulerAct->setStatusTip(tr("Show the Ruler"));
    m_rulerAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_R));
    m_rulerAct->setCheckable(true);
    connect(m_rulerAct, &QAction::triggered, this, [this] {
        canvas().setRulerShown(m_rulerAct->isChecked());
    });
    m_window.addAction(m_rulerAct); // add to make shortcut work if menubar is hidden

    // The dock's own toggle, so that it follows the dock however it is closed.
    m_sidePanelAct = sidePanel.toggleViewAction();
    m_sidePanelAct->setObjectName(QStringLiteral("sidePanelAction"));
    m_sidePanelAct->setIcon(Icons::themed("sidebar-expand-left"));
    m_sidePanelAct->setText(tr("Side &Panel"));
    m_sidePanelAct->setStatusTip(tr("Show or hide the Side Panel"));
    m_sidePanelAct->setShortcut(QKeySequence(Qt::Key_F9));
    m_window.addAction(m_sidePanelAct);

    m_snapToGridAct = new QAction(Icons::themed("snap-grid-guide-intersections"), tr("Snap to &Grid"), &m_window);
    m_snapToGridAct->setShortcut(QKeySequence(Qt::SHIFT | Qt::Key_G));
    m_snapToGridAct->setCheckable(true);
    m_snapToGridAct->setChecked(false);
    connect(m_snapToGridAct, &QAction::triggered, this, &WindowActions::snapToGrid);
    m_window.addAction(m_snapToGridAct); // add to make shortcut work if menubar is hidden
}

void WindowActions::createColorActions()
{
    for (const PenPresets::Color &preset : PenPresets::colors()) {
        auto action = new QAction(Icons::colorSwatch(preset.color), presetText(preset.name), &m_window);
        action->setShortcut(preset.shortcut);
        action->setStatusTip(presetText(preset.name));
        action->setCheckable(true);
        const QColor color = preset.color;
        connect(action, &QAction::triggered, this, [this, color] {
            m_window.setPenColor(color);
        });
        m_window.addAction(action); // so that its shortcut works while the menu bar and toolbars are hidden
        m_colorActions.emplace_back(color, action);
    }
}

void WindowActions::createRotateAction()
{
    m_rotateAct = new QAction(tr("Rotate…"), &m_window);
    m_rotateAct->setStatusTip(tr("Rotate Selection"));
    m_rotateAct->setShortcut(QKeySequence(Qt::Modifier::CTRL | Qt::Key_R));
    connect(m_rotateAct, &QAction::triggered, &m_window, &MainWindow::rotate);
    m_window.addAction(m_rotateAct); // add to make shortcut work if menubar is hidden
}

void WindowActions::createHelpActions()
{
    m_helpAct = new QAction(tr("&Help"), &m_window);
    m_helpAct->setShortcut(QKeySequence(Qt::Key_F1));
    connect(m_helpAct, &QAction::triggered, &m_window, &MainWindow::help);
    m_window.addAction(m_helpAct); // add to make shortcut work if menubar is hidden

    m_aboutAct = new QAction(tr("&About"), &m_window);
    connect(m_aboutAct, &QAction::triggered, &m_window, &MainWindow::about);

    m_aboutQtAct = new QAction(tr("About &Qt"), &m_window);
    connect(m_aboutQtAct, &QAction::triggered, qApp, &QApplication::aboutQt);
}

void WindowActions::createMenus()
{
    m_fileMenu = m_window.menuBar()->addMenu(tr("&File"));
    m_fileMenu->addAction(m_newWindowAct);
    m_fileMenu->addAction(m_cloneWindowAct);
    m_fileMenu->addAction(m_closeTabAct);
    m_fileMenu->addAction(m_closeWindowAct);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_newFileAct);
    m_fileMenu->addAction(m_openFileAct);
    m_fileMenu->addAction(m_saveFileAct);
    m_fileMenu->addAction(m_saveFileAsAct);
    m_fileMenu->addAction(m_exportPDFAct);
    m_fileMenu->addAction(m_importXournalAct);
    m_fileMenu->addAction(m_insertPdfAct);
    m_fileMenu->addAction(m_exportXournalppAct);
    m_fileMenu->addSeparator();
    m_fileMenu->addAction(m_exitAct);

    m_editMenu = m_window.menuBar()->addMenu(tr("&Edit"));
    m_editMenu->addAction(m_undoAct);
    m_editMenu->addAction(m_redoAct);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_deleteAct);
    m_editMenu->addAction(m_cutAct);
    m_editMenu->addAction(m_copyAct);
    m_editMenu->addAction(m_pasteAct);
    m_editMenu->addAction(m_pasteImageAct);
    m_editMenu->addAction(m_pasteTextAct);
    m_editMenu->addAction(m_saveToPanelAct);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_selectAllAct);
    m_editMenu->addAction(m_toTheBackAct);
    m_editMenu->addSeparator();
    m_editMenu->addAction(m_rotateAct);

    m_pageMenu = m_window.menuBar()->addMenu(tr("&Page"));
    m_pageMenu->addAction(m_pageAddBeforeAct);
    m_pageMenu->addAction(m_pageAddAfterAct);
    m_pageMenu->addAction(m_pageAddBeginningAct);
    m_pageMenu->addAction(m_pageAddEndAct);
    m_pageMenu->addSeparator();
    m_pageMenu->addAction(m_pageRemoveAct);
    m_pageMenu->addSeparator();
    m_pageMenu->addAction(m_pageSettingsAct);

    createToolsMenu();

    m_viewMenu = m_window.menuBar()->addMenu(tr("&View"));
    m_viewMenu->addAction(m_zoomInAct);
    m_viewMenu->addAction(m_zoomOutAct);
    m_viewMenu->addAction(m_zoomFitWidthAct);
    m_viewMenu->addAction(m_zoomFitHeightAct);
    m_viewMenu->addAction(m_realSizeAct);
    m_viewMenu->addAction(m_calibrateRealSizeAct);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_toolbarAct);
    m_viewMenu->addAction(m_statusbarAct);
    m_viewMenu->addAction(m_fullscreenAct);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_nextTabAct);
    m_viewMenu->addAction(m_previousTabAct);
    m_viewMenu->addSeparator();
    m_viewMenu->addAction(m_snapToGridAct);
    m_viewMenu->addAction(m_rulerAct);
    m_viewMenu->addAction(m_sidePanelAct);

    m_helpMenu = m_window.menuBar()->addMenu(tr("&Help"));
    m_helpMenu->addAction(m_helpAct);
    m_helpMenu->addAction(m_aboutAct);
    m_helpMenu->addAction(m_aboutQtAct);
}

void WindowActions::createToolsMenu()
{
    m_toolsMenu = m_window.menuBar()->addMenu(tr("&Tools"));
    QMenu *shapes = nullptr;
    for (const auto &[tool, action] : m_toolActions) {
        addToolAction(m_toolsMenu, shapes, tool, action);
    }
    if (shapes) {
        shapes->addSeparator();
        shapes->addActions(m_fillActions);
    }
    m_toolsMenu->addSeparator();

    m_penWidthMenu = m_toolsMenu->addMenu(tr("Pen Width"));
    for (const auto &[width, action] : m_widthActions) {
        m_penWidthMenu->addAction(action);
    }
    m_penWidthMenu->addSeparator();
    m_penWidthMenu->addAction(m_pressureAct);

    m_patternMenu = m_toolsMenu->addMenu(tr("Line Pattern"));
    for (const auto &[pattern, action] : m_patternActions) {
        m_patternMenu->addAction(action);
    }

    m_toolsMenu->addSeparator();
    m_penIconMenu = m_toolsMenu->addMenu(tr("Pen Cursor"));
    for (const auto &[cursor, action] : m_cursorActions) {
        m_penIconMenu->addAction(action);
    }

    m_penButtonsMenu = m_toolsMenu->addMenu(tr("Pen Buttons"));
    m_penButtonsMenu->setObjectName(QStringLiteral("penButtonsMenu"));
    for (const auto &entry : penButtons) {
        QMenu *menu = m_penButtonsMenu->addMenu(tr(entry.name));
        QMenu *lentShapes = nullptr;
        for (const auto &[choice, action] : m_penButtonActions.at(static_cast<size_t>(entry.button))) {
            if (choice.kind == PenButtons::Action::Kind::QuickMenu) {
                menu->addSeparator(); // after the tools
            }
            if (choice.kind == PenButtons::Action::Kind::LendTool) {
                addToolAction(menu, lentShapes, choice.tool, action);
            } else {
                menu->addAction(action);
            }
        }
    }

    m_toolsMenu->addAction(m_fontAct);
}

void WindowActions::createToolBars()
{
    const QSize iconSize(24, 24);

    m_fileToolBar = m_window.addToolBar(tr("File"));
    m_fileToolBar->setObjectName("fileToolBar");
    m_fileToolBar->addAction(m_sidePanelAct);
    m_fileToolBar->addAction(m_newFileAct);
    m_fileToolBar->addAction(m_openFileAct);
    m_fileToolBar->addAction(m_saveFileAct);
    m_fileToolBar->addAction(m_exportPDFAct);
    m_fileToolBar->setIconSize(iconSize);

    m_editToolBar = m_window.addToolBar(tr("Edit"));
    m_editToolBar->setObjectName("editToolBar");
    m_editToolBar->addAction(m_deleteAct);
    m_editToolBar->addAction(m_cutAct);
    m_editToolBar->addAction(m_copyAct);
    m_editToolBar->addAction(m_pasteAct);
    m_editToolBar->addSeparator();
    m_editToolBar->addAction(m_undoAct);
    m_editToolBar->addAction(m_redoAct);
    m_editToolBar->setIconSize(iconSize);

    m_viewToolBar = m_window.addToolBar(tr("View"));
    m_viewToolBar->setObjectName("viewToolBar");
    m_viewToolBar->addAction(m_pageFirstAct);
    m_viewToolBar->addAction(m_pageUpAct);
    m_viewToolBar->addAction(m_pageDownAct);
    m_viewToolBar->addAction(m_pageLastAct);
    m_viewToolBar->addSeparator();
    m_viewToolBar->addAction(m_zoomOutAct);
    m_viewToolBar->addAction(m_zoomFitWidthAct);
    m_viewToolBar->addAction(m_zoomFitHeightAct);
    m_viewToolBar->addAction(m_zoomInAct);
    m_viewToolBar->addSeparator();
    m_viewToolBar->addAction(m_snapToGridAct);
    m_viewToolBar->addAction(m_rulerAct);
    m_viewToolBar->addSeparator();
    // A click adds a page after the current one; the arrow opens the menu with the other places.
    m_pageAddMenu = new QMenu(&m_window);
    m_pageAddMenu->addAction(m_pageAddBeforeAct);
    m_pageAddMenu->addAction(m_pageAddAfterAct);
    m_pageAddMenu->addAction(m_pageAddBeginningAct);
    m_pageAddMenu->addAction(m_pageAddEndAct);
    m_pageAddToolButton = new DropDownButton();
    m_pageAddToolButton->setObjectName(QStringLiteral("pageAddToolButton"));
    m_pageAddToolButton->setDefaultAction(m_pageAddAct);
    m_pageAddToolButton->setMenu(m_pageAddMenu);
    m_viewToolBar->addWidget(m_pageAddToolButton);
    m_viewToolBar->addAction(m_pageRemoveAct);
    m_viewToolBar->addSeparator();
    m_viewToolBar->addAction(m_fullscreenAct);
    m_viewToolBar->setIconSize(iconSize);

    m_menuButton = new MenuButton(m_window);
    m_menuButton->setIconSize(iconSize);
    m_window.addToolBar(m_menuButton);

    m_window.addToolBarBreak();

    createToolsToolBar(iconSize);
}

void WindowActions::createToolsToolBar(QSize iconSize)
{
    m_toolsToolBar = m_window.addToolBar(tr("Tools"));
    m_toolsToolBar->setObjectName("toolsToolBar");
    m_toolsToolBar->addAction(toolAction(Widget::Tool::PEN));
    m_toolsToolBar->addAction(toolAction(Widget::Tool::HIGHLIGHTER));
    m_shapeToolButton = new DropDownButton();
    m_shapeToolButton->setObjectName(QStringLiteral("shapeToolButton"));
    for (const Widget::Tool tool : ShapeTools) {
        m_shapeToolButton->addAction(toolAction(tool));
    }
    auto fillSeparator = new QAction(m_shapeToolButton);
    fillSeparator->setSeparator(true);
    m_shapeToolButton->addAction(fillSeparator);
    m_shapeToolButton->addActions(m_fillActions);
    m_shapeToolButton->setDefaultAction(toolAction(m_chosenShape));
    m_toolsToolBar->addWidget(m_shapeToolButton);
    m_toolsToolBar->addAction(toolAction(Widget::Tool::TEXT));

    m_eraserToolButton = new DropDownButton();
    m_eraserToolButton->setObjectName(QStringLiteral("eraserToolButton"));
    m_eraserToolButton->addAction(toolAction(Widget::Tool::ERASER));
    m_eraserToolButton->addAction(toolAction(Widget::Tool::STROKE_ERASER));
    m_eraserToolButton->setDefaultAction(toolAction(Widget::Tool::ERASER));
    m_chosenEraserAct = toolAction(Widget::Tool::ERASER);
    m_toolsToolBar->addWidget(m_eraserToolButton);
    m_selectToolButton = new DropDownButton();
    m_selectToolButton->setObjectName(QStringLiteral("selectToolButton"));
    m_selectToolButton->addAction(toolAction(Widget::Tool::SELECT));
    m_selectToolButton->addAction(toolAction(Widget::Tool::RECT_SELECT));
    m_selectToolButton->setDefaultAction(toolAction(Widget::Tool::SELECT));
    m_toolsToolBar->addWidget(m_selectToolButton);
    m_toolsToolBar->addAction(toolAction(Widget::Tool::HAND));

    m_toolsToolBar->addSeparator();

    for (const PenPresets::Width &preset : PenPresets::widths()) {
        if (preset.onToolBar) {
            m_toolsToolBar->addAction(actionOf(m_widthActions, preset.width));
        }
    }
    m_toolsToolBar->addAction(m_pressureAct);

    m_toolsToolBar->addSeparator();

    // Like the eraser and select buttons: the icon chooses the line pattern chosen last, the arrow
    // opens the list. Its actions are not its default action, which would show it checked always.
    m_patternToolButton = new DropDownButton();
    m_patternToolButton->setObjectName(QStringLiteral("patternToolButton"));
    m_patternToolButton->setMenu(m_patternMenu);
    connect(m_patternToolButton, &QToolButton::clicked, this, [this] {
        if (m_chosenPatternAct) {
            m_chosenPatternAct->trigger();
        }
    });
    m_toolsToolBar->addWidget(m_patternToolButton);

    m_toolsToolBar->addSeparator();

    for (const auto &[color, action] : m_colorActions) {
        m_toolsToolBar->addAction(action);
    }
    m_toolsToolBar->setIconSize(iconSize);
}

QAction *WindowActions::toolAction(Widget::Tool tool) const
{
    return actionOf(m_toolActions, tool);
}

WindowActions::QuickMenuActions WindowActions::quickMenuActions() const
{
    return {m_undoAct, m_redoAct, m_cutAct, m_copyAct, m_pasteAct, m_deleteAct, m_snapToGridAct, m_fullscreenAct, m_pressureAct};
}

std::array<QToolBar *, 4> WindowActions::toolBars() const
{
    return {m_fileToolBar, m_editToolBar, m_viewToolBar, m_toolsToolBar};
}

void WindowActions::updateToolbarAction()
{
    const bool shown = anyToolBarShown();
    m_toolbarAct->setChecked(shown);
    m_menuButton->setAllowed(shown);
}

void WindowActions::toolBarsRestored()
{
    m_menuButton->goToTopRow(); // which leaves it hidden
    m_menuButton->setAllowed(anyToolBarShown());
}

bool WindowActions::anyToolBarShown() const
{
    const std::array<QToolBar *, 4> all = toolBars();
    return std::any_of(all.begin(), all.end(), [](const QToolBar *toolBar) {
        return !toolBar->isHidden();
    });
}

void WindowActions::toggleToolBars()
{
    const bool shown = m_toolbarAct->isChecked(); // each toolbar shown or hidden sets it anew
    for (QToolBar *toolBar : toolBars()) {
        toolBar->setVisible(shown);
    }
}

void WindowActions::toggleStatusBar()
{
    bool vis;
    if (m_statusbarAct->isChecked()) {
        vis = true;
    } else {
        vis = false;
    }
    m_window.statusBar()->setVisible(vis);
}

void WindowActions::toolChosen(Widget::Tool tool)
{
    // The eraser and select buttons show the eraser and the select tool chosen last.
    if (tool == Widget::Tool::ERASER || tool == Widget::Tool::STROKE_ERASER) {
        m_chosenEraserAct = toolAction(tool);
    }
    if (tool == Widget::Tool::SELECT || tool == Widget::Tool::RECT_SELECT) {
        m_selectToolButton->setDefaultAction(toolAction(tool));
    }
    if (isShape(tool)) {
        m_chosenShape = tool;
        m_shapeToolButton->setDefaultAction(toolAction(tool));
    }
}

void WindowActions::updateTabActions(int tabs)
{
    m_nextTabAct->setEnabled(tabs > 1);
    m_previousTabAct->setEnabled(tabs > 1);
}

void WindowActions::addTabMoves(QAction *toNewWindow, QAction *toWindow)
{
    m_fileMenu->insertActions(m_closeWindowAct, {toNewWindow, toWindow});
}

void WindowActions::canvasShown()
{
    QUndoStack &stack = canvas().editor().undoStack();
    if (!m_undoGroup.stacks().contains(&stack)) {
        m_undoGroup.addStack(&stack);
    }
    m_undoGroup.setActiveStack(&stack);
}

void WindowActions::updateToolActions()
{
    const Widget::Tool currentTool = canvas().currentTool();
    checkCurrent(m_toolActions, currentTool);
    QAction *shownEraserAct = currentTool == Widget::Tool::ERASER || currentTool == Widget::Tool::STROKE_ERASER ? toolAction(currentTool) : m_chosenEraserAct;
    if (m_eraserToolButton->defaultAction() != shownEraserAct) {
        m_eraserToolButton->setDefaultAction(shownEraserAct);
    }
}

void WindowActions::updatePenActions()
{
    const PenStyle pen = canvas().penStyle();
    checkCurrent(m_colorActions, pen.color);
    checkCurrent(m_widthActions, pen.width);
    checkCurrent(m_patternActions, pen.pattern);
    checkCurrent(m_cursorActions, canvas().penCursor());
    if (QAction *patternAction = actionOf(m_patternActions, pen.pattern)) {
        m_chosenPatternAct = patternAction;
        m_patternToolButton->setIcon(patternAction->icon());
        m_patternToolButton->setToolTip(patternAction->text());
    }
}

void WindowActions::updateEditActions()
{
    const bool selected = canvas().currentState() == Widget::State::SELECTED;
    for (QAction *action : {m_cutAct, m_copyAct, m_deleteAct, m_toTheBackAct, m_rotateAct, m_saveToPanelAct}) {
        action->setEnabled(selected);
    }
    const QMimeData *copied = QGuiApplication::clipboard()->mimeData();
    m_pasteAct->setEnabled(!Widget::clipboard().empty() || (copied && copied->hasFormat(QString::fromLatin1(QInkDoc::Clipboard::ElementsMime))));
}

void WindowActions::updatePageRemoveAction()
{
    // Widget::pageRemove() keeps the last page, so the button would do nothing.
    m_pageRemoveAct->setEnabled(canvas().editor().document().pages.size() > 1);
}

void WindowActions::updatePageDownAction()
{
    if (canvas().currentPage() == canvas().editor().document().pages.size() - 1) {
        m_pageDownAct->setIcon(Icons::bundled("go-down-add-page"));
        m_pageDownAct->setText(tr("Page Down (Add Page)"));
        m_pageDownAct->setStatusTip(tr("Page Down (add Page)"));
    } else {
        m_pageDownAct->setIcon(Icons::themed("go-down"));
        m_pageDownAct->setText(tr("Page Down"));
        m_pageDownAct->setStatusTip(tr("Page Down"));
    }
}

void WindowActions::updateViewActions()
{
    m_fullscreenAct->setChecked(m_window.isFullScreen());
    m_statusbarAct->setChecked(m_window.statusBar()->isVisible());
    m_snapToGridAct->setChecked(canvas().snappingToGrid());
    showRulerShown(canvas().rulerShown());
}

void WindowActions::showFullscreen(bool fullscreen)
{
    m_fullscreenAct->setChecked(fullscreen);
}

void WindowActions::showRulerShown(bool shown)
{
    m_rulerAct->setChecked(shown);
}

void WindowActions::snapToGrid()
{
    canvas().toggleSnapToGrid();
    m_snapToGridAct->setChecked(canvas().snappingToGrid());
}

void WindowActions::applyPenCursor(Widget::Cursor cursor)
{
    canvas().setPenCursor(cursor);
    checkCurrent(m_cursorActions, canvas().penCursor());
}

void WindowActions::applyPressure(bool enabled)
{
    canvas().setPressureEnabled(enabled);
    m_pressureAct->setChecked(enabled);
    emit toolDetailsChanged();
}

void WindowActions::applyShapeFill(int fill)
{
    // A value no choice has is no fill.
    QAction *chosen = m_fillActions.front();
    for (QAction *action : std::as_const(m_fillActions)) {
        if (action->data().toInt() == fill) {
            chosen = action;
        }
    }
    chosen->setChecked(true);
    canvas().setShapeFill(chosen->data().toInt());
    emit toolDetailsChanged();
}

void WindowActions::applyButtonAction(PenButtons::Button button, const PenButtons::Action &action)
{
    canvas().setButtonAction(button, action);
    checkCurrent(m_penButtonActions.at(static_cast<size_t>(button)), action);
}
