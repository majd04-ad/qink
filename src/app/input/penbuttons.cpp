// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/penbuttons.h"

#include <algorithm>
#include <array>
#include <utility>

namespace PenButtons
{

namespace
{

constexpr std::array<std::pair<Tool, const char *>, 18> ToolKeys{{
    {Tool::PEN, "pen"},
    {Tool::HIGHLIGHTER, "highlighter"},
    {Tool::LINE, "ruler"}, // the Line was the Ruler: settings keep its name
    {Tool::ARROW, "arrow"},
    {Tool::DOUBLE_ARROW, "double-arrow"},
    {Tool::RECT, "rect"},
    {Tool::SQUARE, "square"},
    {Tool::ELLIPSE, "ellipse"},
    {Tool::CIRCLE, "circle"},
    {Tool::TRIANGLE, "triangle"},
    {Tool::RIGHT_TRIANGLE, "right-triangle"},
    {Tool::AXES, "axes"},
    {Tool::TEXT, "text"},
    {Tool::ERASER, "eraser"},
    {Tool::STROKE_ERASER, "stroke-eraser"},
    {Tool::SELECT, "select"},
    {Tool::RECT_SELECT, "rect-select"},
    {Tool::HAND, "hand"},
}};

const QLatin1StringView ToolPrefix("tool:");

}

Action defaultAction(Button button)
{
    switch (button) {
    case Button::EraserEnd:
        return {Action::Kind::LendTool, Tool::ERASER};
    case Button::First:
    case Button::PressAndHold:
        return {Action::Kind::QuickMenu};
    case Button::Second:
        return {Action::Kind::LendTool, Tool::HAND};
    }
    return {};
}

bool canLend(Tool tool)
{
    // The polygon keeps its corners between taps for the chosen tool only, so no button lends it.
    return std::any_of(ToolKeys.begin(), ToolKeys.end(), [tool](const auto &entry) {
        return entry.first == tool;
    });
}

QString toText(const Action &action)
{
    switch (action.kind) {
    case Action::Kind::LendTool:
        for (const auto &[tool, key] : ToolKeys) {
            if (tool == action.tool) {
                return ToolPrefix + QLatin1StringView(key);
            }
        }
        break;
    case Action::Kind::QuickMenu:
        return QStringLiteral("quickmenu");
    case Action::Kind::Undo:
        return QStringLiteral("undo");
    case Action::Kind::Nothing:
        break;
    }
    return QStringLiteral("nothing");
}

std::optional<Action> fromText(QStringView text)
{
    if (text.startsWith(ToolPrefix)) {
        const QStringView key = text.sliced(ToolPrefix.size());
        for (const auto &[tool, toolKey] : ToolKeys) {
            if (key == QLatin1StringView(toolKey)) {
                return Action{Action::Kind::LendTool, tool};
            }
        }
        return std::nullopt;
    }
    if (text == QLatin1StringView("quickmenu")) {
        return Action{Action::Kind::QuickMenu};
    }
    if (text == QLatin1StringView("undo")) {
        return Action{Action::Kind::Undo};
    }
    if (text == QLatin1StringView("nothing")) {
        return Action{Action::Kind::Nothing};
    }
    return std::nullopt;
}

QString settingsKey(Button button)
{
    switch (button) {
    case Button::EraserEnd:
        return QStringLiteral("penButtons/eraserEnd");
    case Button::First:
        return QStringLiteral("penButtons/first");
    case Button::Second:
        return QStringLiteral("penButtons/second");
    case Button::PressAndHold:
        return QStringLiteral("penButtons/pressAndHold");
    }
    return {};
}

Action load(const QSettings &settings, Button button)
{
    return fromText(settings.value(settingsKey(button)).toString()).value_or(defaultAction(button));
}

void save(QSettings &settings, Button button, const Action &action)
{
    settings.setValue(settingsKey(button), toText(action));
}

}
