// SPDX-FileCopyrightText: 2015-2021 Thomas Leitz and MrWriter contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DOCUMENT_H
#define DOCUMENT_H

#include "core/model/page.h"

namespace QInkDoc
{

class Document
{
public:
    Document();
    Document(const Document &doc) = default;
    Document &operator=(const Document &doc) = default;

    void exportPDF(QString fileName);

    // Imports a Xournal document (.xoj): its pages and pen strokes. QInk exports Xournal++
    // documents instead (xopp.h).
    bool loadXOJ(QString fileName);

    // Opens a QInk document (.qink, or .moj from MrWriter).
    // Both loaders return false, leaving the document as it was, for a file that cannot be read or
    // that they could not have written: one without pages, or with elements outside a page.
    bool loadQInk(QString fileName);
    // True after loadQInk read a file whose docversion is higher than DOC_VERSION: it may hold
    // content that this version does not show and would drop when saving.
    bool isFromNewerVersion() const;
    bool saveQInk(QString fileName);

    // The XML of a QInk document, as in a .qink file before it is compressed; empty if it could not
    // be written. Reading it replaces the pages (not the name or path), or, for XML QInk cannot
    // read, changes nothing and returns false. source names it in messages.
    QByteArray toQInkXml() const;
    bool fromQInkXml(const QByteArray &xml, const QString &source = QString());

    bool setDocName(QString docName);
    QString docName();

    QString path();

    // Changed outside of its undo history: imported, or read from a file QInk saves differently,
    // and not saved since. Edits are tracked by the undo stack (Editor::isModified()).
    bool documentChanged() const;
    void setDocumentChanged(bool changed);

    std::vector<QInkDoc::Page> pages;

private:
    bool m_documentChanged = false;
    bool m_fromNewerVersion = false;

    QString m_docName;
    QString m_path;
};
}

#endif // DOCUMENT_H
