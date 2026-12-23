// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FAILEDWRITES_H
#define FAILEDWRITES_H

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QString>
#include <QTemporaryDir>

#ifndef Q_OS_WIN
#include <csignal>
#include <sys/resource.h>
#endif

// Whether files can be made in a folder set read-only: for root they can, whatever the folder's
// permissions say, so a test that relies on them has nothing to test.
inline bool canWriteInto(const QString &folder)
{
    QFile probe(folder + QStringLiteral("/probe"));
    if (!probe.open(QIODevice::WriteOnly)) {
        return false;
    }
    probe.remove();
    return true;
}

#ifndef Q_OS_WIN
// While it lives, no file can grow past a number of bytes: a write stops part way, as on a full
// disk, for root as well, and without a device such as /dev/full, which a save run as root would
// replace with a file.
class FileSizeLimit
{
public:
    explicit FileSizeLimit(rlim_t bytes)
        : m_handler(std::signal(SIGXFSZ, SIG_IGN)) // the write fails instead of ending the program
    {
        m_set = getrlimit(RLIMIT_FSIZE, &m_before) == 0;
        rlimit limited = m_before;
        limited.rlim_cur = bytes;
        m_set = m_set && setrlimit(RLIMIT_FSIZE, &limited) == 0;
    }
    ~FileSizeLimit()
    {
        if (m_set) {
            setrlimit(RLIMIT_FSIZE, &m_before);
        }
        std::signal(SIGXFSZ, m_handler);
    }
    FileSizeLimit(const FileSizeLimit &) = delete;
    FileSizeLimit &operator=(const FileSizeLimit &) = delete;

    bool isSet() const
    {
        return m_set;
    }

private:
    void (*m_handler)(int);
    rlimit m_before{};
    bool m_set = false;
};

// A folder in which no file can be made, holding one that can be written.
class LockedFolder
{
public:
    explicit LockedFolder(const QByteArray &content)
        : m_path(m_dir.filePath(QStringLiteral("locked")))
    {
        m_ready = QDir().mkpath(m_path) && write(content) && QFile::setPermissions(m_path, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    }
    ~LockedFolder()
    {
        QFile::setPermissions(m_path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }
    LockedFolder(const LockedFolder &) = delete;
    LockedFolder &operator=(const LockedFolder &) = delete;

    bool isReady() const
    {
        return m_ready;
    }
    QString path() const
    {
        return m_path;
    }
    QString file() const
    {
        return m_path + QStringLiteral("/notes.qink");
    }

private:
    bool write(const QByteArray &content) const
    {
        QFile made(file());
        return made.open(QIODevice::WriteOnly) && made.write(content) == content.size();
    }

    QTemporaryDir m_dir;
    QString m_path;
    bool m_ready = false;
};
#endif

#endif // FAILEDWRITES_H
