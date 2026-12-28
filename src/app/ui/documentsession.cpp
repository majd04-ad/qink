// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/documentsession.h"
#include "app/canvas/widget.h"
#include "app/ui/autosave.h"
#include "app/ui/plaintext.h"
#include "core/formats/sizelimit.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QLocale>
#include <QPushButton>

namespace
{

const QString QInkSuffix = QStringLiteral(".qink");

// The only file Save writes.
bool isQInkFile(const QString &fileName)
{
    return fileName.endsWith(QInkSuffix, Qt::CaseInsensitive);
}

}

DocumentSession::DocumentSession(Widget &canvas, QWidget &window)
    : QObject(&window)
    , m_canvas(canvas)
    , m_window(window)
{
    m_autosave = new Autosave(m_canvas, QInkDoc::Recovery::defaultFolder(), this);
    // A failed copy is told in a message box the first time.
    connect(m_autosave, &Autosave::failed, this, [this](const QString &message) {
        m_copiesFail = true;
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

void DocumentSession::holdRestored(const QInkDoc::Recovery::Leftover &leftover)
{
    m_restored = leftover;
    if (!m_restored->claim) {
        m_restored->claim = QInkDoc::Recovery::claimLeftover(leftover);
    }
}

void DocumentSession::restoredShown()
{
    m_restoredStamp = m_autosave->askedStamp();
}
