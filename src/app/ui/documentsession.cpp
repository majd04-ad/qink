// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/documentsession.h"
#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/passwordprompt.h"
#include "app/ui/plaintext.h"
#include "core/editing/commands.h"
#include "core/formats/pdfexport.h"
#include "core/formats/qinkdoc.h"
#include "core/formats/sizelimit.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>
#include <QMainWindow>
#include <QPushButton>
#include <QScopeGuard>
#include <QTimer>

#include <algorithm>
#include <utility>

namespace
{

const QString QInkSuffix = QStringLiteral(".qink");

// The only file Save writes.
bool isQInkFile(const QString &fileName)
{
    return fileName.endsWith(QInkSuffix, Qt::CaseInsensitive);
}

// A document from before the rename: opened, never written.
bool isMrWriterFile(const QString &fileName)
{
    return fileName.endsWith(QStringLiteral(".moj"), Qt::CaseInsensitive);
}

// Pages showing each page of a PDF just opened, at its size.
std::vector<QInkDoc::Page> pagesOf(const QInkDoc::Pdf::OpenedFile &opened)
{
    std::vector<QInkDoc::Page> pages;
    for (size_t i = 0; i < opened.pageSizes.size(); ++i) {
        QInkDoc::Page page;
        page.setWidth(std::clamp(opened.pageSizes[i].width(), QInkDoc::Page::MinSide, QInkDoc::Page::MaxSide));
        page.setHeight(std::clamp(opened.pageSizes[i].height(), QInkDoc::Page::MinSide, QInkDoc::Page::MaxSide));
        page.setPdf(opened.source, static_cast<int>(i));
        page.clearDirtyRect();
        pages.push_back(std::move(page));
    }
    return pages;
}

}

DocumentSession::DocumentSession(Widget &canvas, QWidget &window)
    : QObject(&window)
    , m_canvas(canvas)
    , m_window(window)
    , m_passwordPrompt(askPdfPassword(&window))
{
    // A PDF pasted from another document asks for its password as opening one does.
    m_canvas.setPasswordPrompt([this](const QString &pdfName, bool retry) {
        return m_passwordPrompt ? m_passwordPrompt(pdfName, retry) : std::nullopt;
    });
    m_autosave = new Autosave(m_canvas, QInkDoc::Recovery::defaultFolder(), this);
    // A failed copy is told in a message box the first time.
    connect(m_autosave, &Autosave::failed, this, [this](const QString &message) {
        m_copiesFail = true;
        m_copyFailure = message;
        emit copyFailed(message);
        if (!m_copyFailureShown) {
            m_copyWarning = message;
            showCopyWarning();
        }
    });
    connect(m_autosave, &Autosave::written, this, [this](quint64 stamp) {
        m_copiesFail = false;
        m_copyWarning.clear();
        emit copyWritten();
        // The window's own copy holds the restored leftover now.
        if (m_restored && stamp >= m_restoredStamp) {
            forgetRestored();
        }
    });
    connect(m_autosave, &Autosave::saveFinished, this, &DocumentSession::saveFinished);
    m_autosave->setTooLargeQuestion([this](const QString &fileName, const QInkDoc::SizeLimit::Size &size) {
        const QLocale locale;
        MessageBox box(
            QMessageBox::Warning,
            tr("Save Very Large Document"),
            tr("%1 will need at least %2 of memory to open; this computer has %3, so QInk will not be able to open it here. Save it anyway?")
                .arg(QFileInfo(fileName).fileName(), locale.formattedDataSize(size.needed()), locale.formattedDataSize(QInkDoc::SizeLimit::machineMemory())),
            QMessageBox::Save | QMessageBox::Cancel,
            &m_window);
        box.setDefaultButton(QMessageBox::Save);
        box.setObjectName(QStringLiteral("saveVeryLargeDocument"));
        return box.exec() == QMessageBox::Save;
    });
    connect(&m_canvas, &Widget::gestureFinished, this, &DocumentSession::showSaveWarnings);
    connect(&m_canvas, &Widget::stateChanged, this, &DocumentSession::showSaveWarnings);
    connect(&m_canvas, &Widget::gestureFinished, this, &DocumentSession::showCopyWarning);
    connect(&m_canvas, &Widget::stateChanged, this, &DocumentSession::showCopyWarning);
}

DocumentSession::~DocumentSession() = default;

Autosave &DocumentSession::autosave()
{
    return *m_autosave;
}

bool DocumentSession::copiesFail() const
{
    return m_copiesFail;
}

QString DocumentSession::copyFailure() const
{
    return m_copyFailure;
}

bool DocumentSession::isSaving() const
{
    return m_autosave->isSaving();
}

bool DocumentSession::hasUnsavedWork() const
{
    return m_canvas.editor().isModified() || m_canvas.hasUnsavedText();
}

bool DocumentSession::isFresh() const
{
    return m_canvas.editor().document().docName().isEmpty() && !hasUnsavedWork();
}

QString DocumentSession::askForFileName()
{
    const QInkDoc::Document &document = m_canvas.editor().document();
    QFileInfo proposed(
        document.fileName().isEmpty()
            ? QDir::home().filePath(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd'-Note-'HH-mm")) + QInkSuffix)
            : QDir(document.path()).filePath((document.wouldLoseBySaving() ? tr("%1 copy").arg(document.docName()) : document.docName()) + QInkSuffix));
    while (true) {
        QFileDialog dialog(&m_window, tr("Save"), proposed.absolutePath(), tr("QInk Files (*.qink)"));
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setFileMode(QFileDialog::AnyFile);
        dialog.setDefaultSuffix(QStringLiteral("qink"));
        dialog.selectFile(proposed.fileName());
        if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty()) {
            return {};
        }
        const QString chosen = dialog.selectedFiles().constFirst();
        if (isQInkFile(chosen)) {
            return chosen;
        }
        // Not every dialog adds the suffix, and none to a name that has a dot, as "Math 1.1". The
        // dialog asked about the name without it, if about any.
        proposed.setFile(chosen + QInkSuffix);
        if (!proposed.exists()) {
            return proposed.filePath();
        }
        const auto answer = MessageBox::warning(&m_window,
                                                tr("Save"),
                                                tr("%1 already exists.\nDo you want to replace it?").arg(proposed.fileName()),
                                                QMessageBox::Yes | QMessageBox::No,
                                                QMessageBox::No);
        if (answer == QMessageBox::Yes) {
            return proposed.filePath();
        }
    }
}

bool DocumentSession::saveAs(const QString &fileName, SaveWait wait)
{
    m_canvas.finishEditing(); // the text being written and the selection go into the file
    QInkDoc::Document &document = m_canvas.editor().document();
    if (!m_autosave->isSaving()) {
        m_goodFile = document.fileName();
    }
    // Named after the file at once, as Save will write there again; given back if it fails.
    document.setFileName(fileName);
    m_autosave->save(fileName);
    emit nameChanged();
    if (wait == SaveWait::No) {
        return true;
    }
    waitForSaves();
    return m_lastSaveOk;
}

void DocumentSession::waitForSaves()
{
    m_autosave->finishSaves();
}

void DocumentSession::saveFinished(const QString &fileName,
                                   bool ok,
                                   bool shown,
                                   bool cancelled,
                                   const std::optional<QInkDoc::Recovery::FileState> &state,
                                   bool outOfMemory)
{
    m_lastSaveOk = ok;
    if (shown && ok) {
        m_goodFile = fileName;
        m_fileState = state;
        m_canvas.editor().document().savedAsOwn(); // the file holds what the window does
        forgetRestored();
    } else if (shown && !m_autosave->isSaving()) {
        // A later save that worked named it; the last one failed or was cancelled: the name before
        // them all.
        m_canvas.editor().document().setFileName(m_goodFile);
    }
    if (!ok && !cancelled) {
        m_saveWarnings << (outOfMemory ? tr("There is not enough memory to save %1. Close other documents or programs, then save again.")
                                       : tr("Couldn't save %1."))
                              .arg(QDir::toNativeSeparators(fileName));
        showSaveWarnings();
    }
    emit nameChanged();
    emit modified();
}

void DocumentSession::showSaveWarnings()
{
    // Not while the pen is down: the box would take the rest of the stroke.
    if (m_saveWarnings.isEmpty() || m_canvas.gestureUnderWay()) {
        return;
    }
    // Open, not run: the window goes on while it shows.
    auto box = new MessageBox(QMessageBox::Warning, tr("Save"), m_saveWarnings.join(QLatin1Char('\n')), QMessageBox::Ok, &m_window);
    box->setAttribute(Qt::WA_DeleteOnClose);
    m_saveWarnings.clear();
    box->open();
}

void DocumentSession::showCopyWarning()
{
    // Not while the pen is down, and not over a question being answered: at the next chance then.
    if (m_copyWarning.isEmpty() || m_canvas.gestureUnderWay() || QApplication::activeModalWidget()) {
        return;
    }
    m_copyFailureShown = true;
    auto box = new MessageBox(QMessageBox::Warning,
                              tr("Unsaved Work"),
                              tr("%1.\n\nIf QInk closes unexpectedly, changes you have not saved are lost. Save often until the status bar "
                                 "no longer says \"No recovery copy\".")
                                  .arg(m_copyWarning),
                              QMessageBox::Ok,
                              &m_window);
    box->setObjectName(QStringLiteral("noRecoveryCopy"));
    box->setAttribute(Qt::WA_DeleteOnClose);
    m_copyWarning.clear();
    box->open();
}

bool DocumentSession::saveFileAs(SaveWait wait)
{
    const QString fileName = askForFileName();
    return !fileName.isEmpty() && saveAs(fileName, wait);
}

bool DocumentSession::saveFile(SaveWait wait)
{
    const QString fileName = m_canvas.editor().document().fileName();
    // A .moj file is only read: Save asks for a .qink, as there may be another of its name.
    if (!isQInkFile(fileName)) {
        return saveFileAs(wait);
    }
    // Nor is a file saved over that holds more than the window: what this version does not know, or
    // what is left of a damaged picture, would be gone. Once a save of its own is under way, Save goes
    // there.
    if (m_canvas.editor().document().wouldLoseBySaving() && !m_autosave->isSaving()) {
        return saveFileAs(wait);
    }
    if (fileChangedOnDisk()) {
        MessageBox box(QMessageBox::Warning,
                       tr("File Changed"),
                       tr("%1 has changed since it was opened or saved in this window: another window, program or computer saved it.\n"
                          "Overwriting it loses those changes.")
                           .arg(QDir::toNativeSeparators(fileName)),
                       QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
                       &m_window);
        box.button(QMessageBox::Yes)->setText(tr("Overwrite"));
        box.button(QMessageBox::No)->setText(tr("Save As…"));
        box.setDefaultButton(QMessageBox::No);
        box.setEscapeButton(QMessageBox::Cancel);
        const int answer = box.exec();
        if (answer == QMessageBox::No) {
            return saveFileAs(wait);
        }
        if (answer != QMessageBox::Yes) {
            return false;
        }
    }
    return saveAs(fileName, wait);
}

bool DocumentSession::fileChangedOnDisk()
{
    // A save under way checked before it started, and its file is new.
    if (m_autosave->isSaving()) {
        return false;
    }
    const std::optional<QInkDoc::Recovery::FileState> now = QInkDoc::Recovery::fileState(m_canvas.editor().document().fileName());
    if (!now || now == m_fileState) {
        return false; // gone, there is nothing to lose
    }
    // Only its time is new, as after a sync tool or a copy put it back: what it holds decides.
    if (m_fileState && now->size == m_fileState->size && m_autosave->fileHoldsWhatItDid(*m_fileState)) {
        return false;
    }
    return true;
}

bool DocumentSession::maybeSave()
{
    m_discardAsked = false;
    // Ctrl+S just before: its outcome decides whether there is anything to ask.
    waitForSaves();
    if (m_canvas.editor().isModified()) {
        QMessageBox::StandardButton ret;
        const QString name = m_canvas.editor().document().docName();
        ret = MessageBox::warning(&m_window,
                                  tr("Unsaved Changes"),
                                  (name.isEmpty() ? tr("This document is not saved.") : tr("“%1” has changes that are not saved.").arg(name))
                                      + QLatin1Char('\n') + tr("Do you want to save it?"),
                                  QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
        if (ret == QMessageBox::Save) {
            return saveFile(SaveWait::Yes);
        } else if (ret != QMessageBox::Discard) {
            return false; // cancelled, or closed without an answer as the system ends QInk
        }
        // Done once the document goes: until then it may stay, as when opening is cancelled.
        m_discardAsked = true;
    }
    return true;
}

void DocumentSession::discardIfAsked()
{
    if (m_discardAsked) {
        m_discardAsked = false;
        m_autosave->discard();
        // No copy of the window's own holds it yet: kept as any discarded copy is.
        if (m_restored) {
            QInkDoc::Recovery::discardLeftover(QInkDoc::Recovery::defaultFolder(), *m_restored);
        }
        forgetRestored();
    }
}

void DocumentSession::forgetDiscard()
{
    m_discardAsked = false;
}

void DocumentSession::forgetRestored()
{
    if (m_restored) {
        QInkDoc::Recovery::removeLeftover(*m_restored);
        m_restored.reset();
    }
}

void DocumentSession::documentShown(const QString &file, const std::optional<QInkDoc::Recovery::FileState> &state)
{
    m_fileState = state;
    m_autosave->documentShown(file);
}

void DocumentSession::newFile()
{
    m_canvas.finishEditing(); // so that maybeSave() knows of the text being written
    const auto noDiscardLeft = qScopeGuard([this]() {
        forgetDiscard();
    });
    if (maybeSave()) {
        discardIfAsked();
        m_canvas.newFile();
        documentShown();
        emit documentReplaced();
    } else {
        // ignore
    }
}

void DocumentSession::setShownElsewhere(std::function<bool(const QString &fileName)> shownElsewhere)
{
    m_shownElsewhere = std::move(shownElsewhere);
}

void DocumentSession::openFile()
{
    m_canvas.finishEditing();
    // A Discard is done only once another document takes this one's place.
    const auto noDiscardLeft = qScopeGuard([this]() {
        forgetDiscard();
    });
    if (!maybeSave()) {
        return;
    }

    QString dir;

    if (m_canvas.editor().document().path().isEmpty()) {
        dir = QDir::homePath();
    } else {
        dir = m_canvas.editor().document().path();
    }

    QString fileName =
        QFileDialog::getOpenFileName(&m_window, tr("Open"), dir, tr("QInk Files and PDFs (*.qink *.moj *.pdf);;QInk Files (*.qink *.moj);;PDF Files (*.pdf)"));

    if (fileName.isNull()) {
        return;
    }

    if (m_shownElsewhere && m_shownElsewhere(fileName)) {
        return;
    }

    if (!loadFile(fileName) && !wasCancelled()) {
        tellOpenFailed(fileName);
    }
}

bool DocumentSession::loadFile(const QString &fileName)
{
    m_cancelled = false;
    const QString folder = QInkDoc::Recovery::defaultFolder();
    std::optional<QInkDoc::Recovery::Leftover> leftover = QInkDoc::Recovery::leftoverFor(folder, fileName);
    if (leftover && !(leftover->claim = QInkDoc::Recovery::claimLeftover(*leftover))) {
        leftover.reset(); // taken by another QInk just now
    }
    if (leftover) {
        const QString when = QLocale().toString(leftover->info.written.toLocalTime(), QLocale::ShortFormat);
        MessageBox box(QMessageBox::Question,
                       tr("Unsaved Changes"),
                       tr("QInk has unsaved changes to this file from %1. Open them?").arg(when),
                       QMessageBox::Yes | QMessageBox::No | QMessageBox::Cancel,
                       &m_window);
        box.setDefaultButton(QMessageBox::Yes);
        box.button(QMessageBox::No)->setText(tr("Discard Them"));
        box.button(QMessageBox::Cancel)->setText(tr("Keep for Later"));
        box.setEscapeButton(QMessageBox::Cancel);
        const int answer = box.exec();
        if (answer == QMessageBox::Yes) {
            if (restore(*leftover)) {
                return true;
            }
            if (m_cancelled) {
                return false; // the older saved file is not what was asked for; the copy is kept
            }
            MessageBox::warning(&m_window,
                                tr("Unsaved Changes"),
                                tr("The unsaved changes could not be opened. They are kept in %1.").arg(QDir::toNativeSeparators(folder)));
        } else if (answer == QMessageBox::No) {
            QInkDoc::Recovery::discardLeftover(folder, *leftover);
        }
        leftover.reset(); // let go of: kept for later, or gone
    }
    // Read into a document of its own, so that a file that cannot be read changes nothing.
    QInkDoc::Document document;
    // Before it is read: a change made meanwhile is noticed when saving.
    const std::optional<QInkDoc::Recovery::FileState> state = QInkDoc::Recovery::fileState(fileName);
    QInkDoc::XoppLosses losses;
    const QString suffix = QFileInfo(fileName).suffix();
    const bool pdf = suffix.compare(u"pdf", Qt::CaseInsensitive) == 0;
    QInkDoc::Pdf::OpenedFile opened;
    const bool loaded = readInBackground(QFileInfo(fileName).fileName(), [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
        if (isQInkFile(fileName) || isMrWriterFile(fileName)) {
            return document.loadQInk(fileName, prompt, &progress);
        }
        if (suffix.compare(u"xoj", Qt::CaseInsensitive) == 0) {
            return document.loadXOJ(fileName, &progress);
        }
        if (suffix.compare(u"xopp", Qt::CaseInsensitive) == 0) {
            return QInkDoc::loadXopp(document, fileName, losses, prompt, &progress);
        }
        if (pdf) {
            if (!QInkDoc::SizeLimit::Gate(&progress).allow({0, QFileInfo(fileName).size()})) {
                return false;
            }
            opened = QInkDoc::Pdf::openFile(fileName, prompt, &progress);
            return opened.source != nullptr;
        }
        return false;
    });
    if (!loaded) {
        if (document.needsNewerVersion()) {
            MessageBox::warning(&m_window,
                                tr("Newer Document Version"),
                                tr("%1 was saved by a newer version of QInk and can only be opened with that version or a later one. "
                                   "The file is unchanged.")
                                    .arg(QFileInfo(fileName).fileName()));
            m_cancelled = true; // said why here: no other message follows
        }
        return false;
    }
    if (pdf) {
        if (isPdfTooLarge(opened, fileName)) {
            return false;
        }
        // A new document to write on, never saved: Save asks where.
        document.pages = QInkDoc::PageList(pagesOf(opened));
        document.setDocumentChanged(true);
        showDocument(std::move(document), losses);
        return true;
    }
    if (QInkDoc::Recovery::isInFolder(folder, fileName)) {
        // A copy of unsaved work, kept or discarded: QInk deletes those, so it is no place to save
        // to. As a copy restored whose file is gone: Save asks where.
        document.setFileName(QString());
        document.setDocumentChanged(true);
        showDocument(std::move(document), losses);
        return true;
    }
    showDocument(std::move(document), losses, fileName, state);
    return true;
}

bool DocumentSession::restore(const QInkDoc::Recovery::Leftover &leftover)
{
    QInkDoc::Document document;
    const QString name = leftover.info.docName.isEmpty() ? tr("Untitled") : leftover.info.docName;
    if (!readInBackground(name, [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
            return document.loadQInk(leftover.copyPath, prompt, &progress);
        })) {
        return false;
    }
    const QString &original = leftover.info.original;
    const std::optional<QInkDoc::Recovery::Fingerprint> now = QInkDoc::Recovery::fingerprint(original);
    const bool fileAsItWas = now && now == leftover.info.fingerprint;
    // Imported from a Xournal file, it had no name of its own, and has none now.
    const bool itsOwnFile = fileAsItWas && (isQInkFile(original) || isMrWriterFile(original));
    document.setFileName(itsOwnFile ? original : QString());
    document.setDocumentChanged(true);
    document.setFromNewerVersion(document.isFromNewerVersion() || leftover.info.fromNewerVersion);
    discardIfAsked(); // the document before, and the copy it was restored from
    // Removed once the window's own copy holds it, or it is saved or discarded; meanwhile claimed,
    // so that no QInk offers it again.
    m_restored = leftover;
    if (!m_restored->claim) {
        m_restored->claim = QInkDoc::Recovery::claimLeftover(leftover);
    }
    showDocument(std::move(document), {}, fileAsItWas ? original : QString(), itsOwnFile ? std::optional(now->state()) : std::nullopt);
    m_restoredStamp = m_autosave->askedStamp();
    return true;
}

void DocumentSession::showDocument(QInkDoc::Document document,
                                   const QInkDoc::XoppLosses &losses,
                                   const QString &file,
                                   const std::optional<QInkDoc::Recovery::FileState> &state)
{
    discardIfAsked();
    const bool fromNewerVersion = document.isFromNewerVersion();
    const std::vector<size_t> unreadable = document.pagesWithUnreadablePictures();
    const bool damaged = document.hasDamagedPicture();
    const bool repaired = document.wasRepaired();
    m_canvas.setDocument(std::move(document));
    documentShown(file, state);
    emit nameChanged();
    emit modified();
    if (fromNewerVersion) {
        warnAboutNewerVersion();
    }
    if (!unreadable.empty()) {
        warnAboutUnreadablePictures(unreadable, damaged);
    }
    if (repaired) {
        warnAboutRepairs();
    }
    tellXoppLosses(tr("Imported with changes"), tr("Some of this Xournal++ document could not be imported as it was:"), losses);
}

void DocumentSession::tellOpenFailed(const QString &fileName)
{
    const QFileInfo file(fileName);
    const QStringList known = {QStringLiteral("qink"), QStringLiteral("moj"), QStringLiteral("pdf"), QStringLiteral("xopp"), QStringLiteral("xoj")};
    QString why;
    if (!file.exists()) {
        why = tr("There is no such file.");
    } else if (file.isDir()) {
        why = tr("It is a folder.");
    } else if (!known.contains(file.suffix(), Qt::CaseInsensitive)) {
        why = tr("QInk opens .qink, .moj and .pdf files, and imports .xopp and .xoj files.");
    } else if (QFile content(fileName); !content.open(QIODevice::ReadOnly)) {
        why = content.errorString();
    } else {
        why = tr("It is damaged, or not the kind of file its name says.");
    }
    MessageBox::warning(&m_window, tr("Open File"), tr("%1 could not be opened.\n%2").arg(QDir::toNativeSeparators(fileName), why));
}

bool DocumentSession::wasCancelled() const
{
    return m_cancelled;
}

void DocumentSession::forgetCancel()
{
    m_cancelled = false;
}

void DocumentSession::warnAboutNewerVersion()
{
    MessageBox::warning(&m_window,
                        tr("Newer Document Version"),
                        tr("This file was saved by a newer version of QInk, or holds something this version does not know. "
                           "Parts of it may not be shown, and a file saved by this version will not have them. "
                           "So that the file keeps them, Save asks for another name."));
}

void DocumentSession::warnAboutRepairs()
{
    MessageBox::warning(&m_window,
                        tr("File Repaired"),
                        tr("Parts of this file could not be used, such as numbers that make no sense or a page longer than 5 m. "
                           "They were put right or left out. So that the file stays as it is, Save asks for another name."));
}

void DocumentSession::warnAboutUnreadablePictures(const std::vector<size_t> &pages, bool damaged)
{
    constexpr size_t MostNamed = 10;
    QStringList numbers;
    for (size_t i = 0; i < std::min(pages.size(), MostNamed); ++i) {
        numbers << QString::number(pages[i]);
    }
    QString list = numbers.join(QStringLiteral(", "));
    if (pages.size() > MostNamed) {
        list += QStringLiteral(", …");
    }
    MessageBox::warning(&m_window,
                        tr("Pictures Not Shown"),
                        tr("Pictures on these pages cannot be shown: %1. They are missing, damaged, or of a kind or size QInk does not read. "
                           "Crossed frames are in their places.")
                                .arg(list)
                            + u' '
                            + (damaged ? tr("So that the file keeps what is left of them, Save asks for another name.")
                                       : tr("What the file holds of them stays in it when you save.")));
}

void DocumentSession::importXournal()
{
    m_canvas.finishEditing();
    const auto noDiscardLeft = qScopeGuard([this]() {
        forgetDiscard();
    });
    if (!maybeSave()) {
        return;
    }

    const QString dir = m_canvas.editor().document().path().isEmpty() ? QDir::homePath() : m_canvas.editor().document().path();
    const QString fileName =
        QFileDialog::getOpenFileName(&m_window, tr("Import Xournal++ or Xournal File"), dir, tr("Xournal++ and Xournal Files (*.xopp *.xoj)"));
    if (fileName.isNull()) {
        return;
    }

    QInkDoc::Document openDocument;
    QInkDoc::XoppLosses losses;
    const bool xopp = QFileInfo(fileName).suffix().compare(u"xopp", Qt::CaseInsensitive) == 0;
    m_cancelled = false;
    const bool loaded = readInBackground(QFileInfo(fileName).fileName(), [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
        return xopp ? QInkDoc::loadXopp(openDocument, fileName, losses, prompt, &progress) : openDocument.loadXOJ(fileName, &progress);
    });
    if (loaded) {
        showDocument(std::move(openDocument), losses);
    } else if (!wasCancelled()) {
        tellOpenFailed(fileName);
    }
}

void DocumentSession::insertPdfFile()
{
    m_canvas.finishEditing();
    const QString dir = m_canvas.editor().document().path().isEmpty() ? QDir::homePath() : m_canvas.editor().document().path();
    const QString fileName = QFileDialog::getOpenFileName(&m_window, tr("Insert PDF"), dir, tr("PDF Files (*.pdf)"));
    if (fileName.isNull()) {
        return;
    }
    if (!insertPdf(fileName) && !wasCancelled()) {
        MessageBox::warning(&m_window, tr("Insert PDF"), tr("%1 could not be read.").arg(QDir::toNativeSeparators(fileName)));
    }
}

bool DocumentSession::isPdfTooLarge(const QInkDoc::Pdf::OpenedFile &opened, const QString &fileName)
{
    constexpr qreal Rounding = 0.5; // of a size given in another unit
    const bool tooLarge = std::any_of(opened.pageSizes.begin(), opened.pageSizes.end(), [](QSizeF size) {
        return std::max(size.width(), size.height()) > QInkDoc::Page::MaxSide + Rounding;
    });
    if (tooLarge) {
        MessageBox::warning(&m_window,
                            tr("Page Too Large"),
                            tr("%1 has a page longer or wider than 5 m (200 inches), which is more than a page may be.").arg(QFileInfo(fileName).fileName()));
        m_cancelled = true;
    }
    return tooLarge;
}

bool DocumentSession::insertPdf(const QString &fileName)
{
    m_cancelled = false;
    m_canvas.finishEditing();
    QInkDoc::Pdf::OpenedFile opened;
    if (!readInBackground(QFileInfo(fileName).fileName(),
                          [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &prompt) {
                              if (!QInkDoc::SizeLimit::Gate(&progress).allow({0, QFileInfo(fileName).size()})) {
                                  return false;
                              }
                              opened = QInkDoc::Pdf::openFile(fileName, prompt, &progress);
                              return opened.source != nullptr;
                          })
        || isPdfTooLarge(opened, fileName)) {
        return false;
    }
    QInkDoc::Editor &editor = m_canvas.editor();
    const size_t first = std::min(m_canvas.currentPage() + 1, editor.document().pages.size());
    std::vector<QInkDoc::Page> pages = pagesOf(opened);
    editor.undoStack().beginMacro(tr("Insert PDF"));
    for (size_t i = 0; i < pages.size(); ++i) {
        editor.undoStack().push(new InsertPageCommand(&editor, first + i, pages[i]));
    }
    editor.undoStack().endMacro();
    m_canvas.scrollDocumentToPageNum(first);
    return true;
}

namespace
{

// While a file is read, QInk's windows take no input: what is done in them meanwhile could be lost
// to the file, or start reading another. The progress dialog, the prompts and their popups are
// windows of their own, and take theirs. Only QInk's windows are a QMainWindow.
class InputWhileReading : public QObject
{
public:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Shortcut:
            // Sent to the action, whose parents lead to its window.
            for (QObject *object = watched; object; object = object->parent()) {
                if (qobject_cast<QMainWindow *>(object)) {
                    return true;
                }
            }
            return false;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
        case QEvent::MouseButtonDblClick:
        case QEvent::MouseMove:
        case QEvent::Wheel:
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
        case QEvent::ShortcutOverride:
        case QEvent::TabletPress:
        case QEvent::TabletMove:
        case QEvent::TabletRelease:
        case QEvent::TouchBegin:
        case QEvent::TouchUpdate:
        case QEvent::TouchEnd:
        case QEvent::ContextMenu:
        case QEvent::DragEnter:
        case QEvent::DragMove:
        case QEvent::Drop:
        case QEvent::NativeGesture: {
            auto *widget = qobject_cast<QWidget *>(watched);
            return widget && qobject_cast<QMainWindow *>(widget->window());
        }
        default:
            return false;
        }
    }
};

}

int DocumentSession::s_reading = 0;

bool DocumentSession::anyReading()
{
    return s_reading > 0;
}

bool DocumentSession::isReading() const
{
    return m_opening != nullptr;
}

void DocumentSession::closeOnceRead()
{
    m_opening->cancel();
    m_closeWhenRead = true;
}

bool DocumentSession::readInBackground(const QString &name, const BackgroundOpen::Read &read, BackgroundOpen::Purpose purpose)
{
    if (anyReading()) {
        // One file at a time: read inside another's reading, it would end before it.
        m_cancelled = true;
        return false;
    }
    InputWhileReading noInput;
    qApp->installEventFilter(&noInput);
    BackgroundOpen opening(&m_window, name, purpose);
    m_opening = &opening;
    ++s_reading;
    const bool done = opening.run(passwordPrompt(), read);
    --s_reading;
    m_opening = nullptr;
    qApp->removeEventFilter(&noInput);
    if (m_closeWhenRead) {
        m_closeWhenRead = false;
        QTimer::singleShot(0, &m_window, &QWidget::close);
    }
    if (purpose == BackgroundOpen::Purpose::Open && opening.progress().stoppedForSize && opening.progress().measured) {
        // Not opened, and said why here: no other message follows.
        const QLocale locale;
        MessageBox box(
            QMessageBox::Warning,
            tr("Document Too Large"),
            tr("%1 needs about %2 of memory; this computer has %3. It was not opened, and the file is unchanged.")
                .arg(name, locale.formattedDataSize(opening.progress().measured->needed()), locale.formattedDataSize(QInkDoc::SizeLimit::machineMemory())),
            QMessageBox::Ok,
            &m_window);
        // Named, as macOS shows no title.
        box.setObjectName(QStringLiteral("documentTooLarge"));
        box.exec();
        m_cancelled = true;
        return false;
    }
    if (opening.cancelled()) {
        m_cancelled = true;
        return false;
    }
    if (opening.outOfMemory()) {
        // Said here as well.
        MessageBox box(QMessageBox::Warning,
                       tr("Not Enough Memory"),
                       (purpose == BackgroundOpen::Purpose::Open
                            ? tr("There is not enough memory to open %1. The file is unchanged. Close other documents or programs, then try again.")
                            : tr("There is not enough memory to export %1. It was not written. Close other documents or programs, then try again."))
                           .arg(name),
                       QMessageBox::Ok,
                       &m_window);
        box.setObjectName(QStringLiteral("notEnoughMemory")); // macOS shows no title
        box.exec();
        m_cancelled = true;
        return false;
    }
    return done;
}

void DocumentSession::setPasswordPrompt(QInkDoc::Pdf::PasswordPrompt prompt)
{
    m_passwordPrompt = std::move(prompt);
}

QInkDoc::Pdf::PasswordPrompt DocumentSession::passwordPrompt()
{
    return [this](const QString &pdfName, bool retry) -> std::optional<QByteArray> {
        std::optional<QByteArray> password = m_passwordPrompt ? m_passwordPrompt(pdfName, retry) : std::nullopt;
        if (!password) {
            m_cancelled = true;
        }
        return password;
    };
}

void DocumentSession::exportPDF()
{
    m_canvas.finishEditing();
    const QString fileName = QFileDialog::getSaveFileName(&m_window, tr("Export PDF"), exportFileName(), tr("Adobe PDF files (*.pdf)"));
    if (fileName.isNull()) {
        return;
    }
    exportPdfTo(fileName);
}

QString DocumentSession::exportFileName() const
{
    const QInkDoc::Document &document = m_canvas.editor().document();
    if (!document.docName().isEmpty()) {
        const QString fileName = document.path() + QLatin1Char('/') + document.docName() + QStringLiteral(".pdf");
        // Saved under the name of a PDF it shows, beside it: never over that PDF.
        // The file is read once, and only if it is as large as a PDF the document shows.
        const QFileInfo existing(fileName);
        std::optional<QString> existingEntry;
        for (const QInkDoc::Page &page : document.pages) {
            if (!page.hasPdf() || !existing.isFile() || existing.size() != page.pdf()->data.size()) {
                continue;
            }
            if (!existingEntry) {
                QFile file(fileName);
                existingEntry = file.open(QIODevice::ReadOnly) ? QInkDoc::pdfEntryName(file.readAll()) : QString();
            }
            if (*existingEntry == page.pdf()->entryName) {
                return document.path() + QLatin1Char('/') + tr("%1 annotated").arg(document.docName()) + QStringLiteral(".pdf");
            }
        }
        return fileName;
    }
    // Never saved: beside the PDF it shows, but never over it (the user may choose that).
    for (const QInkDoc::Page &page : document.pages) {
        if (page.hasPdf() && !page.pdf()->originalName.isEmpty()) {
            const QFileInfo pdf(page.pdf()->originalName);
            return pdf.absolutePath() + QLatin1Char('/') + tr("%1 annotated").arg(pdf.completeBaseName()) + QStringLiteral(".pdf");
        }
    }
    return QDir::homePath();
}

bool DocumentSession::exportPdfTo(const QString &fileName)
{
    m_cancelled = false;
    m_canvas.finishEditing();
    // Written on a thread from a copy, which shares the window's pages (ADR 0040).
    const QInkDoc::Document document = m_canvas.snapshot();
    QString error;
    const bool written = readInBackground(
        QFileInfo(fileName).fileName(),
        [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
            return QInkDoc::PdfExport::write(document, fileName, &error, &progress);
        },
        BackgroundOpen::Purpose::Export);
    if (!written) {
        // Cancelled, or refused while another file is read: nothing more to say.
        if (!m_cancelled) {
            MessageBox::warning(&m_window, tr("Export PDF"), tr("Could not export %1.\n%2").arg(QDir::toNativeSeparators(fileName), error));
        }
        return false;
    }
    return true;
}

bool DocumentSession::exportXournalpp()
{
    QString fileName = QDir::homePath();
    if (!m_canvas.editor().document().docName().isEmpty()) {
        fileName = m_canvas.editor().document().path() + QLatin1Char('/') + m_canvas.editor().document().docName() + QStringLiteral(".xopp");
    }
    fileName = QFileDialog::getSaveFileName(&m_window, tr("Export Xournal++ File"), fileName, tr("Xournal++ Files (*.xopp)"));
    if (fileName.isNull()) {
        return false;
    }
    if (QFileInfo(fileName).suffix().isEmpty()) {
        fileName.append(QStringLiteral(".xopp"));
    }

    return exportXournalppTo(fileName);
}

bool DocumentSession::exportXournalppTo(const QString &fileName)
{
    m_cancelled = false;
    m_canvas.finishEditing();
    // Written on a thread from a copy, which shares the window's pages (ADR 0040).
    QInkDoc::Document document = m_canvas.snapshot();
    const QString name = QFileInfo(fileName).fileName();
    QInkDoc::XoppLosses losses;
    std::optional<QInkDoc::SizeLimit::Size> tooLarge;
    bool written = readInBackground(
        name,
        [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
            progress.stopIfTooLargeToOpen = true;
            const bool saved = QInkDoc::saveXopp(document, fileName, losses, &progress);
            if (!saved && progress.stoppedForSize && progress.measured) {
                tooLarge = progress.measured;
            }
            return saved;
        },
        BackgroundOpen::Purpose::Export);
    // Asked here, on the main thread, once the thread has ended.
    if (!written && tooLarge) {
        const QLocale locale;
        MessageBox box(QMessageBox::Warning,
                       tr("Export Very Large Document"),
                       tr("%1 will need at least %2 of memory to open; this computer has %3, so QInk will not be able to open it here. Save it anyway?")
                           .arg(name, locale.formattedDataSize(tooLarge->needed()), locale.formattedDataSize(QInkDoc::SizeLimit::machineMemory())),
                       QMessageBox::Save | QMessageBox::Cancel,
                       &m_window);
        box.setDefaultButton(QMessageBox::Save);
        box.setObjectName(QStringLiteral("exportVeryLargeDocument"));
        if (box.exec() != QMessageBox::Save) {
            return false;
        }
        losses.clear();
        written = readInBackground(
            name,
            [&](QInkDoc::LoadProgress &progress, const QInkDoc::Pdf::PasswordPrompt &) {
                return QInkDoc::saveXopp(document, fileName, losses, &progress);
            },
            BackgroundOpen::Purpose::Export);
    }
    if (!written && m_cancelled) {
        return false; // cancelled, or refused while another file is read: nothing more to say
    }
    if (!written) {
        MessageBox::warning(&m_window, tr("Export Xournal++ File"), tr("Couldn't write %1.").arg(QDir::toNativeSeparators(fileName)));
        return false;
    }
    tellXoppLosses(tr("Exported with changes"), tr("Xournal++ cannot show some of this document as it is:"), losses);
    return true;
}

QString DocumentSession::xoppLossMessage(const QInkDoc::XoppLosses &losses)
{
    using QInkDoc::XoppLoss;
    QStringList lines;
    for (XoppLoss loss : losses) {
        switch (loss) {
        case XoppLoss::PdfBackground:
            lines.append(tr("PDF backgrounds: the PDF was not found where the file names it nor beside it, so those pages are blank."));
            break;
        case XoppLoss::ImageBackground:
            lines.append(tr("Picture backgrounds: those pages are blank."));
            break;
        case XoppLoss::MergedLayers:
            lines.append(tr("Layers: merged into one on each page."));
            break;
        case XoppLoss::Audio:
            lines.append(tr("Audio recordings: left out."));
            break;
        case XoppLoss::LatexPicture:
            lines.append(tr("LaTeX formulas: imported as pictures, without their LaTeX."));
            break;
        case XoppLoss::LatexLeftOut:
            lines.append(tr("LaTeX formulas stored as PDF: left out."));
            break;
        case XoppLoss::ImageLeftOut:
            lines.append(tr("Images QInk cannot read or draw: left out."));
            break;
        case XoppLoss::UprightText:
            lines.append(tr("Rotated or stretched text: saved upright."));
            break;
        case XoppLoss::TextStyle:
            lines.append(tr("Underlined, struck out or stretched text, and unusual weights: saved without them."));
            break;
        case XoppLoss::SeeThroughColor:
            lines.append(tr("See-through colors: strokes saved as see-through as Xournal++'s highlighter, texts and pages opaque."));
            break;
        case XoppLoss::PdfAsPicture:
            lines.append(tr("Pages of a second PDF: saved as pictures, as Xournal++ shows one PDF a document."));
            break;
        case XoppLoss::ControlCharacters:
            lines.append(tr("Control characters in texts: left out, or made line breaks."));
            break;
        case XoppLoss::PdfUnreadable:
            lines.append(tr("PDF backgrounds: the PDF could not be read, or lacks those pages, so those pages are blank."));
            break;
        case XoppLoss::PdfNotTaken:
            lines.append(tr("PDF backgrounds: the PDF in another folder was not used, so those pages are blank."));
            break;
        case XoppLoss::Repaired:
            lines.append(tr("Damaged parts: numbers that make no sense, or pages longer than 5 m, were put right or left out."));
            break;
        case XoppLoss::ImageMadeSmaller:
            lines.append(tr("Very large images: made smaller."));
            break;
        }
    }
    return lines.join(QLatin1Char('\n'));
}

void DocumentSession::tellXoppLosses(const QString &title, const QString &intro, const QInkDoc::XoppLosses &losses)
{
    const QString message = xoppLossMessage(losses);
    if (!message.isEmpty()) {
        MessageBox::information(&m_window, title, intro + QStringLiteral("\n\n") + message);
    }
}
