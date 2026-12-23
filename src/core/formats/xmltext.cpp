// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/xmltext.h"

#include <algorithm>
#include <charconv>
#include <optional>
#include <string_view>

namespace QInkDoc::XmlText
{

namespace
{

// Whether XML 1.0 can hold the character (its production Char).
constexpr bool isAllowed(char32_t c)
{
    return c == 0x9 || c == 0xa || c == 0xd || (c >= 0x20 && c <= 0xd7ff) || (c >= 0xe000 && c <= 0xfffd) || (c >= 0x10000 && c <= 0x10ffff);
}

// Whether the character, which XML cannot hold, broke the line where it stood.
constexpr bool breaksLine(char32_t c)
{
    return c == 0xb || c == 0xc;
}

// A character XML cannot hold, as it stands in a document's bytes.
struct Refused {
    size_t length;
    bool lineBreak;
};

// What the bytes at the start of rest hold that XML cannot, if anything.
std::optional<Refused> refusedAt(std::string_view rest)
{
    const auto first = static_cast<unsigned char>(rest.front());
    if (first < 0x20) {
        return isAllowed(first) ? std::nullopt : std::optional(Refused{1, breaksLine(first)});
    }
    if (first == 0xef) { // U+FFFE and U+FFFF in UTF-8
        return rest.starts_with("\xef\xbf\xbe") || rest.starts_with("\xef\xbf\xbf") ? std::optional(Refused{3, false}) : std::nullopt;
    }
    if (!rest.starts_with("&#")) {
        return std::nullopt;
    }
    const bool hex = rest.size() > 2 && rest[2] == 'x';
    const char *digits = rest.data() + (hex ? 3 : 2);
    const char *end = rest.data() + rest.size();
    quint32 code = 0;
    const auto [after, error] = std::from_chars(digits, end, code, hex ? 16 : 10);
    if (error != std::errc() || after == end || *after != ';' || isAllowed(code)) {
        return std::nullopt; // no such character, or no reference: the reader's to judge
    }
    return Refused{static_cast<size_t>(after + 1 - rest.data()), breaksLine(code)};
}

}

QString cleaned(const QString &text)
{
    QString result;
    result.reserve(text.size());
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c.isHighSurrogate() && i + 1 < text.size() && text[i + 1].isLowSurrogate()) {
            result += c;
            result += text[++i];
        } else if (c == u'\r') {
            result += u'\n';
            if (i + 1 < text.size() && text[i + 1] == u'\n') {
                ++i;
            }
        } else if (isAllowed(c.unicode())) {
            result += c;
        } else if (breaksLine(c.unicode())) {
            result += u'\n';
        }
    }
    return result;
}

bool clean(QByteArray &xml)
{
    const std::string_view all(xml.constData(), static_cast<size_t>(xml.size()));
    const std::string_view start = all.substr(0, 4);
    if (start.starts_with("\xff\xfe") || start.starts_with("\xfe\xff") || start.find('\0') != std::string_view::npos) {
        return false;
    }
    // Most documents hold none, and are only looked through, not copied: they can be very large.
    const auto mayStart = [](char c) {
        return static_cast<unsigned char>(c) < 0x20 || c == '&' || c == '\xef';
    };
    size_t at = 0;
    std::optional<Refused> refused;
    const auto findNext = [&](std::string_view bytes) {
        refused.reset();
        for (; at < bytes.size(); ++at) {
            if (mayStart(bytes[at]) && (refused = refusedAt(bytes.substr(at)))) {
                return;
            }
        }
    };
    findNext(all);
    if (!refused) {
        return false;
    }
    // In place: what is kept moves down over what is left out.
    char *data = xml.data();
    const std::string_view bytes(data, static_cast<size_t>(xml.size()));
    char *to = data + at;
    while (refused) {
        if (refused->lineBreak) {
            *to++ = '\n';
        }
        at += refused->length;
        const size_t kept = at;
        findNext(bytes);
        to = std::copy(data + kept, data + at, to);
    }
    xml.truncate(to - data);
    return true;
}

} // namespace QInkDoc::XmlText
