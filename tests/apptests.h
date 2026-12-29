// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

// What the tests of QInk's canvas and windows start with.

#ifndef APPTESTS_H
#define APPTESTS_H

#include "app/appsettings.h"
#include "app/canvas/pagedrawqueue.h"
#include "core/formats/recovery.h"

#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>

// Once, before a program's first test.
inline void prepareAppTests()
{
    // Keeps settings away from the user's real configuration.
    QStandardPaths::setTestModeEnabled(true);
    // Recovery copies of the windows made here go into a folder of this run's own.
    static QTemporaryDir recovery;
    QInkDoc::Recovery::setDefaultFolder(recovery.path());
    // Pages drawn at once when asked for, as these tests look at them straight after: drawing
    // them on worker threads is tested in tst_drawing.
    PageDrawQueue::setThreaded(false);
}

// Before each test of a program that works with these settings: they are those a new user has,
// whatever an earlier test or run left.
inline void settingsOfANewUser()
{
    AppSettings().remove(QStringLiteral("pressure"));
    AppSettings().remove(QStringLiteral("realSizeCalibration"));
}

#endif // APPTESTS_H
