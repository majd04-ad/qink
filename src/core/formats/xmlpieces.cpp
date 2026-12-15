// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/xmlpieces.h"

#include <QByteArray>

namespace QInkDoc::XmlPieces
{

namespace
{

bool endsName(char c)
{
    return c == ' ' || c == '>' || c == '/' || c == '\t' || c == '\n' || c == '\r';
}

// Where the tag starting at at ends (its '>'), passing over quoted attribute values, which may
// hold a '>'; -1 if it does not end.
qsizetype tagEnd(QByteArrayView xml, qsizetype at)
{
    char quote = 0;
    for (qsizetype i = at + 1; i < xml.size(); ++i) {
        const char c = xml[i];
        if (quote) {
            if (c == quote) {
                quote = 0;
            }
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '>') {
            return i;
        }
    }
    return -1;
}

} // namespace

Cut cut(QByteArrayView xml, QByteArrayView pageName, qsizetype pieceBytes)
{
    // Without comments, CDATA, DOCTYPEs and processing instructions (but the XML declaration at
    // the start) every "<" starts a tag: text and attribute values cannot hold one unescaped.
    if (xml.contains("<!--") || xml.contains("<![CDATA[") || xml.contains("<!DOCTYPE") || xml.indexOf("<?", 1) != -1) {
        return {};
    }
    // Every tag, to know how deep each page lies: pages are cut only as children of the root.
    std::vector<qsizetype> starts;
    qsizetype end = -1; // just past the last page
    int depth = 0;
    bool inPage = false; // the root's child open now is a page
    for (qsizetype at = xml.indexOf('<'); at != -1; at = xml.indexOf('<', at + 1)) {
        if (at + 1 >= xml.size()) {
            return {};
        }
        const char next = xml[at + 1];
        if (next == '?') { // the XML declaration
            at = xml.indexOf("?>", at);
            if (at == -1) {
                return {};
            }
            continue;
        }
        const qsizetype close = tagEnd(xml, at);
        if (close == -1) {
            return {}; // not well formed: the reader on one thread says so
        }
        if (next == '/') {
            if (--depth < 0) {
                return {};
            }
            if (depth == 1 && inPage) {
                end = close + 1;
                inPage = false;
            }
        } else {
            const qsizetype after = at + 1 + pageName.size();
            const bool page = after < xml.size() && xml.sliced(at + 1).startsWith(pageName) && endsName(xml[after]);
            if (page && depth != 1) {
                return {};
            }
            if (page) {
                starts.push_back(at);
            }
            if (xml[close - 1] == '/') {
                if (page) {
                    end = close + 1;
                }
            } else {
                if (depth == 1) {
                    inPage = page;
                }
                ++depth;
            }
        }
        at = close;
    }
    if (starts.empty() || depth != 0 || end == -1 || inPage) {
        return {};
    }

    Cut result;
    result.head = xml.first(starts.front());
    result.tail = xml.sliced(end);
    size_t first = 0;
    while (first < starts.size()) {
        size_t next = first + 1;
        while (next < starts.size() && starts[next] - starts[first] < pieceBytes) {
            ++next;
        }
        const qsizetype pieceEnd = next < starts.size() ? starts[next] : end;
        result.pieces.push_back({xml.sliced(starts[first], pieceEnd - starts[first]), qsizetype(first), qsizetype(next - first)});
        first = next;
    }
    return result;
}

QByteArray document(const Piece &piece, const QXmlStreamNamespaceDeclarations &namespaces)
{
    QByteArray opening = "<piece";
    for (const QXmlStreamNamespaceDeclaration &declaration : namespaces) {
        opening += " xmlns";
        if (!declaration.prefix().isEmpty()) {
            opening += ':' + declaration.prefix().toUtf8();
        }
        opening += "=\"" + declaration.namespaceUri().toString().toHtmlEscaped().toUtf8() + '"';
    }
    opening += '>';
    QByteArray xml;
    xml.reserve(opening.size() + piece.bytes.size() + 8);
    xml += opening;
    xml += piece.bytes;
    xml += "</piece>";
    return xml;
}

} // namespace QInkDoc::XmlPieces
