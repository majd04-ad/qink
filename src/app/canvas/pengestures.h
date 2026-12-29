// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PENGESTURES_H
#define PENGESTURES_H

#include "app/canvas/tools/canvastool.h"
#include "app/input/penbuttons.h"
#include "app/input/pointerinput.h"

#include <QElapsedTimer>
#include <QObject>
#include <QPointF>
#include <QTimer>

#include <array>
#include <optional>

class CanvasTools;
class RulerController;
class ViewScroller;
class Widget;

// What the pen, its eraser end and the mouse do on the canvas. A gesture, from pen down to pen up,
// goes to one tool: the one chosen, or one lent by a pen button, the eraser end or a press and hold.
// Which events are the pen's or the mouse's is the canvas's to say.
class PenGestures : public QObject
{
    Q_OBJECT

public:
    PenGestures(Widget &canvas, CanvasTools &tools, RulerController &ruler, ViewScroller &scroller, PointerInput &input);

    // A press, move or release: the current tool's work, or what its button is mapped to.
    void handle(const PointerEvent &event);
    // Ends the gesture under way, if any, where the pen was last seen.
    void end();
    // The pen left the screen: a gesture of its still under way ends where it was last seen, as
    // the release of a button held while it left never comes.
    void penLeft();
    // The canvas is about to zoom while a gesture is under way.
    void aboutToZoom();

    // The tool of the gesture under way; none between gestures.
    CanvasTool *tool() const;
    bool isUnderway() const;

    // The tool chosen, whatever a pen button lends meanwhile. Choosing one tells no one: the canvas does.
    Tool chosenTool() const;
    void chooseTool(Tool tool);
    // The tool in use: the one lent, or else the one chosen.
    Tool currentTool() const;

    // A pen button lends a tool: the canvas and the main window show
    // it until the gesture ends, and then the chosen tool again.
    void lendTool(Tool tool);
    void stopLendingTool();

    // What the eraser end, the side buttons and a press and hold do.
    void setButtonAction(PenButtons::Button button, const PenButtons::Action &action);
    PenButtons::Action buttonAction(PenButtons::Button button) const;

    // Whether the pen's pressure sets the width of what it draws.
    void setPressureEnabled(bool enabled);
    bool pressureEnabled() const;

signals:
    // A tool was lent or given back.
    void toolChanged();
    // The quick menu is to open where the pen is, on the canvas.
    void quickMenuAsked(QPointF pos);
    // A gesture ended.
    void settled();

private:
    friend struct TestAccess; // tests wait for the hold timer, and check where the tool was last

    // A press with no gesture going on: does what its button is mapped to, or starts a gesture.
    void handlePress(const PointerEvent &event, const ToolEvent &toolEvent);
    // The modifier keys held, asked of the system if ask, else at most as often as it takes to
    // follow them during a gesture.
    Qt::KeyboardModifiers modifiersNow(bool ask);
    // Starts a gesture with the tool lent, or else the current tool, and presses it.
    void start(const ToolEvent &toolEvent, std::optional<Tool> lent);
    // The pen tip was held still for as long as a hold takes.
    void holdTimePassed();
    // The pen tip was held still: the gesture is dropped, and Press and Hold's action done.
    void pressAndHold();
    bool isWriting() const; // the gesture going on is the pen's or the highlighter's
    void noHold(); // the gesture going on is none, or none any more
    Widget &m_canvas;
    CanvasTools &m_tools;
    RulerController &m_ruler;
    ViewScroller &m_scroller;
    PointerInput &m_input;

    // Press and hold: started when the pen tip lands, stopped when it moves away or lifts.
    QTimer m_holdTimer;
    bool m_heldStill = false; // long enough, and not moved since: lifting it is what Press and Hold does
    QPointF m_holdPos; // where the pen tip landed

    Qt::KeyboardModifiers m_modifiers;
    Qt::KeyboardModifiers m_knownModifiers; // what Qt knew of them when the system was asked
    QElapsedTimer m_modifiersAsked;

    Tool m_currentTool = Tool::PEN;
    std::optional<Tool> m_lentTool;
    std::array<PenButtons::Action, 4> m_buttonActions{PenButtons::defaultAction(PenButtons::Button::EraserEnd),
                                                      PenButtons::defaultAction(PenButtons::Button::First),
                                                      PenButtons::defaultAction(PenButtons::Button::Second),
                                                      PenButtons::defaultAction(PenButtons::Button::PressAndHold)};
    // The tool the gesture going on (pen down to pen up) goes to.
    CanvasTool *m_gestureTool = nullptr;
    Qt::MouseButton m_gestureButton = Qt::NoButton;
    bool m_gestureFromTablet = false;
    // The side button held with the pen in the air that lends the tool, for the tip to use until
    // the button is let go.
    Qt::MouseButton m_lendingButton = Qt::NoButton;
    ToolEvent m_lastToolEvent;
    // The same where the pen really is, before the ruler's edge took it: what a tool press and hold
    // lends starts from.
    ToolEvent m_lastRawToolEvent;

    qreal m_minWidthMultiplier = 0.0;
    qreal m_maxWidthMultiplier = 1.25;
    bool m_pressureEnabled = true;
};

#endif // PENGESTURES_H
