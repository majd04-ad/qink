// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef BACKGROUNDOPEN_H
#define BACKGROUNDOPEN_H

#include "core/formats/loadprogress.h"
#include "core/formats/pdfreader.h"

#include <QString>

#include <functional>

class QWidget;

// Reads a file on a thread of its own while the window stays painted. After ShowAfterMilliseconds,
// or before a password is asked, an application-modal progress dialog shows "Opening <name>…"
// with Cancel, for at least ShowAtLeastMilliseconds. Passwords, and whether to open a very large
// document (SizeLimit), are asked on the main thread.
class BackgroundOpen
{
public:
    using Read = std::function<bool(QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &)>;

    BackgroundOpen(QWidget *window, const QString &name);
    // Runs read and returns its result once the thread has ended; events are handled meanwhile. If
    // the application quits meanwhile, the reading is cancelled.
    bool run(const QInkDoc::Pdf::PasswordPrompt &prompt, const Read &read);
    void cancel();
    bool cancelled() const;
    // The reading's progress: whether it stopped for the document's size, and the size measured.
    const QInkDoc::LoadProgress &progress() const;

    static constexpr int ShowAfterMilliseconds = 500;
    static constexpr int ShowAtLeastMilliseconds = 300;

private:
    QWidget *m_window;
    QString m_name;
    QInkDoc::LoadProgress m_progress;
};

#endif // BACKGROUNDOPEN_H
