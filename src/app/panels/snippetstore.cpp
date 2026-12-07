// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/snippetstore.h"
#include "core/formats/clipboardformat.h"
#include "core/formats/gzip.h"
#include "core/logging.h"
#include "core/model/document.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QStandardPaths>

namespace
{

const QString Suffix = QStringLiteral(".qink");

}

SnippetStore::SnippetStore(const QString &folder, QObject *parent)
    : QObject(parent)
    , m_folder(folder)
{
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &SnippetStore::reload);
    watch();
    reload();
}

SnippetStore &SnippetStore::shared()
{
    static SnippetStore *store =
        new SnippetStore(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/snippets"), QCoreApplication::instance());
    return *store;
}

const QList<Snippet> &SnippetStore::snippets() const
{
    return m_snippets;
}

const Snippet *SnippetStore::find(const QString &id) const
{
    for (const Snippet &snippet : m_snippets) {
        if (snippet.id == id) {
            return &snippet;
        }
    }
    return nullptr;
}

QString SnippetStore::fileName(const QString &id) const
{
    return m_folder + u'/' + id + Suffix;
}

void SnippetStore::watch()
{
    if (m_watcher.directories().isEmpty() && QFileInfo(m_folder).isDir()) {
        m_watcher.addPath(m_folder);
    }
}

std::optional<QString> SnippetStore::add(const QInkDoc::Selection &elements)
{
    if (elements.elements().empty() || !QDir().mkpath(m_folder)) {
        return std::nullopt;
    }
    watch();
    // The time first, so that the names sort oldest to newest; a random part for two at once.
    const QString id = QStringLiteral("%1-%2")
                           .arg(QDateTime::currentMSecsSinceEpoch(), 15, 10, QLatin1Char('0'))
                           .arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    if (!QInkDoc::writeGzipFile(fileName(id), QInkDoc::Clipboard::elementsXml(elements))) {
        qCWarning(lcDocument) << "Could not keep the drawing in" << m_folder;
        return std::nullopt;
    }
    reload();
    return id;
}

bool SnippetStore::remove(const QString &id)
{
    if (!find(id) || !QFile::remove(fileName(id))) {
        reload(); // gone already, perhaps by another QInk
        return false;
    }
    reload();
    return true;
}

void SnippetStore::reload()
{
    QStringList names = QDir(m_folder).entryList({QStringLiteral("*") + Suffix}, QDir::Files, QDir::Name);
    std::reverse(names.begin(), names.end()); // newest first
    QList<Snippet> read;
    for (const QString &name : std::as_const(names)) {
        const QString id = name.chopped(Suffix.size());
        // Unchanged drawings are not read again: a file is never changed, only added or removed.
        if (const Snippet *known = find(id)) {
            read.append(*known);
            continue;
        }
        QInkDoc::Document document;
        if (!document.loadQInk(fileName(id)) || document.pages.front().elements().empty()) {
            qCDebug(lcDocument) << "Not a kept drawing:" << fileName(id);
            continue;
        }
        Snippet snippet{id, QInkDoc::Selection()};
        snippet.elements.appendElements(document.pages.front().elements());
        snippet.elements.finalize();
        read.append(snippet);
    }
    QStringList before;
    QStringList after;
    for (const Snippet &snippet : std::as_const(m_snippets)) {
        before << snippet.id;
    }
    for (const Snippet &snippet : std::as_const(read)) {
        after << snippet.id;
    }
    m_snippets = read;
    watch();
    if (before != after) {
        Q_EMIT changed();
    }
}
