// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef PENBUTTONS_H
#define PENBUTTONS_H

#include "app/canvas/tools/canvastool.h"

#include <QSettings>
#include <QString>
#include <QStringView>

#include <optional>

// What the pen's eraser end, its side buttons and a press and hold of its tip do, as chosen in
// Tools › Pen Buttons. The mouse's right and middle buttons follow the first and second side buttons.
namespace PenButtons
{

enum class Button {
    EraserEnd,
    First, // Qt's right button
    Second, // Qt's middle button
    PressAndHold
};

struct Action {
    enum class Kind {
        LendTool, // the tool, for as long as the button is held
        QuickMenu,
        Undo,
        Nothing
    };
    Kind kind = Kind::Nothing;
    Tool tool = Tool::PEN; // for LendTool only
    bool operator==(const Action &) const = default;
};

// Today's behaviour: the eraser end lends the eraser, the first button opens the quick menu, the
// second lends the hand; a press and hold opens the quick menu.
Action defaultAction(Button button);

// Whether a pen button can lend this tool: every tool but the polygon.
bool canLend(Tool tool);

// "tool:<key>", "quickmenu", "undo" or "nothing". The tools' keys are fixed lower-case names, such
// as "pen", "stroke-eraser" or "hand", which the settings file keeps whatever the tools' order.
QString toText(const Action &action);
std::optional<Action> fromText(QStringView text);

// The settings key of a button, such as "penButtons/first".
QString settingsKey(Button button);

// The button's action from the settings: its default where there is none, or one this QInk does
// not know.
Action load(const QSettings &settings, Button button);
void save(QSettings &settings, Button button, const Action &action);

}

#endif // PENBUTTONS_H
