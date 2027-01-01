// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DOCUMENTSESSION_H
#define DOCUMENTSESSION_H

#include "app/ui/backgroundopen.h"
#include "core/formats/recovery.h"
#include "core/formats/xopp.h"

#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>
#include <optional>
#include <vector>

class Autosave;
class QWidget;
class Widget;

// The file work of the document on one canvas: opening, saving, importing and exporting it, the copy
// of its unsaved work, and what is asked and told about them, in message boxes over the window. The
// title, the status bar and the actions are the window's, which hears of changes by the signals.
// It goes after the canvas, not before: a window that goes without being closed has its unsaved work
// written to the copy as the canvas is hidden.
class DocumentSession : public QObject
{
    Q_OBJECT

public:
    // Whether a save returns once the file is written, or at once, the file written on the
    // document's writer thread (ADR 0033).
    enum class SaveWait {
        No,
        Yes
    };

    // Of the document on canvas, which is in window. window owns it.
    DocumentSession(Widget &canvas, QWidget &window);
    ~DocumentSession() override;

    // The canvas went to another window, which owns the session from now on. Not while it reads a file.
    void setWindow(QWidget &window);

    // What keeps a copy of the unsaved work.
    Autosave &autosave();
    // The last copy failed, and why.
    bool copiesFail() const;
    QString copyFailure() const;

    // Changes since the last save, text being typed among them.
    bool hasUnsavedWork() const;
    // Whether the pen is down in the window, maybe on another canvas than the session's: nothing is
    // told or asked then, but at the next tellHeld().
    void setPenBusy(std::function<bool()> penBusy);
    void tellHeld();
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

    // A new, empty document takes its place, which has nothing unsaved.
    void newFile();
    // Ask for a file to open, or to import; empty if none was chosen.
    QString chooseFile();
    QString chooseXournal();
    // Opens the file as loadFile() does, and says so if it cannot.
    void open(const QString &fileName);
    // The same for the file the document is from: asks first whether to save it.
    void reopen(const QString &fileName);
    void importXournal(const QString &fileName);
    // Opens a QInk document (.qink, or .moj from before the rename), or imports a Xournal (.xoj) or
    // Xournal++ (.xopp) document, chosen by the file's extension. False if the file could not be
    // read or has another extension.
    // A PDF (.pdf) opens as a new document of its pages, never saved. A file with a copy of unsaved
    // changes to it (a leftover) offers the copy first; declined, the copy goes to discarded/.
    bool loadFile(const QString &fileName);
    // Inserts every page of a PDF after the current page, in one undo step, and shows the first.
    // False if it could not be read, or its password was not given.
    bool insertPdf(const QString &fileName);
    // True when the last loadFile or insertPdf ended because a password was not given: nothing to
    // tell.
    bool wasCancelled() const;
    // As before any was.
    void forgetCancel();
    // What asks for PDF passwords; a dialog unless tests set another.
    void setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt);
    // Asks for a PDF and inserts it (insertPdf).
    void insertPdfFile();

    // Shows a leftover copy of unsaved work, unsaved: with its file if that is as it was when the
    // copy was made, otherwise without one, so that Save asks where. The leftover is removed once
    // the window has a copy of its own. False if it cannot be read.
    bool restore(const QInkDoc::Recovery::Leftover &leftover);
    // Says which file could not be opened, and why as far as can be told.
    void tellOpenFailed(const QString &fileName);

    // Whether a file is being read, in any window: one at a time.
    static bool anyReading();
    // Whether this session reads one. Its window is not closed then: closeOnceRead() cancels the
    // reading, and closes the window after.
    bool isReading() const;
    void closeOnceRead();

    // Ask where to export to, and do.
    void exportPDF();
    bool exportXournalpp();
    // Where Export PDF offers to write: beside the document, under its name; for one never saved
    // that shows a PDF, "<PDF name> annotated.pdf" beside that PDF; else the home folder.
    QString exportFileName() const;
    // Exports to fileName; a failure is told in a message box. False if it failed.
    bool exportPdfTo(const QString &fileName);
    // Exports as an .xopp to fileName, warning first if this machine could not import it.
    bool exportXournalppTo(const QString &fileName);
    // Tells what a Xournal++ import or export changed or left out, a line for each kind; empty if
    // nothing.
    static QString xoppLossMessage(const QInkDoc::XoppLosses &losses);

signals:
    // A new document took the place of the one before.
    void documentReplaced();
    // The document is named after another file, or no longer after the one it was.
    void nameChanged();
    // Whether the document is saved, or a save is under way, may have changed.
    void modified();
    void copyWritten();
    void copyFailed(const QString &message);

private:
    // The folder file dialogs start in: the document's, or the home folder.
    QString folderToAsk() const;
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

    // Runs read on a thread of its own while the window stays painted, showing name if it takes a
    // while; a Cancel there counts as one at a password (wasCancelled()). Exports run so too.
    bool readInBackground(const QString &name, const BackgroundOpen::Read &read, BackgroundOpen::Purpose purpose = BackgroundOpen::Purpose::Open);
    // m_passwordPrompt, noting a password not given in m_cancelled.
    QInkDoc::Pdf::PasswordPrompt passwordPrompt();

    // Shows a document just opened or imported in place of the window's own, and tells what of the
    // file it does not show.
    // file: the file it was read from, if any; state: what that was before it was read.
    void showDocument(QInkDoc::Document document,
                      const QInkDoc::XoppLosses &losses,
                      const QString &file = QString(),
                      const std::optional<QInkDoc::Recovery::FileState> &state = std::nullopt);
    void tellXoppLosses(const QString &title, const QString &intro, const QInkDoc::XoppLosses &losses);
    void warnAboutNewerVersion();
    // Said when a document opens of which something had to be put right or left out.
    void warnAboutRepairs();
    // Whether a PDF has a page larger than a document's may be. Says so: no other message is to follow.
    bool isPdfTooLarge(const QInkDoc::Pdf::OpenedFile &opened, const QString &fileName);
    // Said when a document opens with placeholders for pictures on these pages.
    void warnAboutUnreadablePictures(const std::vector<size_t> &pages, bool damaged);

    Widget &m_canvas;
    std::function<bool()> m_penBusy;
    QWidget *m_window;
    // The copy of unsaved work.
    Autosave *m_autosave;
    QString m_copyFailure;
    bool m_copiesFail = false; // the last copy failed: the status bar says so while work is unsaved
    bool m_copyFailureShown = false; // told in a message box, once a document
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
    QInkDoc::Pdf::PasswordPrompt m_passwordPrompt;
    bool m_cancelled = false; // the last loadFile or insertPdf ended at a password not given, or a Cancel
    // While a file is read: closing the window cancels it, and closes the window after.
    BackgroundOpen *m_opening = nullptr;
    bool m_closeWhenRead = false;
    static int s_reading; // files being read, in any window
};

#endif // DOCUMENTSESSION_H
