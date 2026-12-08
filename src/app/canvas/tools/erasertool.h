// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef ERASERTOOL_H
#define ERASERTOOL_H

#include "app/canvas/tools/canvastool.h"

// Erases strokes under a square around the pen. The eraser cuts out the part of a stroke under
// it; the stroke eraser removes every stroke it touches whole. Shift swaps the two. One eraser
// stroke is one undo step.
class EraserTool : public CanvasTool
{
public:
    enum class Mode {
        Cut, // the eraser
        WholeStrokes // the stroke eraser
    };

    EraserTool(ToolHost &host, Mode mode);

    void press(const ToolEvent &event) override;
    void move(const ToolEvent &event) override;
    void release(const ToolEvent &event) override;

    // Whether the eraser is down.
    bool isErasing() const;

private:
    void erase(QPointF mousePos, bool wholeStrokes);
    // Pushes a removal of this eraser stroke onto the undo stack, in its undo group, which the
    // first one opens: an eraser stroke that erases nothing is no undo step.
    void push(QUndoCommand *command);
    bool wholeStrokes(const ToolEvent &event) const;

    ToolHost &m_host;
    Mode m_mode;
    // Whether an eraser stroke is going on.
    bool m_erasing = false;
    // Whether it opened its undo group, which is closed when the pen is lifted.
    bool m_groupOpen = false;
};

#endif // ERASERTOOL_H
