// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/recoverywriter.h"
#include "core/formats/safewrite.h"
#include "core/logging.h"

#include <QDir>
#include <QFileInfo>

#include <new>

namespace QInkDoc::Recovery
{

Writer::Writer(QString folder, QObject *parent)
    : QObject(parent)
    , m_folder(std::move(folder))
    , m_work(new QObject)
{
    m_thread.setObjectName(QStringLiteral("recovery copy"));
    m_work->moveToThread(&m_thread);
    m_thread.start(QThread::LowPriority);
}

Writer::~Writer()
{
    finish();
    m_thread.quit();
    m_thread.wait();
    delete m_work;
}

void Writer::post(std::function<void()> job)
{
    ++m_posted;
    QMetaObject::invokeMethod(
        m_work,
        [this, job = std::move(job)]() {
            --m_posted;
            try {
                job();
            } catch (const std::bad_alloc &) {
                // The work goes on without this job: thrown on, it would end QInk. Those that
                // write a document say so themselves.
                qCWarning(lcDocument) << "Not enough memory for a job of the recovery copy";
            }
        },
        Qt::QueuedConnection);
}

void Writer::newGeneration()
{
    const std::lock_guard lock(m_mutex);
    m_waiting.reset();
    ++m_generation;
    if (m_copyUnderWay) {
        m_copyUnderWay->cancel();
    }
}

void Writer::begin(const QString &docName, const QString &original)
{
    newGeneration();
    post([this, docName, original]() {
        m_copy = std::make_unique<Copy>(m_folder, docName, QDateTime::currentDateTime());
        m_docName = docName;
        takeFingerprint(original);
    });
}

void Writer::takeFingerprint(const QString &original)
{
    m_original = original;
    std::optional<Fingerprint> taken = fingerprint(original); // reads the file: not under the lock
    const std::lock_guard lock(m_mutex);
    m_fingerprint = std::move(taken);
}

std::optional<Fingerprint> Writer::originalFingerprint() const
{
    const std::lock_guard lock(m_mutex);
    return m_fingerprint;
}

void Writer::setOriginal(const QString &original)
{
    post([this, original]() {
        m_docName = QFileInfo(original).completeBaseName();
        takeFingerprint(original);
    });
}

void Writer::write(Document snapshot, quint64 stamp)
{
    quint64 generation = 0;
    bool wasWaiting = false;
    {
        const std::lock_guard lock(m_mutex);
        generation = m_generation;
        wasWaiting = m_waiting.has_value();
        // The snapshot it replaces is freed here, on the main thread where it was made; the one
        // written is sent back here to be freed. Its pages are shared with the window's until
        // changed (PageList), and their counts must change only on the main thread.
        m_waiting = Waiting{std::move(snapshot), stamp, generation};
    }
    if (!wasWaiting) {
        post([this, generation]() {
            writeWaiting(generation);
        });
    }
}

void Writer::writeWaiting(quint64 generation)
{
    std::optional<Waiting> waiting;
    LoadProgress progress;
    {
        const std::lock_guard lock(m_mutex);
        if (!m_waiting || m_waiting->generation != generation) {
            return;
        }
        waiting.swap(m_waiting);
        m_copyUnderWay = &progress; // under the same lock: a newer generation stops it
    }
    bool done = false;
    bool outOfMemory = false;
    try {
        done = writeCopy(waiting->snapshot, &progress);
    } catch (const std::bad_alloc &) {
        outOfMemory = true;
    }
    {
        const std::lock_guard lock(m_mutex);
        m_copyUnderWay = nullptr;
    }
    // Freed where it was made: its pictures and fonts are the main thread's.
    QMetaObject::invokeMethod(
        this,
        [snapshot = std::make_shared<Document>(std::move(waiting->snapshot))]() {
            Q_UNUSED(snapshot)
        },
        Qt::QueuedConnection);
    if (done) {
        emit written(waiting->stamp);
    } else if (progress.cancelled()) {
        qCDebug(lcDocument) << "Stopped the recovery copy" << m_copy->path() << "no longer wanted";
    } else {
        qCWarning(lcDocument) << "Could not write the recovery copy" << m_copy->path();
        emit failed(outOfMemory ? tr("There is not enough memory to keep a copy of unsaved changes")
                                : tr("Could not keep a copy of unsaved changes in %1").arg(QDir::toNativeSeparators(m_folder)));
    }
}

bool Writer::writeCopy(const Document &snapshot, LoadProgress *progress)
{
    if (!m_copy) {
        m_copy = std::make_unique<Copy>(m_folder, m_docName, QDateTime::currentDateTime());
    }
    const Info info{m_docName, m_original, m_fingerprint, QDateTime::currentDateTimeUtc(), snapshot.wouldLoseBySaving()};
    return m_copy->write(snapshot, info, progress);
}

bool Writer::keepBeforeInPlace(const Document &snapshot)
{
    const bool kept = writeCopy(snapshot, nullptr);
    if (!kept) {
        qCWarning(lcDocument) << "Could not write the recovery copy" << m_copy->path() << "before saving in place";
    }
    return kept;
}

void Writer::remove()
{
    newGeneration();
    post([this]() {
        if (m_copy) {
            m_copy->remove();
        }
    });
}

void Writer::discard()
{
    newGeneration();
    post([this]() {
        if (m_copy) {
            m_copy->discard();
        }
    });
}

void Writer::finish()
{
    if (m_thread.isRunning()) {
        QMetaObject::invokeMethod(m_work, []() { }, Qt::BlockingQueuedConnection);
    }
}

void Writer::save(Document snapshot, const QString &fileName, quint64 id, bool sizeConfirmed)
{
    newGeneration();
    // Held by a shared_ptr so that the job can be copied, as std::function wants.
    auto held = std::make_shared<Document>(std::move(snapshot));
    post([this, held = std::move(held), fileName, id, sizeConfirmed]() mutable {
        LoadProgress progress;
        progress.stopIfTooLargeToOpen = !sizeConfirmed;
        progress.onPercent = [this, id](int percent) {
            emit saveProgress(id, percent);
        };
        // Written in place, the file is neither old nor new for a moment: a crash then finds this
        // copy. It goes once the file has it all, or has what it had and no copy was here before.
        const bool hadCopy = m_copy && m_copy->exists();
        bool kept = false;
        bool undone = false;
        bool ok = false;
        bool outOfMemory = false;
        try {
            const std::optional<QByteArray> data = held->qinkFileData(PdfStorage::Inside, nullptr, &progress);
            ok = data && writeFileSafely(fileName, *data, [&](InPlace what) {
                     if (what == InPlace::Begins) {
                         kept = keepBeforeInPlace(*held);
                     }
                     undone = what == InPlace::Undone;
                 });
        } catch (const std::bad_alloc &) {
            outOfMemory = true; // the file is as it was
        }
        if (kept && (ok || (undone && !hadCopy))) {
            m_copy->remove();
        }
        const std::optional<FileState> state = ok ? fileState(fileName) : std::nullopt;
        if (!ok && !progress.stoppedForSize) {
            qCWarning(lcDocument) << "Could not save" << fileName;
        }
        // Freed where it was made: its pictures and fonts are the main thread's.
        QMetaObject::invokeMethod(
            this,
            [snapshot = std::move(held)]() {
                Q_UNUSED(snapshot)
            },
            Qt::QueuedConnection);
        {
            const std::lock_guard lock(m_mutex);
            m_saveResults.push_back(SaveResult{fileName, id, ok, progress.stoppedForSize, progress.measured, state, outOfMemory});
        }
        emit saveDone();
    });
}

std::optional<Writer::SaveResult> Writer::takeSaveResult()
{
    const std::lock_guard lock(m_mutex);
    if (m_saveResults.empty()) {
        return std::nullopt;
    }
    SaveResult result = std::move(m_saveResults.front());
    m_saveResults.pop_front();
    return result;
}

QThread *Writer::workThread()
{
    return &m_thread;
}

void Writer::runOnThread(std::function<void()> job)
{
    post(std::move(job));
}

quint64 Writer::waitingStamp() const
{
    const std::lock_guard lock(m_mutex);
    return m_waiting ? m_waiting->stamp : 0;
}

int Writer::postedJobs() const
{
    return m_posted;
}

}
