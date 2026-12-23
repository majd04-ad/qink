// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef FAILEDWRITES_H
#define FAILEDWRITES_H

#include <QFile>
#include <QString>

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
#endif

#endif // FAILEDWRITES_H
