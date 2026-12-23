// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/appsettings.h"
#include "core/logging.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QStringList>

AppSettings::AppSettings()
    : QSettings(path(), QSettings::IniFormat)
{
}

QString AppSettings::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) + QStringLiteral("/QInk.conf");
}

QString AppSettings::mrWriterPath()
{
    const QFileInfo configFolder(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    return configFolder.path() + QStringLiteral("/MrWriter/MrWriter.conf");
}

void AppSettings::migrateFromMrWriter()
{
    if (QFileInfo::exists(mrWriterPath())) {
        QSettings old(mrWriterPath(), QSettings::IniFormat);
        migrateFrom(old);
        return;
    }
    // Where upstream MrWriter keeps its settings: ~/.config/unruhschuh/MrWriter.conf on Linux,
    // the registry on Windows, a property list on macOS.
    QSettings upstream(QStringLiteral("unruhschuh"), QStringLiteral("MrWriter"));
    migrateFrom(upstream);
}

void AppSettings::migrateFrom(QSettings &old)
{
    if (QFileInfo::exists(path())) {
        return;
    }

    // Its own keys alone: on macOS those of the whole system would come with them.
    old.setFallbacksEnabled(false);
    const QStringList keys = old.allKeys();
    if (keys.isEmpty()) {
        return;
    }

    AppSettings settings;
    for (const QString &key : keys) {
        settings.setValue(key, old.value(key));
    }
    settings.sync();
    if (settings.status() != QSettings::NoError) {
        qCWarning(lcUi) << "Could not copy the settings from" << old.fileName() << "to" << path();
        return; // keep the old settings
    }

    old.clear();
    old.sync();
    // Old settings in a file are in a folder of their own: remove both.
    const QFileInfo oldFile(old.fileName());
    if (oldFile.isFile()) {
        QFile::remove(oldFile.filePath());
        const QString folder = oldFile.dir().dirName();
        if (folder == QStringLiteral("unruhschuh") || folder == QStringLiteral("MrWriter")) {
            QDir().rmdir(oldFile.path()); // only removes it if empty
        }
    }
    qCInfo(lcUi) << "Moved the settings from" << old.fileName() << "to" << path();
}
