// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/quickmenu.h"
#include "app/canvas/widget.h"
#include "app/ui/icons.h"
#include "app/ui/mainwindow.h"
#include "core/formats/qinkdoc.h"
#include "core/logging.h"
#include "ui_quickmenu.h"

QuickMenu::QuickMenu(QWidget *parent)
    : QWidget(parent, Qt::Popup)
    , ui(new Ui::QuickMenu)
{
    qCDebug(lcUi) << "Quick menu created";
    ui->setupUi(this);
    for (const auto &[button, color] : colorButtons()) {
        button->setIcon(Icons::colorSwatch(color));
    }
    elapsedTimer.start();
}

// Here, where Ui::QuickMenu is complete.
QuickMenu::~QuickMenu() = default;

void QuickMenu::showActions(const MainWindow &mainWindow)
{
    for (const auto &[button, tool] : toolButtons()) {
        button->setIcon(mainWindow.toolAction(tool)->icon());
    }

    // These follow whether their actions are enabled, as Undo is after the last step is undone.
    const MainWindow::QuickMenuActions actions = mainWindow.quickMenuActions();
    const std::pair<QToolButton *, QAction *> actionButtons[] = {{ui->undoButton, actions.undo},
                                                                 {ui->redoButton, actions.redo},
                                                                 {ui->cutButton, actions.cut},
                                                                 {ui->copyButton, actions.copy},
                                                                 {ui->pasteButton, actions.paste},
                                                                 {ui->deleteButton, actions.deleteSelection},
                                                                 {ui->showGridButton, actions.showGrid},
                                                                 {ui->snapToGridButton, actions.snapToGrid},
                                                                 {ui->fullscreenButton, actions.fullscreen},
                                                                 {ui->pressureButton, actions.pressure}};
    for (const auto &[button, action] : actionButtons) {
        button->setIcon(action->icon());
        button->setEnabled(action->isEnabled());
        connect(action, &QAction::enabledChanged, button, &QWidget::setEnabled);
    }
}

QPoint QuickMenu::anchor() const
{
    return ui->penButton->mapTo(this, QRectF(ui->penButton->rect()).center().toPoint());
}

std::vector<std::pair<QToolButton *, Widget::Tool>> QuickMenu::toolButtons() const
{
    return {{ui->penButton, Widget::Tool::PEN},
            {ui->highlighterButton, Widget::Tool::HIGHLIGHTER},
            {ui->rulerButton, Widget::Tool::RULER},
            {ui->circleButton, Widget::Tool::CIRCLE},
            {ui->rectButton, Widget::Tool::RECT},
            {ui->textButton, Widget::Tool::TEXT},
            {ui->eraserButton, Widget::Tool::ERASER},
            {ui->strokeEraserButton, Widget::Tool::STROKE_ERASER},
            {ui->selectButton, Widget::Tool::SELECT},
            {ui->rectSelectButton, Widget::Tool::RECT_SELECT},
            {ui->handButton, Widget::Tool::HAND}};
}

std::vector<std::pair<QToolButton *, QColor>> QuickMenu::colorButtons() const
{
    return {{ui->blackButton, QInkDoc::black},
            {ui->redButton, QInkDoc::red},
            {ui->greenButton, QInkDoc::green},
            {ui->blueButton, QInkDoc::blue},
            {ui->grayButton, QInkDoc::gray},
            {ui->lightblueButton, QInkDoc::lightblue}};
}

void QuickMenu::setupSignalsAndSlots(MainWindow *mainWindow)
{
    if (mainWindow) {
        showActions(*mainWindow);

        for (const auto &[button, tool] : toolButtons()) {
            connect(button, &QAbstractButton::clicked, mainWindow, [mainWindow, tool] {
                mainWindow->setTool(tool);
            });
            connect(button, &QAbstractButton::clicked, mainWindow, &MainWindow::letGoSelection);
            connect(button, &QAbstractButton::clicked, this, &QuickMenu::close);
            button->setChecked(mainWindow->currentTool() == tool);
        }

        for (const auto &[button, color] : colorButtons()) {
            connect(button, &QAbstractButton::clicked, mainWindow, [mainWindow, color] {
                mainWindow->setPenColor(color);
            });
            connect(button, &QAbstractButton::clicked, this, &QuickMenu::close);
            button->setChecked(mainWindow->currentColor() == color);
        }

        // copy paste cut buttons
        connect(ui->copyButton, &QAbstractButton::clicked, mainWindow, &MainWindow::copy);
        connect(ui->copyButton, &QAbstractButton::clicked, this, &QuickMenu::close);

        connect(ui->pasteButton, &QAbstractButton::clicked, mainWindow, &MainWindow::paste);
        connect(ui->pasteButton, &QAbstractButton::clicked, this, &QuickMenu::close);

        connect(ui->cutButton, &QAbstractButton::clicked, mainWindow, &MainWindow::cut);
        connect(ui->cutButton, &QAbstractButton::clicked, this, &QuickMenu::close);

        connect(ui->deleteButton, &QAbstractButton::clicked, mainWindow, &MainWindow::deleteSlot);
        connect(ui->deleteButton, &QAbstractButton::clicked, this, &QuickMenu::close);

        // undo redo buttons
        connect(ui->undoButton, &QAbstractButton::clicked, mainWindow, &MainWindow::undo);
        connect(ui->redoButton, &QAbstractButton::clicked, mainWindow, &MainWindow::redo);

        // grid buttons
        connect(ui->showGridButton, &QAbstractButton::clicked, mainWindow, &MainWindow::showGrid);
        connect(ui->snapToGridButton, &QAbstractButton::clicked, mainWindow, &MainWindow::snapToGrid);

        // pen pressure: the button switches the window's action and shows its state
        QAction *pressure = mainWindow->quickMenuActions().pressure;
        connect(ui->pressureButton, &QAbstractButton::clicked, pressure, &QAction::trigger);
        connect(pressure, &QAction::toggled, ui->pressureButton, &QAbstractButton::setChecked);
        ui->pressureButton->setChecked(pressure->isChecked());

        // other buttons
        connect(ui->fullscreenButton, &QAbstractButton::clicked, mainWindow, &MainWindow::fullscreen);
        connect(ui->fullscreenButton, &QAbstractButton::clicked, this, &QuickMenu::close);

        // close event
        connect(this, &QuickMenu::closed, mainWindow, &MainWindow::quickmenuClose);

        ui->showGridButton->setChecked(mainWindow->showingGrid());
        ui->snapToGridButton->setChecked(mainWindow->snappingToGrid());

        ui->fullscreenButton->setChecked(mainWindow->isFullScreen());
    }
}

void QuickMenu::enterEvent(QEnterEvent *event)
{
    (void)event;
}

void QuickMenu::leaveEvent(QEvent *event)
{
    qCDebug(lcUi) << "Pointer left the quick menu";
    (void)event;
    // On Linux, leaveEvent is triggered immediately when using a wacom pen.
    // Waiting for 300 ms before reacting to leaveEvent seems to prevent this.
    if (elapsedTimer.elapsed() > 300) {
        close();
    }
}

void QuickMenu::closeEvent(QCloseEvent *event)
{
    QWidget::closeEvent(event);
    emit closed();
}

void QuickMenu::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::ActivationChange) {
        if (this->isActiveWindow()) {
            // widget is now active
        } else {
            // widget is now inactive
            close();
        }
    }
}
