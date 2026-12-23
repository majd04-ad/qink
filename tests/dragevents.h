// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DRAGEVENTS_H
#define DRAGEVENTS_H

#include <QDragEnterEvent>
#include <QMimeData>

#include <memory>
#include <type_traits>

// A drag of the data entering a widget at a position. Newer Qt takes the position as QPointF and
// deprecates the QPoint constructor, which older Qt (as on CI) has alone.
template<typename Event = QDragEnterEvent>
std::unique_ptr<Event> dragEnter(QPointF pos, const QMimeData *data)
{
    if constexpr (std::is_constructible_v<Event, QPointF, Qt::DropActions, const QMimeData *, Qt::MouseButtons, Qt::KeyboardModifiers>) {
        return std::make_unique<Event>(pos, Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
    } else {
        return std::make_unique<Event>(pos.toPoint(), Qt::CopyAction, data, Qt::LeftButton, Qt::NoModifier);
    }
}

#endif // DRAGEVENTS_H
