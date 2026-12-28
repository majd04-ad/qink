// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/pengestures.h"
#include "app/canvas/rulercontroller.h"
#include "app/canvas/tools/canvastools.h"
#include "app/canvas/viewscroller.h"
#include "app/canvas/widget.h"
#include "core/logging.h"

#include <QGuiApplication>
#include <QLineF>
#include <QScopeGuard>

#include <utility>

PenGestures::PenGestures(Widget &canvas, CanvasTools &tools, RulerController &ruler, ViewScroller &scroller, PointerInput &input)
    : m_canvas(canvas)
    , m_tools(tools)
    , m_ruler(ruler)
    , m_scroller(scroller)
    , m_input(input)
{
    m_holdTimer.setSingleShot(true);
    m_holdTimer.setInterval(600);
    connect(&m_holdTimer, &QTimer::timeout, this, &PenGestures::holdTimePassed);
}

void PenGestures::handle(const PointerEvent &event)
{
    using Phase = PointerEvent::Phase;
    const char *source = event.fromTablet ? "Tablet" : event.fromTouch ? "Touch" : "Mouse";
    qCDebug(lcInput) << source << static_cast<int>(event.phase) << "at" << event.pos << "pressure" << event.pressure << "button" << event.button << "buttons"
                     << event.buttons << "pointer" << event.pointerType;

    // The pen, the mouse or a tap landing stops a glide: it writes where the view is. With the
    // Hand tool it catches the glide, as a finger does (scrollGestureStarted).
    const auto stopGlideOnPress = qScopeGuard([this, press = event.phase == Phase::Press] {
        if (press && !m_scroller.isHandDragging()) {
            m_scroller.stop();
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

    if (!m_canvas.inputEnabled()) {
        // The text editor is open: lifting the pen ends editing.
        if (m_canvas.currentState() == CanvasState::TEXTING && event.phase == Phase::Release) {
            m_tools.text().finish();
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
        end();
    }
    // A stroke drawn along the ruler keeps to its edge; a press finds its own (start).
    const ToolEvent toolEvent = event.phase == Phase::Press ? rawEvent : m_ruler.onEdge(rawEvent);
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
                end();
            }
        }
        return;
    }

    if (event.phase == Phase::Press) {
        handlePress(event, toolEvent);
    }
}

Qt::KeyboardModifiers PenGestures::modifiersNow(bool ask)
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

void PenGestures::handlePress(const PointerEvent &event, const ToolEvent &toolEvent)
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
            m_canvas.disableInput();
            emit quickMenuAsked(event.pos);
            return;
        case PenButtons::Action::Kind::Undo:
            m_canvas.undo();
            return;
        case PenButtons::Action::Kind::Nothing:
            return;
        }
    }
    m_gestureButton = event.button;
    m_gestureFromTablet = event.fromTablet;
    start(toolEvent, lent);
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

bool PenGestures::isWriting() const
{
    return m_tools.isWritingTool(m_gestureTool);
}

void PenGestures::start(const ToolEvent &toolEvent, std::optional<Tool> lent)
{
    m_canvas.prepareForGesture();
    const Tool tool = lent.value_or(m_currentTool);

    // With any tool but the hand, the selection shown is moved, rotated or resized by the part the
    // pen goes down on, and let go when the pen goes down elsewhere.
    if (m_canvas.currentState() == CanvasState::SELECTED && tool != Tool::HAND) {
        if (m_tools.selectionTransform().grabZoneAt(toolEvent.pos) != QInkDoc::Selection::GrabZone::None) {
            m_gestureTool = &m_tools.selectionTransform();
            m_gestureTool->press(toolEvent);
            return;
        }
        m_canvas.letGoSelection();
        m_canvas.updateCanvas();
    }

    if (lent) {
        lendTool(*lent);
    }
    m_gestureTool = m_tools.tool(tool);
    // The pen and the highlighter put down near an edge of the ruler draw along it; nothing else
    // does, and nothing that starts further from it.
    m_ruler.leaveEdge();
    if (isWriting()) {
        m_ruler.takeEdge(toolEvent.pos);
    }
    m_lastToolEvent = m_ruler.onEdge(toolEvent);
    m_gestureTool->press(m_lastToolEvent);
}

void PenGestures::end()
{
    noHold();
    m_ruler.leaveEdge();
    if (m_gestureTool) {
        std::exchange(m_gestureTool, nullptr)->release(m_lastToolEvent);
        stopLendingTool();
        emit settled();
    }
}

void PenGestures::penLeft()
{
    m_input.penLeft();
    const bool lending = m_lendingButton != Qt::NoButton;
    m_lendingButton = Qt::NoButton;
    if (m_gestureTool && m_gestureFromTablet) {
        end();
    } else if (lending && !m_gestureTool) {
        stopLendingTool();
    }
}

void PenGestures::noHold()
{
    m_holdTimer.stop();
    m_heldStill = false;
}

void PenGestures::holdTimePassed()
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

void PenGestures::pressAndHold()
{
    noHold();
    if (!m_gestureTool) {
        return;
    }
    std::exchange(m_gestureTool, nullptr)->cancel(m_lastToolEvent);
    m_ruler.leaveEdge();
    stopLendingTool();
    emit settled();
    const PenButtons::Action action = buttonAction(PenButtons::Button::PressAndHold);
    switch (action.kind) {
    case PenButtons::Action::Kind::LendTool:
        // The lent tool's gesture goes on from where the pen is, until it lifts.
        start(m_lastRawToolEvent, action.tool);
        break;
    case PenButtons::Action::Kind::QuickMenu:
        m_canvas.disableInput();
        emit quickMenuAsked(m_holdPos);
        break;
    case PenButtons::Action::Kind::Undo:
        m_canvas.undo();
        break;
    case PenButtons::Action::Kind::Nothing:
        break;
    }
}

void PenGestures::lendTool(Tool tool)
{
    m_lentTool = tool;
    emit toolChanged();
}

void PenGestures::stopLendingTool()
{
    // While a side button held in the air lends the tool, it stays lent.
    if (m_lentTool && m_lendingButton == Qt::NoButton) {
        m_lentTool.reset();
        emit toolChanged();
    }
}

void PenGestures::aboutToZoom()
{
    m_gestureTool->aboutToZoom();
    noHold(); // what the pen drew is in the document now: a hold would leave it
}

CanvasTool *PenGestures::tool() const
{
    return m_gestureTool;
}

bool PenGestures::isUnderway() const
{
    return m_gestureTool != nullptr;
}

Tool PenGestures::chosenTool() const
{
    return m_currentTool;
}

void PenGestures::chooseTool(Tool tool)
{
    m_currentTool = tool;
}

Tool PenGestures::currentTool() const
{
    return m_lentTool.value_or(m_currentTool);
}

void PenGestures::setButtonAction(PenButtons::Button button, const PenButtons::Action &action)
{
    m_buttonActions.at(static_cast<size_t>(button)) = action;
}

PenButtons::Action PenGestures::buttonAction(PenButtons::Button button) const
{
    return m_buttonActions.at(static_cast<size_t>(button));
}

void PenGestures::setPressureEnabled(bool enabled)
{
    m_pressureEnabled = enabled;
}

bool PenGestures::pressureEnabled() const
{
    return m_pressureEnabled;
}
