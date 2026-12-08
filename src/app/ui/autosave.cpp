// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/autosave.h"
#include "app/canvas/widget.h"
#include "core/formats/gzip.h"

#include <QDir>
#include <QFileInfo>

Autosave::Autosave(Widget &canvas, const QString &folder, QObject *parent)
    : QObject(parent)
    , m_canvas(canvas)
    , m_writer(std::make_unique<QInkDoc::Recovery::Writer>(folder))
{
    m_idle.setSingleShot(true);
    m_idle.setInterval(3000);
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
}

Autosave::~Autosave() = default;

void Autosave::setDelays(int idleMs, int ceilingMs)
{
    m_idle.setInterval(idleMs);
    m_ceilingMs = ceilingMs;
}

void Autosave::documentShown(const QString &file)
{
    if (!m_writer) {
        return;
    }
    ++m_document;
    const QInkDoc::Document &document = m_canvas.editor().document();
    m_writer->begin(document.docName(), file.isEmpty() ? originalFile() : QFileInfo(file).absoluteFilePath());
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

void Autosave::saved(const QString &fileName)
{
    if (!m_writer) {
        return;
    }
    m_writer->setOriginal(fileName);
}

void Autosave::discard()
{
    if (!m_writer) {
        return;
    }
    if (hasUnsavedChanges() && m_protected != m_changes) {
        write();
        m_writer->finish();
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
    m_saving.push_back(Saving{fileName, m_changes, m_document});
    if (m_writer) {
        m_writer->save(m_canvas.snapshot(), fileName, m_changes);
    } else {
        // Stopped: the window is closing, nothing waits for a thread.
        const std::optional<QByteArray> data = m_canvas.snapshot().qinkFileData();
        const bool ok = data && QInkDoc::writeFileSafely(fileName, *data);
        m_saving.pop_back();
        emit saveFinished(fileName, ok, true);
    }
}

bool Autosave::isSaving() const
{
    return !m_saving.empty();
}

void Autosave::finishSaves()
{
    if (m_writer) {
        m_writer->finish();
    }
    saveDone();
}

void Autosave::saveDone()
{
    if (!m_writer) {
        return;
    }
    for (const QInkDoc::Recovery::Writer::SaveResult &result : m_writer->takeSaveResults()) {
        if (m_saving.empty()) {
            break;
        }
        const Saving saving = m_saving.front();
        m_saving.pop_front();
        if (result.ok && saving.document == m_document) {
            QInkDoc::Editor &editor = m_canvas.editor();
            m_writer->setOriginal(result.fileName);
            if (saving.stamp == m_changes && !m_canvas.hasUnsavedText()) {
                editor.setSaved(); // the copy goes, after the save on the writer's thread
            } else {
                // The file has less than the canvas: no point of the undo history is what it holds
                // but the one written, which the undo stack cannot be told of.
                editor.undoStack().resetClean();
            }
        }
        emit saveFinished(result.fileName, result.ok, saving.document == m_document);
    }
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
    if (!m_writer || !m_due || m_canvas.gestureUnderWay()) {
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

QString Autosave::originalFile() const
{
    const QInkDoc::Document &document = m_canvas.editor().document();
    if (document.docName().isEmpty()) {
        return {};
    }
    return QDir(document.path()).filePath(document.docName() + QStringLiteral(".qink"));
}
