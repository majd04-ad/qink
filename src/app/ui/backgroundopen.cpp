// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/backgroundopen.h"

#include <QCoreApplication>
#include <QEventLoop>
#include <QProgressDialog>
#include <QThread>
#include <QWidget>

#include <memory>

BackgroundOpen::BackgroundOpen(QWidget *window, const QString &name)
    : m_window(window)
    , m_name(name)
{
}

bool BackgroundOpen::run(const QInkDoc::Pdf::PasswordPrompt &prompt, const Read &read)
{
    // Shown only if reading lasts: the dialog shows itself after its minimum duration.
    QProgressDialog dialog(QCoreApplication::translate("BackgroundOpen", "Opening %1…").arg(m_name),
                           QCoreApplication::translate("BackgroundOpen", "Cancel"),
                           0,
                           100,
                           m_window);
    dialog.setWindowModality(Qt::WindowModal);
    dialog.setMinimumDuration(ShowAfterMilliseconds);
    dialog.setAutoClose(false);
    dialog.setAutoReset(false);
    dialog.setValue(0);
    QObject::connect(&dialog, &QProgressDialog::canceled, &dialog, [this] {
        cancel();
    });
    m_progress.onPercent = [&dialog](int percent) {
        QMetaObject::invokeMethod(
            &dialog,
            [&dialog, percent] {
                dialog.setValue(percent);
            },
            Qt::QueuedConnection);
    };
    // Asked where the windows are, the reading thread waiting for the answer.
    QObject *mainThread = m_window ? static_cast<QObject *>(m_window) : QCoreApplication::instance();
    const QInkDoc::Pdf::PasswordPrompt askOnMainThread = [&prompt, mainThread](const QString &pdfName, bool retry) {
        std::optional<QByteArray> answer;
        if (prompt) {
            QMetaObject::invokeMethod(
                mainThread,
                [&] {
                    answer = prompt(pdfName, retry);
                },
                Qt::BlockingQueuedConnection);
        }
        return answer;
    };

    bool result = false;
    const std::unique_ptr<QThread> thread(QThread::create([&] {
        result = read(m_progress, askOnMainThread);
    }));
    QEventLoop loop;
    // Queued: the loop ends even if reading ends before it starts.
    QObject::connect(thread.get(), &QThread::finished, &loop, &QEventLoop::quit, Qt::QueuedConnection);
    thread->start();
    loop.exec();
    thread->wait();
    m_progress.onPercent = nullptr;
    return result;
}

void BackgroundOpen::cancel()
{
    m_progress.cancel();
}

bool BackgroundOpen::cancelled() const
{
    return m_progress.cancelled();
}
