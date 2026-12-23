// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/backgroundopen.h"
#include "app/ui/plaintext.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QLocale>
#include <QProgressDialog>
#include <QPushButton>
#include <QThread>
#include <QTimer>
#include <QWidget>

#include <limits>
#include <memory>
#include <new>

BackgroundOpen::BackgroundOpen(QWidget *window, const QString &name, Purpose purpose)
    : m_window(window)
    , m_name(name)
    , m_purpose(purpose)
{
}

bool BackgroundOpen::run(const QInkDoc::Pdf::PasswordPrompt &prompt, const Read &read)
{
    m_written = false;
    m_outOfMemory = false;
    QProgressDialog dialog((m_purpose == Purpose::Export ? QCoreApplication::translate("BackgroundOpen", "Exporting %1…")
                                                         : QCoreApplication::translate("BackgroundOpen", "Opening %1…"))
                               .arg(m_name),
                           QCoreApplication::translate("BackgroundOpen", "Cancel"),
                           0,
                           100,
                           m_window);
    showPlainText(dialog);
    // Every window waits for the file: what is done in one meanwhile could be lost to it.
    dialog.setWindowModality(Qt::ApplicationModal);
    // Shown by showTimer below, or before a password is asked, never by the dialog itself: it
    // would show again after a Cancel.
    dialog.setMinimumDuration(std::numeric_limits<int>::max());
    dialog.setAutoClose(false);
    dialog.setAutoReset(false);
    QObject::connect(&dialog, &QProgressDialog::canceled, &dialog, [this] {
        cancel();
    });
    QElapsedTimer shown;
    const auto show = [&] {
        if (!dialog.isVisible() && !cancelled()) {
            dialog.show();
            shown.start();
        }
    };
    // After a Cancel the windows still wait until the reading has stopped. That is soon, but where it
    // is not, this says so: a window that takes no input without a word looks dead.
    QProgressDialog stopping(QCoreApplication::translate("BackgroundOpen", "Stopping…"), QString(), 0, 0, m_window);
    stopping.setObjectName(QStringLiteral("stopping"));
    stopping.setWindowModality(Qt::ApplicationModal);
    stopping.setMinimumDuration(std::numeric_limits<int>::max());
    stopping.setAutoClose(false);
    stopping.setAutoReset(false);
    stopping.reset(); // else it shows of itself after 4 seconds, whatever its minimum duration
    QTimer stoppingTimer;
    stoppingTimer.setSingleShot(true);
    stoppingTimer.setInterval(ShowAfterMilliseconds);
    QObject::connect(&stoppingTimer, &QTimer::timeout, &stopping, [&] {
        stopping.show();
        shown.start();
    });
    const auto showStopping = [&] {
        stoppingTimer.start();
    };
    QObject::connect(&dialog, &QProgressDialog::canceled, &stopping, showStopping);
    QObject::connect(&stopping, &QDialog::finished, &stopping, showStopping); // Escape hides it: it comes back
    QTimer showTimer;
    showTimer.setSingleShot(true);
    QObject::connect(&showTimer, &QTimer::timeout, &dialog, show);
    m_progress.onPercent = [this, &dialog](int percent) {
        QMetaObject::invokeMethod(
            &dialog,
            [this, &dialog, percent] {
                if (!cancelled()) {
                    dialog.setValue(percent);
                }
            },
            Qt::QueuedConnection);
    };
    // Asked where the windows are, the reading thread waiting for the answer; over the progress,
    // so that the prompt is not hidden behind it when it shows later.
    QObject *mainThread = m_window ? static_cast<QObject *>(m_window) : QCoreApplication::instance();
    const QInkDoc::Pdf::PasswordPrompt askOnMainThread = [this, &prompt, &show, mainThread](const QString &pdfName, bool retry) {
        std::optional<QByteArray> answer;
        if (prompt) {
            QMetaObject::invokeMethod(
                mainThread,
                [&] {
                    if (!cancelled()) {
                        show();
                        answer = prompt(pdfName, retry);
                    }
                },
                Qt::BlockingQueuedConnection);
        }
        return answer;
    };

    // Whether to open a very large document: asked as a password is, the reading thread waiting.
    m_progress.askToOpenLarge = [this, &show, mainThread](const QInkDoc::SizeLimit::Size &size) {
        bool open = false;
        QMetaObject::invokeMethod(
            mainThread,
            [&] {
                if (cancelled()) {
                    return;
                }
                show();
                const QLocale locale;
                MessageBox box(
                    QMessageBox::Question,
                    QCoreApplication::translate("BackgroundOpen", "Very Large Document"),
                    // A PDF alone is not unpacked: its size is said as it is.
                    (size.xml > 0
                         ? QCoreApplication::translate("BackgroundOpen", "%1 is very large: it unpacks to %2 and may need about %3 of memory. Open it anyway?")
                         : QCoreApplication::translate("BackgroundOpen", "%1 is very large: it is %2 and may need about %3 of memory. Open it anyway?"))
                        .arg(m_name, locale.formattedDataSize(size.unpacked()), locale.formattedDataSize(size.needed())),
                    QMessageBox::Yes | QMessageBox::No,
                    m_window);
                box.setDefaultButton(QMessageBox::No);
                box.setObjectName(QStringLiteral("veryLargeDocument")); // macOS shows no title
                open = box.exec() == QMessageBox::Yes;
            },
            Qt::BlockingQueuedConnection);
        return open;
    };

    // Whether to take a PDF the file only names, from another folder.
    m_progress.askToUsePdf = [this, &show, mainThread](const QString &path) {
        bool use = false;
        QMetaObject::invokeMethod(
            mainThread,
            [&] {
                if (cancelled()) {
                    return;
                }
                show();
                MessageBox box(QMessageBox::Question,
                               QCoreApplication::translate("BackgroundOpen", "PDF in Another Folder"),
                               QCoreApplication::translate("BackgroundOpen",
                                                           "%1 is written on this PDF, which is in another folder:\n\n%2\n\n"
                                                           "Use it? The whole PDF then becomes part of the document, and of every file you save from it.")
                                   .arg(m_name, QDir::toNativeSeparators(path)),
                               QMessageBox::Yes | QMessageBox::No,
                               m_window);
                box.button(QMessageBox::Yes)->setText(QCoreApplication::translate("BackgroundOpen", "Use the PDF"));
                box.button(QMessageBox::No)->setText(QCoreApplication::translate("BackgroundOpen", "Leave the Pages Blank"));
                box.setDefaultButton(QMessageBox::No);
                box.setObjectName(QStringLiteral("pdfElsewhere")); // macOS shows no title
                use = box.exec() == QMessageBox::Yes;
            },
            Qt::BlockingQueuedConnection);
        return use;
    };

    bool result = false;
    const std::unique_ptr<QThread> thread(QThread::create([&] {
        try {
            result = read(m_progress, askOnMainThread);
        } catch (const std::bad_alloc &) {
            // Only this file is given up: thrown on, it would end QInk, with what is unsaved in
            // its windows.
            m_outOfMemory = true;
        }
    }));
    QEventLoop loop;
    // Queued: the loop ends even if reading ends before it starts. Once shown, the dialog stays
    // long enough to be read.
    QObject::connect(
        thread.get(),
        &QThread::finished,
        &loop,
        [&] {
            showTimer.stop();
            const qint64 left = dialog.isVisible() || stopping.isVisible() ? ShowAtLeastMilliseconds - shown.elapsed() : 0;
            if (left > 0) {
                QTimer::singleShot(left, &loop, &QEventLoop::quit);
            } else {
                loop.quit();
            }
        },
        Qt::QueuedConnection);
    thread->start();
    showTimer.start(ShowAfterMilliseconds);
    loop.exec();
    if (!thread->isFinished()) {
        // The loop ended early: the application is quitting. The reading stops, and a password it
        // asks meanwhile is still answered (not asked: it was cancelled), or it would wait for good.
        cancel();
        while (!thread->wait(QDeadlineTimer(10))) {
            QCoreApplication::processEvents();
        }
    }
    m_progress.onPercent = nullptr;
    m_progress.askToOpenLarge = nullptr;
    m_progress.askToUsePdf = nullptr;
    dialog.hide();
    stopping.disconnect();
    stopping.hide();
    m_written = m_purpose == Purpose::Export && result;
    return result;
}

const QInkDoc::LoadProgress &BackgroundOpen::progress() const
{
    return m_progress;
}

bool BackgroundOpen::outOfMemory() const
{
    return m_outOfMemory;
}

void BackgroundOpen::cancel()
{
    m_progress.cancel();
}

bool BackgroundOpen::cancelled() const
{
    return m_progress.cancelled() && !m_written;
}
