// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef AUTOSAVE_H
#define AUTOSAVE_H

#include "core/formats/recoverywriter.h"

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <memory>

class Widget;

// Keeps a recovery copy of a window's document while it has unsaved changes (ADR 0032): a few
// seconds after the last change, and during long work at least every so often, always between
// strokes. The canvas gives a snapshot; a Recovery::Writer writes it on its own thread. Saving
// removes the copy, as does undoing back to what was saved; Discard keeps it in discarded/.
class Autosave : public QObject
{
    Q_OBJECT

public:
    // Copies go into folder.
    Autosave(Widget &canvas, const QString &folder, QObject *parent = nullptr);
    ~Autosave() override;

    // How long after the last change a copy is written, and how long changes may go on without
    // one: 3 and 45 seconds.
    void setDelays(int idleMs, int ceilingMs);

    // A document was put on the canvas (new, opened, imported, restored or cloned): copies of it
    // from now on, written at once if it is unsaved already. file: the file it was opened from,
    // if any; otherwise the one Save would write.
    void documentShown(const QString &file = QString());
    // The document was saved as fileName.
    void saved(const QString &fileName);
    // The document is let go of without saving: its copy, brought up to date, goes to discarded/.
    void discard();
    // Writes a copy now if changes are not in one, unless a stroke or drag is under way (then
    // when it ends).
    void writeNow();
    // Returns once every copy asked for is written; copies due later are still written then.
    void finish();
    // Writes what was asked, then no more copies: the window closed.
    void stop();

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

private:
    void changed();
    void modifiedChanged();
    // Writes if a copy is due, needed, and no gesture is under way.
    void writeIfDue();
    void write();
    bool hasUnsavedChanges() const;
    QString originalFile() const;

    Widget &m_canvas;
    std::unique_ptr<QInkDoc::Recovery::Writer> m_writer;
    QTimer m_idle;
    QElapsedTimer m_unprotectedSince; // valid while changes are in no copy asked for
    int m_ceilingMs = 45000;
    bool m_due = false;
    quint64 m_changes = 0; // goes up with every change
    quint64 m_asked = 0; // the changes in the last copy asked for
    quint64 m_protected = 0; // the changes in the copy written
};

#endif // AUTOSAVE_H
