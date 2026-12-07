// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/penproximity.h"
#include "core/logging.h"

#include <QCoreApplication>
#include <QEvent>

PenProximity *PenProximity::watch()
{
    static PenProximity *watcher = nullptr;
    if (!watcher) {
        watcher = new PenProximity(qApp); // deleted along with the application object
        qApp->installEventFilter(watcher);
    }
    return watcher;
}

bool PenProximity::isNear()
{
    return s_near;
}

bool PenProximity::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::TabletEnterProximity) {
        s_near = true;
        qCDebug(lcInput) << "Tablet pen entered proximity";
        emit entered();
    } else if (event->type() == QEvent::TabletLeaveProximity) {
        s_near = false;
        qCDebug(lcInput) << "Tablet pen left proximity";
        emit left();
    }
    return QObject::eventFilter(watched, event);
}
