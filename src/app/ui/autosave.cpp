// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/autosave.h"
#include "app/canvas/widget.h"
#include "app/ui/plaintext.h"
#include "core/formats/safewrite.h"

#include <QEventLoop>
#include <QFileInfo>
#include <QProgressDialog>
#include <QScopeGuard>

#include <algorithm>
#include <limits>
#include <new>
#include <utility>

Autosave::Autosave(Widget &canvas, const QString &folder, QObject *parent)
    : QObject(parent)
    , m_canvas(canvas)
    , m_writer(std::make_unique<QInkDoc::Recovery::Writer>(folder))
{
    m_idle.setSingleShot(true);
    m_idle.setInterval(IdleMilliseconds);
    connect(&m_idle, &QTimer::timeout, this, [this]() {
        m_due = true;
        writeIfDue();
    });
    connect(m_writer.get(), &QInkDoc::Recovery::Writer::written, this, [this](quint64 stamp) {
        m_protected = std::max(m_protected, stamp);
        emit written(stamp);
    });
    connect(m_writer.get(), &QInkDoc::Recovery::Writer::failed, this, &Autosave::failed);
    connect(m_writer.get(), &QInkDoc::Recovery::Writer::saveDone, this, &Autosave::saveDone);

    QInkDoc::Editor &editor = m_canvas.editor();
    connect(&editor.undoStack(), &QUndoStack::indexChanged, this, &Autosave::changed);
    connect(&m_canvas, &Widget::unsavedTextChanged, this, &Autosave::changed);
    connect(&editor, &QInkDoc::Editor::modifiedChanged, this, &Autosave::modifiedChanged);
    connect(&m_canvas, &Widget::stateChanged, this, &Autosave::writeIfDue);
    connect(&m_canvas, &Widget::gestureFinished, this, &Autosave::writeIfDue);
    connect(&m_canvas, &Widget::hidden, this, &Autosave::windowLeft);
    connect(&m_canvas, &Widget::stateChanged, this, &Autosave::askHeldTooLarge);
    connect(&m_canvas, &Widget::gestureFinished, this, &Autosave::askHeldTooLarge);
}

Autosave::~Autosave() = default;

void Autosave::setDelays(int idleMs, int ceilingMs)
{
    m_idle.setInterval(idleMs);
    m_ceilingMs = ceilingMs;
}

int Autosave::idleDelay() const
{
    return m_idle.interval();
}

int Autosave::ceilingDelay() const
{
    return m_ceilingMs;
}

void Autosave::documentShown(const QString &file)
{
    if (!m_writer) {
        return;
    }
    ++m_document;
    const QInkDoc::Document &document = m_canvas.editor().document();
    m_writer->begin(document.docName(), file.isEmpty() ? document.fileName() : QFileInfo(file).absoluteFilePath());
    m_idle.stop();
    m_unprotectedSince.invalidate();
    m_due = false;
    m_asked = m_protected = m_changes;
    if (hasUnsavedChanges()) {
        // Restored, cloned or imported: nothing of it is kept anywhere yet.
        ++m_changes;
        write();
    }
}

void Autosave::discard()
{
    if (!m_writer) {
        return;
    }
    m_writer->discard();
    m_idle.stop();
    m_unprotectedSince.invalidate();
    m_due = false;
    m_asked = m_protected = m_changes;
}

void Autosave::writeNow()
{
    m_due = true;
    writeIfDue();
}

void Autosave::windowLeft()
{
    m_due = true;
    writeDue();
}

void Autosave::finish()
{
    if (m_writer) {
        m_writer->finish();
    }
}

void Autosave::stop()
{
    m_idle.stop();
    finishSaves();
    disconnect(&m_canvas, nullptr, this, nullptr);
    disconnect(&m_canvas.editor(), nullptr, this, nullptr);
    disconnect(&m_canvas.editor().undoStack(), nullptr, this, nullptr);
    m_writer.reset(); // its thread ends
}

void Autosave::save(const QString &fileName)
{
    const Saving saving{m_changes, m_document, fileName};
    const bool confirmed = m_tooLargeConfirmed == m_document;
    if (!m_writer) {
        // Stopped: the window is closing, nothing waits for a thread.
        const QInkDoc::Document snapshot = m_canvas.snapshot();
        QInkDoc::LoadProgress progress;
        progress.stopIfTooLargeToOpen = !confirmed;
        bool ok = false;
        bool outOfMemory = false;
        try {
            const auto write = [&snapshot, &fileName](QInkDoc::LoadProgress *watched) {
                QInkDoc::SafeFile file(fileName);
                return file.open() && snapshot.writeQInkFile(file.device(), QInkDoc::PdfStorage::Inside, nullptr, watched) && file.commit();
            };
            ok = write(&progress);
            if (progress.stoppedForSize && progress.measured) {
                if (m_tooLargeQuestion && !m_tooLargeQuestion(fileName, *progress.measured)) {
                    finishSave(fileName, false, saving, true);
                    return;
                }
                m_tooLargeConfirmed = m_document;
                ok = write(nullptr);
            }
        } catch (const std::bad_alloc &) {
            outOfMemory = true; // the file is as it was
        }
        finishSave(fileName, ok, saving, false, ok ? QInkDoc::Recovery::fileState(fileName) : std::nullopt, outOfMemory);
        return;
    }
    const quint64 id = ++m_lastSaveId;
    m_saving.emplace(id, saving);
    m_writer->save(m_canvas.snapshot(), fileName, id, confirmed);
}

void Autosave::setTooLargeQuestion(std::function<bool(const QString &fileName, const QInkDoc::SizeLimit::Size &size)> question)
{
    m_tooLargeQuestion = std::move(question);
}

void Autosave::tooLarge(const QString &fileName, const Saving &saving, const QInkDoc::SizeLimit::Size &size)
{
    if (saving.document != m_document) {
        // Another document is shown now: it is not asked about one gone.
        finishSave(fileName, false, saving, true);
        return;
    }
    if (m_tooLargeConfirmed == m_document) {
        // Confirmed meanwhile, for a save asked after this one.
        finishSave(fileName, false, saving, true);
        return;
    }
    if (m_heldTooLarge) {
        // Asked about once: the later save stands for both.
        finishSave(m_heldTooLarge->fileName, false, m_heldTooLarge->saving, true);
    }
    m_heldTooLarge = HeldTooLarge{fileName, saving, size};
    askHeldTooLarge();
}

void Autosave::setPenBusy(std::function<bool()> penBusy)
{
    m_penBusy = std::move(penBusy);
}

void Autosave::askHeldTooLarge()
{
    // Not while the pen is down: the question would take the rest of the stroke. Asked when it
    // lifts, or at once while the window waits for its saves (it takes no input then). Never a
    // second question over the first: a save done meanwhile waits for its answer.
    if (!m_heldTooLarge || m_askingTooLarge || (!m_finishingSaves && (m_penBusy ? m_penBusy() : m_canvas.gestureUnderWay()))) {
        return;
    }
    const HeldTooLarge asking = *std::exchange(m_heldTooLarge, std::nullopt);
    m_askingTooLarge = asking;
    bool save = asking.saving.document == m_document;
    if (save && m_tooLargeQuestion) {
        // Runs an event loop: saves finishing meanwhile are held (tooLarge) for this answer.
        save = m_tooLargeQuestion(asking.fileName, asking.size);
    }
    const HeldTooLarge asked = *std::exchange(m_askingTooLarge, std::nullopt);
    // Held meanwhile: the answer is theirs too. Saved, the save asked again below has what they
    // have; cancelled, they are not written either.
    if (m_heldTooLarge && m_heldTooLarge->saving.document == asked.saving.document) {
        const HeldTooLarge meanwhile = *std::exchange(m_heldTooLarge, std::nullopt);
        finishSave(meanwhile.fileName, false, meanwhile.saving, true);
    }
    if (!save) {
        finishSave(asked.fileName, false, asked.saving, true);
        askHeldTooLarge(); // one of another document, if any
        return;
    }
    m_tooLargeConfirmed = m_document;
    saveAgainConfirmed(asked.fileName);
}

void Autosave::saveAgainConfirmed(const QString &fileName)
{
    // What is on the canvas now: it has all the held one had, and maybe more.
    save(fileName);
}

bool Autosave::fileHoldsWhatItDid(const QInkDoc::Recovery::FileState &state) const
{
    // The fingerprint the recovery copy's description has, if it is of the file in that state.
    const std::optional<QInkDoc::Recovery::Fingerprint> then = m_writer ? m_writer->originalFingerprint() : std::nullopt;
    if (!then || then->state() != state) {
        return false;
    }
    const std::optional<QInkDoc::Recovery::Fingerprint> now = QInkDoc::Recovery::fingerprint(m_canvas.editor().document().fileName());
    return now && now->sha256 == then->sha256;
}

bool Autosave::isSaving() const
{
    for (const auto &waiting : {m_heldTooLarge, m_askingTooLarge}) {
        if (waiting && waiting->saving.document == m_document) {
            return true;
        }
    }
    return std::any_of(m_saving.cbegin(), m_saving.cend(), [this](const auto &entry) {
        return entry.second.document == m_document;
    });
}

void Autosave::finishSaves()
{
    // A save past the limit is asked about now, the pen down or not: the window waits for it.
    m_finishingSaves = true;
    const auto finishing = qScopeGuard([this]() {
        m_finishingSaves = false;
    });
    askHeldTooLarge();
    saveDone(); // those done already
    if (!m_writer || m_saving.empty()) {
        return;
    }
    QProgressDialog dialog(tr("Saving %1…").arg(QFileInfo(m_saving.begin()->second.fileName).fileName()), QString(), 0, 100, m_canvas.window());
    showPlainText(dialog);
    dialog.setCancelButton(nullptr); // the file is written whole, or the save fails
    dialog.setWindowModality(Qt::ApplicationModal);
    // Shown by the timer below, not by the dialog itself.
    dialog.setMinimumDuration(std::numeric_limits<int>::max());
    dialog.setAutoClose(false);
    dialog.setAutoReset(false);
    QTimer showTimer;
    showTimer.setSingleShot(true);
    connect(&showTimer, &QTimer::timeout, &dialog, &QWidget::show);
    QEventLoop loop;
    connect(m_writer.get(), &QInkDoc::Recovery::Writer::saveProgress, &dialog, [&dialog, this](quint64 id, int percent) {
        if (!m_saving.empty() && id == m_saving.begin()->first) {
            dialog.setValue(percent);
        }
    });
    connect(m_writer.get(), &QInkDoc::Recovery::Writer::saveDone, &loop, [&loop, this]() {
        saveDone();
        if (m_saving.empty()) {
            loop.quit();
        }
    });
    saveDone(); // one done before the connection
    if (!m_saving.empty()) {
        showTimer.start(ShowSavingAfterMilliseconds);
        loop.exec(QEventLoop::ExcludeUserInputEvents);
    }
    // The loop ended early: the application is quitting. The saves still end first, a save asked
    // again after its question too.
    while (m_writer && !m_saving.empty()) {
        m_writer->finish();
        saveDone();
    }
}

void Autosave::saveDone()
{
    // One at a time: what a result sets off may come back here, and finds the next one.
    while (m_writer) {
        const std::optional<QInkDoc::Recovery::Writer::SaveResult> result = m_writer->takeSaveResult();
        if (!result) {
            return;
        }
        const auto found = m_saving.find(result->id);
        if (found == m_saving.end()) {
            continue;
        }
        const Saving saving = found->second;
        m_saving.erase(found);
        // Back within the limit: the next time past it is asked about again.
        if (result->measured && saving.document == m_document && QInkDoc::SizeLimit::verdict(*result->measured) != QInkDoc::SizeLimit::Verdict::Stop) {
            m_tooLargeConfirmed.reset();
        }
        if (result->tooLarge && result->measured) {
            tooLarge(result->fileName, saving, *result->measured);
            continue;
        }
        finishSave(result->fileName, result->ok, saving, false, result->state, result->outOfMemory);
    }
}

void Autosave::finishSave(const QString &fileName,
                          bool ok,
                          const Saving &saving,
                          bool cancelled,
                          const std::optional<QInkDoc::Recovery::FileState> &state,
                          bool outOfMemory)
{
    const bool shown = saving.document == m_document;
    if (ok && shown) {
        if (m_writer) {
            m_writer->setOriginal(fileName);
        }
        if (saving.stamp == m_changes && !m_canvas.hasUnsavedText()) {
            m_canvas.editor().setSaved(); // the copy goes, after the save on the writer's thread
        } else {
            // The file has less than the canvas: no point of the undo history is what it holds
            // but the one written, which the undo stack cannot be told of.
            m_canvas.editor().undoStack().resetClean();
            if (hasUnsavedChanges()) {
                // Undone back to the file as it was, the copy was removed: what is on the canvas
                // is now in no file. Kept again at once.
                keepAgain();
            }
        }
    }
    if (!ok && shown && !isSaving() && !isProtected() && hasUnsavedChanges()) {
        keepAgain(); // the save let go of the copy that was waiting, for the file was to have it all
    }
    emit saveFinished(fileName, ok, shown, cancelled, state, outOfMemory);
}

bool Autosave::isProtected() const
{
    return m_protected == m_changes;
}

bool Autosave::isRunning() const
{
    return m_writer != nullptr;
}

quint64 Autosave::askedStamp() const
{
    return m_asked;
}

QInkDoc::Recovery::Writer &Autosave::writer()
{
    return *m_writer;
}

void Autosave::changed()
{
    ++m_changes;
    if (!m_unprotectedSince.isValid()) {
        m_unprotectedSince.start();
    }
    if (m_unprotectedSince.elapsed() >= m_ceilingMs) {
        m_due = true;
        writeIfDue();
    } else {
        m_idle.start();
    }
}

void Autosave::keepAgain()
{
    // The document did not change: a save already waiting still has all of it.
    m_asked = m_protected = m_changes - 1;
    writeNow();
}

void Autosave::modifiedChanged()
{
    if (hasUnsavedChanges()) {
        return;
    }
    // Saved, or back to what was saved: the file has it all.
    if (!m_writer) {
        return;
    }
    m_idle.stop();
    m_unprotectedSince.invalidate();
    m_due = false;
    m_writer->remove();
    m_asked = m_protected = m_changes;
}

void Autosave::writeIfDue()
{
    if (!m_canvas.gestureUnderWay()) {
        writeDue();
    }
}

void Autosave::writeDue()
{
    if (!m_writer || !m_due) {
        return;
    }
    m_due = false;
    if (hasUnsavedChanges() && m_asked != m_changes) {
        write();
    }
}

void Autosave::write()
{
    m_idle.stop();
    m_unprotectedSince.invalidate();
    m_asked = m_changes;
    m_writer->write(m_canvas.snapshot(), m_changes);
}

bool Autosave::hasUnsavedChanges() const
{
    return m_canvas.editor().isModified() || m_canvas.hasUnsavedText();
}
