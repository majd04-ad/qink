// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/panels/snippetstore.h"
#include "core/formats/clipboardformat.h"
#include "core/logging.h"
#include "core/model/document.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRandomGenerator>
#include <QSet>
#include <QStandardPaths>

namespace
{

const QString Suffix = QStringLiteral(".qink");
// A name's time, in milliseconds, takes this many digits.
constexpr int TimeDigits = 15;

}

SnippetStore::SnippetStore(const QString &folder, QObject *parent)
    : QObject(parent)
    , m_folder(folder)
{
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &SnippetStore::reload);
    // Made at once, so that it is watched before any QInk keeps the first drawing in it.
    QDir().mkpath(m_folder);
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
    if (const QStringList watched = m_watcher.directories(); !watched.isEmpty()) {
        m_watcher.removePaths(watched); // a folder renamed is still watched, by its old name
    }
    // The nearest folder there is above, which tells when this one is renamed or comes back. Looked
    // for again once watched: one nearer may have come in between.
    const auto nearest = [this] {
        QString above = QFileInfo(m_folder).path();
        while (!QFileInfo(above).isDir() && QFileInfo(above).path() != above) {
            above = QFileInfo(above).path();
        }
        return above;
    };
    QString watched;
    for (QString above = nearest(); above != watched; above = nearest()) {
        if (!watched.isEmpty()) {
            m_watcher.removePath(watched);
        }
        if (!m_watcher.addPath(above)) {
            break;
        }
        watched = above;
    }
    m_watcher.addPath(m_folder); // not while it is gone
}

std::optional<QString> SnippetStore::add(const QInkDoc::Selection &elements)
{
    if (elements.elements().empty() || !QDir().mkpath(m_folder)) {
        return std::nullopt;
    }
    watch();
    // The time first, so that the names sort oldest to newest: later than every name in the
    // folder, though the clock has not moved on since the last (on Windows it moves every 15 ms or
    // so) or was set back. A random part for two QInks at once.
    qint64 time = QDateTime::currentMSecsSinceEpoch();
    for (const QString &name : QDir(m_folder).entryList({QStringLiteral("*") + Suffix}, QDir::Files)) {
        bool ok = false;
        const qint64 named = name.left(TimeDigits).toLongLong(&ok);
        if (ok && named >= time) {
            time = named + 1;
        }
    }
    const QString id = QStringLiteral("%1-%2").arg(time, TimeDigits, 10, QLatin1Char('0')).arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    if (!QInkDoc::Clipboard::elementsDocument(elements).saveQInk(fileName(id))) {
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
    watch(); // first: what is added while the folder is read is told
    QStringList names = QDir(m_folder).entryList({QStringLiteral("*") + Suffix}, QDir::Files, QDir::Name);
    std::reverse(names.begin(), names.end()); // newest first
    // Unchanged drawings are not read again, nor files found not to be drawings: a file is never
    // changed, only added or removed.
    QHash<QString, qsizetype> known;
    for (qsizetype i = 0; i < m_snippets.size(); ++i) {
        known.insert(m_snippets.at(i).id, i);
    }
    QStringList before;
    for (const Snippet &snippet : std::as_const(m_snippets)) {
        before << snippet.id;
    }
    QList<Snippet> read;
    QSet<QString> unreadable;
    for (const QString &name : std::as_const(names)) {
        const QString id = name.chopped(Suffix.size());
        if (const auto it = known.constFind(id); it != known.constEnd()) {
            read.append(std::move(m_snippets[*it]));
            continue;
        }
        if (m_unreadable.contains(id)) {
            unreadable.insert(id);
            continue;
        }
        QInkDoc::Document document;
        if (!document.loadQInk(fileName(id)) || document.pages.front().elements().empty()) {
            qCDebug(lcDocument) << "Not a kept drawing:" << fileName(id);
            unreadable.insert(id);
            continue;
        }
        Snippet snippet{id, QInkDoc::Selection()};
        snippet.elements.appendElements(document.pages.front().elements());
        snippet.elements.turnBoxToElements();
        snippet.elements.finalize();
        read.append(snippet);
    }
    QStringList after;
    for (const Snippet &snippet : std::as_const(read)) {
        after << snippet.id;
    }
    m_snippets = std::move(read);
    m_unreadable = std::move(unreadable);
    if (before != after) {
        Q_EMIT changed();
    }
}
