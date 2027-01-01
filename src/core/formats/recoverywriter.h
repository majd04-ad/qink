// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef RECOVERYWRITER_H
#define RECOVERYWRITER_H

#include "core/formats/recovery.h"
#include "core/formats/sizelimit.h"
#include "core/model/document.h"

#include <QObject>
#include <QThread>

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

namespace QInkDoc::Recovery
{

// Writes one open document's recovery copy, and the files it saves, on a thread of its own, so that turning
// a document into a file never holds up the pen. Jobs run in the order they are asked for, so a
// copy removed after a save goes only once the file is written. Copies' snapshots wait in one slot:
// a newer one replaces the one waiting, so only the newest is written and at most two documents
// (one being written, one waiting) are held. A copy no longer wanted (a save, remove, discard or
// begin is asked for) is let go of, even while it is written: turning a large document into a file
// takes long, and nothing need wait for it. Every save asked for is written.
class Writer : public QObject
{
    Q_OBJECT

public:
    // Starts the thread; copies go into folder.
    explicit Writer(QString folder, QObject *parent = nullptr);
    // Waits for what was asked, then stops the thread. A copy left is a leftover.
    ~Writer() override;

    // Copies of a document from now on: a new copy, its description naming original (empty for a
    // document never saved), whose fingerprint is taken on the thread. The copy before is left as
    // it is: remove or discard it first.
    void begin(const QString &docName, const QString &original);
    // The document was saved as original: its new name, file and fingerprint for the next
    // descriptions. The copy keeps its name.
    void setOriginal(const QString &original);
    // The fingerprint of the document's file taken last, on any thread; std::nullopt until it is.
    std::optional<Fingerprint> originalFingerprint() const;
    // Writes the snapshot, unless a newer one is asked for before this one starts.
    void write(Document snapshot, quint64 stamp);
    // Deletes the copy.
    void remove();
    // Moves the copy to discarded/.
    void discard();
    // Returns once everything asked so far is done.
    void finish();

    struct SaveResult {
        QString fileName;
        quint64 id = 0; // as asked
        bool ok = false;
        // Not written: this machine would not open it (SizeLimit), and the size was not confirmed.
        bool tooLarge = false;
        // The document's size, once its file was made.
        std::optional<SizeLimit::Size> measured;
        // The file as it was left, if ok.
        std::optional<FileState> state;
        // Not written: there was not enough memory to.
        bool outOfMemory = false;
    };
    // Writes the snapshot as the file fileName, as Document::saveQInk does. Copies' remove,
    // discard and begin do not drop it. id comes back with its result, and with saveProgress.
    // A copy asked for before is not written: the file has more. Unless sizeConfirmed, a document
    // past SizeLimit::stopAbove() is not written but comes back tooLarge, for the user to be asked
    // and the save asked again; the thread never waits for that answer.
    void save(Document snapshot, const QString &fileName, quint64 id, bool sizeConfirmed = true);
    // The first save done and not yet taken, in the order they were asked for.
    std::optional<SaveResult> takeSaveResult();

    // For tests: the thread, a job run on it in order with the others, the stamp of the snapshot
    // waiting (0 for none), and how many jobs are posted and not yet started.
    QThread *workThread();
    void runOnThread(std::function<void()> job);
    quint64 waitingStamp() const;
    int postedJobs() const;

signals:
    // The copy holds the snapshot stamped stamp.
    void written(quint64 stamp);
    void failed(const QString &message);
    // A save is done: takeSaveResult() has it, unless it was taken already.
    void saveDone();
    // How far the save asked with id has come, 0-100, each time the whole percent grows.
    void saveProgress(quint64 id, int percent);

private:
    struct Waiting {
        Document snapshot;
        quint64 stamp = 0;
        quint64 generation = 0;
    };

    void post(std::function<void()> job);
    // Lets go of the snapshot waiting, and stops the one being written: what was asked before a
    // save, remove, discard or begin is not written after it.
    void newGeneration();
    void writeWaiting(quint64 generation);
    bool writeCopy(const Document &snapshot, LoadProgress *progress);
    // The copy, before the file is written in place; false, logged, if it could not be written.
    bool keepBeforeInPlace(const Document &snapshot);
    void takeFingerprint(const QString &original);

    QString m_folder;
    QThread m_thread;
    QObject *m_work; // lives on m_thread

    mutable std::mutex m_mutex;
    std::optional<Waiting> m_waiting;
    quint64 m_generation = 0;
    std::atomic<int> m_posted = 0;
    std::deque<SaveResult> m_saveResults;
    LoadProgress *m_copyUnderWay = nullptr; // while a copy is written

    // Set on the thread, under the lock; read there without it.
    std::optional<Fingerprint> m_fingerprint;

    // Used on the thread only.
    std::unique_ptr<Copy> m_copy;
    QString m_docName;
    QString m_original;
};

}

#endif // RECOVERYWRITER_H
