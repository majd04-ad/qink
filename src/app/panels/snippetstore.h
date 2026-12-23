// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef SNIPPETSTORE_H
#define SNIPPETSTORE_H

#include "core/model/selection.h"

#include <QFileSystemWatcher>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

#include <optional>

// A drawing kept in the side panel's Saved tab: its elements, their box's top left at (0, 0).
struct Snippet {
    QString id; // its file's base name
    QInkDoc::Selection elements;
};

// The drawings kept for every document: one QInk document of one page per drawing in a folder, so
// that each can be opened as a document too. Every QInk process watches the folder, so that what
// one keeps or deletes the others show at once. A file is written whole or not at all.
class SnippetStore : public QObject
{
    Q_OBJECT
public:
    explicit SnippetStore(const QString &folder, QObject *parent = nullptr);
    // The store in QInk's data folder, one per process.
    static SnippetStore &shared();

    // Newest first.
    const QList<Snippet> &snippets() const;
    // The drawing kept, by its id; nothing when it could not be written.
    std::optional<QString> add(const QInkDoc::Selection &elements);
    // False when it is gone already.
    bool remove(const QString &id);
    const Snippet *find(const QString &id) const;

Q_SIGNALS:
    void changed();

private:
    // Reads the folder again; tells when what it holds changed.
    void reload();
    // The folder, for what other QInks add and remove, and the one above it, for the folder itself.
    void watch();
    QString fileName(const QString &id) const;

    QString m_folder;
    QList<Snippet> m_snippets;
    QSet<QString> m_unreadable; // ids of files that are no drawings, not read again
    QFileSystemWatcher m_watcher;
};

#endif // SNIPPETSTORE_H
