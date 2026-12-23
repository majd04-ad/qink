// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/xmlbounds.h"
#include "core/logging.h"

#include <QByteArray>
#include <QRegularExpression>
#include <QStringConverter>

#include <algorithm>
#include <optional>

namespace QInkDoc::XmlBounds
{

namespace
{

bool isSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

// Just past the next text from at on; -1 if there is none.
qsizetype past(QByteArrayView xml, QByteArrayView text, qsizetype at)
{
    const qsizetype found = xml.indexOf(text, at);
    return found < 0 ? -1 : found + text.size();
}

struct Tag {
    qsizetype end; // its '>'
    int attributes = 0;
    int namespaces = 0;
};

// The tag starting at start; std::nullopt if it does not end. A quoted value, which may hold a '>',
// is passed over whole: the long ones, a stroke's pressures, cost next to nothing.
std::optional<Tag> tagAt(QByteArrayView xml, qsizetype start)
{
    Tag tag{start};
    for (qsizetype i = start + 1; i < xml.size(); ++i) {
        const char c = xml[i];
        if (c == '>') {
            tag.end = i;
            return tag;
        }
        if (c == '"' || c == '\'') {
            ++tag.attributes;
            i = xml.indexOf(c, i + 1);
            if (i < 0) {
                return std::nullopt;
            }
        } else if (isSpace(xml[i - 1]) && xml.sliced(i).startsWith("xmlns")) {
            ++tag.namespaces;
        }
    }
    return std::nullopt;
}

// Whether the encoding an XML declaration in 8-bit characters names has ASCII's for the tags.
bool isLikeAscii(QByteArrayView declaration)
{
    static const QRegularExpression encoding(QStringLiteral("\\bencoding\\s*=\\s*[\"']([^\"']*)[\"']"));
    static const QRegularExpression known(QStringLiteral("^(utf-?8|us-ascii|ascii|iso-?8859-\\d+|latin-?1|windows-125\\d)$"),
                                          QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = encoding.match(QString::fromLatin1(declaration));
    return !match.hasMatch() || known.match(match.captured(1)).hasMatch();
}

bool acceptsAscii(QByteArrayView xml, bool declared)
{
    int depth = 0;
    int namespaces = 0;
    qsizetype at = xml.indexOf('<');
    while (at >= 0 && at + 1 < xml.size()) {
        const QByteArrayView rest = xml.sliced(at);
        qsizetype next = -1;
        if (rest.startsWith("<!--")) {
            next = past(xml, "-->", at + 4);
        } else if (rest.startsWith("<![CDATA[")) {
            next = past(xml, "]]>", at);
        } else if (rest.startsWith("<!")) {
            qCDebug(lcDocument) << "The XML has a document type declaration, which is not read";
            return false;
        } else if (rest.startsWith("<?")) {
            next = past(xml, "?>", at);
            if (declared && rest.startsWith("<?xml") && next >= 0 && !isLikeAscii(xml.sliced(at, next - at))) {
                qCDebug(lcDocument) << "The XML is in an encoding that is not read";
                return false;
            }
        } else if (const std::optional<Tag> tag = tagAt(xml, at)) {
            namespaces += tag->namespaces;
            if (rest[1] == '/') {
                --depth;
            } else if (xml[tag->end - 1] != '/') {
                ++depth;
            }
            if (tag->attributes > MostAttributes || namespaces > MostNamespaces || depth > Deepest) {
                qCDebug(lcDocument) << "The XML has a tag of" << tag->attributes << "attributes," << namespaces << "namespaces and" << depth
                                    << "elements in one another: more than is read";
                return false;
            }
            next = tag->end + 1;
        }
        if (next < 0) {
            return true; // it does not end: the reader says so
        }
        at = xml.indexOf('<', next);
    }
    return true;
}

} // namespace

bool accepts(QByteArrayView xml)
{
    // By its first bytes, as Qt's reader tells it: a byte order mark, or how wide the '<' is.
    const std::optional<QStringConverter::Encoding> encoding = QStringConverter::encodingForData(xml, u'<');
    if (encoding && *encoding != QStringConverter::Utf8) {
        QStringDecoder decoder(*encoding);
        const QString text = decoder(xml);
        return acceptsAscii(text.toUtf8(), false);
    }
    return acceptsAscii(xml, true);
}

} // namespace QInkDoc::XmlBounds
