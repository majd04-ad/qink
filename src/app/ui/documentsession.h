// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DOCUMENTSESSION_H
#define DOCUMENTSESSION_H

#include "core/formats/recovery.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <optional>

class Autosave;
class QWidget;
class Widget;

// The file work of the document on one canvas: saving it, the copy of its unsaved work, and what is
// asked and told about them, in message boxes over the window. The window shows its state: the title,
// the status bar and the actions are the window's, which hears of changes by the signals.
// It goes after the canvas, not before: a window that goes without being closed has its unsaved work
// written to the copy as the canvas is hidden.
class DocumentSession : public QObject
{
    Q_OBJECT

public:
    // Whether a save returns once the file is written, or at once, the file written on the
    // window's writer thread (ADR 0033).
    enum class SaveWait {
        No,
        Yes
    };

    // Of the document on canvas, which is in window. window owns it.
    DocumentSession(Widget &canvas, QWidget &window);
    ~DocumentSession() override;

    // What keeps a copy of the unsaved work.
    Autosave &autosave();
    // The last copy failed.
    bool copiesFail() const;

    // Changes since the last save, text being typed among them.
    bool hasUnsavedWork() const;
    // Whether it is a new document without anything in it.
    bool isFresh() const;
    bool isSaving() const;

    // Saves the document in the file it was opened from or saved as; asks first if that changed
    // since. Asks for a file name if it has none yet, or none ending in .qink: an opened .moj is
    // left as it is. False: not saved (with SaveWait::No, not started).
    bool saveFile(SaveWait wait = SaveWait::No);
    // Asks for a file name, and saves the document as it.
    bool saveFileAs(SaveWait wait = SaveWait::No);
    // Saves the document as fileName, which it is named after from then on (given back if the
    // save fails).
    bool saveAs(const QString &fileName, SaveWait wait = SaveWait::No);
    // Returns once the saves under way are written, their outcome shown.
    void waitForSaves();

    // Before the document goes: asks whether to save it if it has changes. False: it stays.
    bool maybeSave();
    // Moves the copy to discarded/ if the user chose Discard for the document going now.
    void discardIfAsked();
    // The document stays after all: Discard, if it was chosen, is not done.
    void forgetDiscard();

    // Another document is on the canvas. file: the file it was read from, if any; state: what that
    // was before it was read.
    void documentShown(const QString &file = QString(), const std::optional<QInkDoc::Recovery::FileState> &state = std::nullopt);
    // The document about to be shown is this leftover's. It is removed once the window's own copy
    // holds it, or it is saved or discarded; meanwhile claimed, so that no QInk offers it again.
    void holdRestored(const QInkDoc::Recovery::Leftover &leftover);
    // The leftover's document is on the canvas: a copy written from now on holds it.
    void restoredShown();

signals:
    // The document is named after another file, or no longer after the one it was.
    void nameChanged();
    // Whether the document is saved, or a save is under way, may have changed.
    void modified();
    void copyWritten();
    void copyFailed(const QString &message);

private:
    // Asks where to save, proposing the document's own name if it has one. What is given always
    // ends in .qink: Save writes no other file.
    QString askForFileName();
    // Whether the document's file is no longer as this window read or wrote it: another window,
    // program or computer changed it.
    bool fileChangedOnDisk();
    void saveFinished(const QString &fileName, bool ok, bool shown, bool cancelled, const std::optional<QInkDoc::Recovery::FileState> &state, bool outOfMemory);
    void showSaveWarnings();
    void showCopyWarning();
    // Removes the leftover this window restored, once it holds nothing the window lacks.
    void forgetRestored();

    Widget &m_canvas;
    QWidget &m_window;
    // The copy of unsaved work.
    Autosave *m_autosave;
    bool m_copiesFail = false; // the last copy failed: the status bar says so while work is unsaved
    bool m_copyFailureShown = false; // told in a message box, once a window
    QString m_copyWarning; // to be told once the pen is up and nothing else is asked
    bool m_discardAsked = false; // Discard was chosen for the document about to go
    std::optional<QInkDoc::Recovery::Leftover> m_restored; // the leftover shown, until removed
    quint64 m_restoredStamp = 0; // the copy holding it
    // The file the document was last opened from or saved as: given back when the saves since
    // all fail. Taken when a save starts with none under way.
    QString m_goodFile;
    // The document's file as it was when last read or written here; a save finding it otherwise
    // asks first.
    std::optional<QInkDoc::Recovery::FileState> m_fileState;
    bool m_lastSaveOk = false;
    QStringList m_saveWarnings; // shown once the pen is up
};

#endif // DOCUMENTSESSION_H
