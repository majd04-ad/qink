// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/tabletapplication.h"
#include "app/appsettings.h"
#include "app/ui/mainwindow.h"
#include "core/logging.h"
#include "version.h"
#include <QFileOpenEvent>

TabletApplication::TabletApplication(int &argc, char **argv)
    : QApplication(argc, argv)
{
    // No organization name, so that QInk's folders are named after it alone (for example
    // ~/.config/QInk). Settings go through AppSettings.
    QCoreApplication::setApplicationName(QStringLiteral("QInk"));
    // Names the desktop entry (artwork/io.github.majd04_ad.QInk.desktop), which Wayland uses as the
    // app ID to match windows to QInk's name and icon.
    QGuiApplication::setDesktopFileName(QStringLiteral("io.github.majd04_ad.QInk"));
    QCoreApplication::setApplicationVersion(QStringLiteral(DISPLAY_VERSION));
    AppSettings::migrateFromMrWriter();
}

bool TabletApplication::event(QEvent *event)
{
    if (event->type() == QEvent::FileOpen) {
        MainWindow::openFromSystem(static_cast<QFileOpenEvent *>(event)->file());
    }

    return QApplication::event(event);
}

void TabletApplication::exit()
{
    qCDebug(lcUi) << "Exit requested with" << mainWindows.length() << "windows open";

    while (mainWindows.length() > 0) {
        if (mainWindows.last()->close() == false) {
            return;
        }
    }
}
