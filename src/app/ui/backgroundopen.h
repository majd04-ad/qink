// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef BACKGROUNDOPEN_H
#define BACKGROUNDOPEN_H

#include "core/formats/loadprogress.h"
#include "core/formats/pdfreader.h"

#include <QString>

#include <functional>

class QWidget;

// Reads a file, or writes an export, on a thread of its own while the window stays painted. After
// ShowAfterMilliseconds, or before a password is asked, an application-modal progress dialog shows
// "Opening <name>…" (or "Exporting <name>…") with Cancel, for at least ShowAtLeastMilliseconds; where stopping after a Cancel takes as long,
// "Stopping…". Passwords, and whether to open a very large
// document (SizeLimit), are asked on the main thread.
class BackgroundOpen
{
public:
    using Read = std::function<bool(QInkDoc::LoadProgress &, const QInkDoc::Pdf::PasswordPrompt &)>;

    // What the thread does, as the dialog says it.
    enum class Purpose {
        Open,
        Export
    };

    BackgroundOpen(QWidget *window, const QString &name, Purpose purpose = Purpose::Open);
    // Runs read and returns its result once the thread has ended; events are handled meanwhile. If
    // the application quits meanwhile, the reading is cancelled.
    bool run(const QInkDoc::Pdf::PasswordPrompt &prompt, const Read &read);
    void cancel();
    // Whether Cancel stopped it. An export that ended written all the same, Cancel coming too late
    // to stop it, was not: its files are there. An open cancelled opens nothing, whatever was read.
    bool cancelled() const;
    // Whether it stopped because there was not enough memory for it. It wrote or opened nothing.
    bool outOfMemory() const;
    // The reading's progress: whether it stopped for the document's size, and the size measured.
    const QInkDoc::LoadProgress &progress() const;

    static constexpr int ShowAfterMilliseconds = 500;
    static constexpr int ShowAtLeastMilliseconds = 300;

private:
    QWidget *m_window;
    QString m_name;
    Purpose m_purpose;
    bool m_written = false;
    bool m_outOfMemory = false;
    QInkDoc::LoadProgress m_progress;
};

#endif // BACKGROUNDOPEN_H
