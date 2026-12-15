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

// Where the tag named name (after "<" or "</") starts at from, or -1.
qsizetype findTag(QByteArrayView xml, QByteArrayView opening, qsizetype from)
{
    for (qsizetype at = xml.indexOf(opening, from); at != -1; at = xml.indexOf(opening, at + 1)) {
        const qsizetype after = at + opening.size();
        if (after < xml.size() && endsName(xml[after])) {
            return at;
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
    const QByteArray opening = '<' + pageName.toByteArray();
    const QByteArray closing = "</" + pageName.toByteArray();
    std::vector<qsizetype> starts;
    for (qsizetype at = findTag(xml, opening, 0); at != -1; at = findTag(xml, opening, at + 1)) {
        starts.push_back(at);
    }
    if (starts.empty()) {
        return {};
    }

    // The last page ends after its closing tag, or after its own tag where it closes itself.
    qsizetype end = -1;
    if (const qsizetype close = findTag(xml, closing, starts.back()); close != -1) {
        end = xml.indexOf('>', close);
    } else if (const qsizetype self = xml.indexOf('>', starts.back()); self > 0 && xml[self - 1] == '/') {
        end = self;
    }
    if (end == -1) {
        return {}; // not well formed: the reader on one thread says so
    }
    ++end;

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

} // namespace QInkDoc::XmlPieces
