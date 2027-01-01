// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AUTOSAVE_H
#define AUTOSAVE_H

#include "core/formats/recoverywriter.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <functional>
#include <map>
#include <memory>
#include <optional>

class Widget;

// Keeps a recovery copy of one open document while it has unsaved changes (ADR 0032): a few
// seconds after the last change, and during long work at least every so often, always between
// strokes. The canvas gives a snapshot; a Recovery::Writer writes it on its own thread. Saving
// removes the copy, as does undoing back to what was saved; Discard keeps it in discarded/.
// Saves are written on the same thread, so the copy goes only once the file has it.
class Autosave : public QObject
{
    Q_OBJECT

public:
    // Copies go into folder.
    Autosave(Widget &canvas, const QString &folder, QObject *parent = nullptr);
    ~Autosave() override;

    // How long after the last change a copy is written, and how long changes may go on without
    // one, as every window has them.
    static constexpr int IdleMilliseconds = 3000;
    static constexpr int CeilingMilliseconds = 45000;
    // Others, for tests.
    void setDelays(int idleMs, int ceilingMs);
    int idleDelay() const;
    int ceilingDelay() const;

    // A document was put on the canvas (new, opened, imported, restored or cloned): copies of it
    // from now on, written at once if it is unsaved already. file: the file it was opened from,
    // if any; otherwise the one Save would write.
    void documentShown(const QString &file = QString());
    // The document is let go of without saving: its copy goes to discarded/ as it is, a copy being
    // written stopped. Not brought up to date, so that a window closes at once: a copy of a large
    // document takes long.
    void discard();
    // Writes a copy now if changes are not in one, unless a stroke or drag is under way (then
    // when it ends).
    void writeNow();
    // The window was left or hidden, or another tab is shown: writes a copy as writeNow() does, but at once, even with a
    // stroke or drag under way. Its end may never come, and no one is drawing here.
    void windowLeft();
    // Returns once every copy asked for is written; copies due later are still written then.
    void finish();
    // Writes what was asked, then no more copies: the document is closed.
    void stop();

    // Saves the document as fileName on the writer's thread; the canvas must have no text or
    // selection open. Once written, the document is saved unless it changed since; a document
    // put on the canvas since is left as it is.
    void save(const QString &fileName);
    // Whether the document's file holds what it did in state, although its time may have changed
    // since. Reads the file.
    bool fileHoldsWhatItDid(const QInkDoc::Recovery::FileState &state) const;
    // Whether a save of the document shown has not finished.
    bool isSaving() const;
    // Asked, on the main thread, before a document this machine would not open (SizeLimit) is
    // saved; true saves it. Asked once a document: its later saves are written without asking,
    // until it is back within the limit. Unset: saved without asking.
    void setTooLargeQuestion(std::function<bool(const QString &fileName, const QInkDoc::SizeLimit::Size &size)> question);
    // Whether the pen is down where the question would show: it waits for askHeldTooLarge() then.
    // Unset: on the canvas.
    void setPenBusy(std::function<bool()> penBusy);
    // Asks about the save held while the pen was down, if any.
    void askHeldTooLarge();
    // Waits for the saves asked for and finishes them now; not for copies. While it waits the
    // windows are painted and take no input, and a save that takes a while shows its progress.
    void finishSaves();
    // How long a save is waited for before its progress shows.
    static constexpr int ShowSavingAfterMilliseconds = 500;

    // Whether the copy holds every change.
    bool isProtected() const;
    // Whether copies are still written: not once stopped.
    bool isRunning() const;
    // The stamp of the last copy asked for: written(stamp) with this or more means it is written.
    quint64 askedStamp() const;
    // For tests: the writer.
    QInkDoc::Recovery::Writer &writer();

signals:
    // A copy holding the changes up to stamp is written.
    void written(quint64 stamp);
    void failed(const QString &message);
    // A save asked for is finished: written, or not (ok false). shown: the document saved is still
    // the one on the canvas. cancelled: not written, as the user chose when asked.
    // state: the file as it was left, if ok.
    void saveFinished(const QString &fileName, bool ok, bool shown, bool cancelled, const std::optional<QInkDoc::Recovery::FileState> &state, bool outOfMemory);

private:
    struct Saving {
        quint64 stamp = 0; // the changes it holds
        quint64 document = 0; // the document it is of
        QString fileName;
    };

    void changed();
    // What is on the canvas is in no file and maybe in no copy: asks for one at once.
    void keepAgain();
    void modifiedChanged();
    // Writes if a copy is due, needed, and no gesture is under way.
    void writeIfDue();
    // Writes if a copy is due and needed, whatever is under way.
    void writeDue();
    void write();
    void saveDone();
    void finishSave(const QString &fileName,
                    bool ok,
                    const Saving &saving,
                    bool cancelled = false,
                    const std::optional<QInkDoc::Recovery::FileState> &state = std::nullopt,
                    bool outOfMemory = false);
    // A save stopped as too large to open here: asked about, then saved again or not.
    void tooLarge(const QString &fileName, const Saving &saving, const QInkDoc::SizeLimit::Size &size);
    void saveAgainConfirmed(const QString &fileName);
    bool hasUnsavedChanges() const;

    Widget &m_canvas;
    std::function<bool()> m_penBusy;
    std::unique_ptr<QInkDoc::Recovery::Writer> m_writer;
    QTimer m_idle;
    QElapsedTimer m_unprotectedSince; // valid while changes are in no copy asked for
    int m_ceilingMs = CeilingMilliseconds;
    bool m_due = false;
    quint64 m_changes = 0; // goes up with every change
    quint64 m_asked = 0; // the changes in the last copy asked for
    quint64 m_protected = 0; // the changes in the copy written
    quint64 m_document = 0; // goes up with every document shown
    std::map<quint64, Saving> m_saving; // by id: asked for, not yet finished
    quint64 m_lastSaveId = 0;
    std::function<bool(const QString &, const QInkDoc::SizeLimit::Size &)> m_tooLargeQuestion;
    // The document whose saves past the limit were confirmed, if any.
    std::optional<quint64> m_tooLargeConfirmed;
    // A save past the limit waiting for the pen to lift before it is asked about.
    struct HeldTooLarge {
        QString fileName;
        Saving saving;
        QInkDoc::SizeLimit::Size size;
    };
    std::optional<HeldTooLarge> m_heldTooLarge;
    // The save being asked about: saves past the limit done meanwhile wait, and its answer is
    // theirs too.
    std::optional<HeldTooLarge> m_askingTooLarge;
    bool m_finishingSaves = false;
};

#endif // AUTOSAVE_H
