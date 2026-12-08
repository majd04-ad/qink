// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/ui/autosave.h"
#include "app/canvas/widget.h"

#include <QDir>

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
        emit written();
    });
    connect(m_writer.get(), &QInkDoc::Recovery::Writer::failed, this, &Autosave::failed);

    QInkDoc::Editor &editor = m_canvas.editor();
    connect(&editor.undoStack(), &QUndoStack::indexChanged, this, &Autosave::changed);
    connect(&m_canvas, &Widget::unsavedTextChanged, this, &Autosave::changed);
    connect(&editor, &QInkDoc::Editor::modifiedChanged, this, &Autosave::modifiedChanged);
    connect(&m_canvas, &Widget::stateChanged, this, &Autosave::writeIfDue);
}

Autosave::~Autosave() = default;

void Autosave::setDelays(int idleMs, int ceilingMs)
{
    m_idle.setInterval(idleMs);
    m_ceilingMs = ceilingMs;
}

void Autosave::documentShown()
{
    const QInkDoc::Document &document = m_canvas.editor().document();
    m_writer->begin(document.docName(), originalFile());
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
    m_writer->setOriginal(fileName);
}

void Autosave::discard()
{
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
    m_idle.stop();
    m_writer->finish();
}

bool Autosave::isProtected() const
{
    return m_protected == m_changes;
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
    m_idle.stop();
    m_unprotectedSince.invalidate();
    m_due = false;
    m_writer->remove();
    m_asked = m_protected = m_changes;
}

void Autosave::writeIfDue()
{
    if (!m_due || gestureUnderWay()) {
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

bool Autosave::gestureUnderWay() const
{
    using State = Widget::State;
    switch (m_canvas.currentState()) {
    case State::DRAWING:
    case State::HIGHLIGHTING:
    case State::SHAPING:
    case State::SELECTING:
    case State::MOVING_SELECTION:
    case State::RESIZING_SELECTION:
    case State::ROTATING_SELECTION:
        return true;
    case State::IDLE:
    case State::TEXTING:
    case State::SELECTED:
        return false;
    }
    return false;
}

QString Autosave::originalFile() const
{
    const QInkDoc::Document &document = m_canvas.editor().document();
    if (document.docName().isEmpty()) {
        return {};
    }
    return QDir(document.path()).filePath(document.docName() + QStringLiteral(".qink"));
}
