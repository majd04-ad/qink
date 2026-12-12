// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/canvas/tools/handtool.h"
#include "core/logging.h"

HandTool::HandTool(ToolHost &host)
    : m_host(host)
{
}

void HandTool::press(const ToolEvent &event)
{
    m_previousPos = event.pos;
    m_host.scrollGestureStarted();
}

void HandTool::move(const ToolEvent &event)
{
    // The canvas moves with the pen, so the pen's next position is on the moved canvas.
    const QPoint delta(static_cast<int>(event.pos.x() - m_previousPos.x()), static_cast<int>(event.pos.y() - m_previousPos.y()));
    m_host.scrollBy(-delta);
    qCDebug(lcInput) << "Hand tool scrolls by" << delta;
    m_previousPos = event.pos - QPointF(delta);
}

void HandTool::release(const ToolEvent &event)
{
    Q_UNUSED(event)
    m_host.scrollGestureEnded();
}
