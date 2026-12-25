// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/xopppictures.h"
#include "core/formats/sizelimit.h"

#include <algorithm>
#include <array>
#include <utility>

namespace QInkDoc
{

namespace
{

constexpr std::array<char, 64> Letters = [] {
    std::array<char, 64> letters{};
    size_t at = 0;
    const auto add = [&](char from, char to) {
        for (char c = from; c <= to; ++c) {
            letters[at++] = c;
        }
    };
    add('A', 'Z');
    add('a', 'z');
    add('0', '9');
    letters[at++] = '+';
    letters[at] = '/';
    return letters;
}();

// The value of each letter of base64, -1 for any other character.
constexpr std::array<signed char, 256> Values = [] {
    std::array<signed char, 256> values{};
    values.fill(-1);
    for (size_t i = 0; i < Letters.size(); ++i) {
        values[static_cast<unsigned char>(Letters[i])] = static_cast<signed char>(i);
    }
    return values;
}();

bool endsName(char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '/' || c == '>';
}

}

LiftedPictures::LiftedPictures(const QByteArray &mark)
    : m_mark(mark)
{
}

QByteArray LiftedPictures::add(const QByteArray &data)
{
    auto known = m_known.constFind(data);
    if (known == m_known.constEnd()) {
        known = m_known.insert(data, m_pictures.size());
        m_pictures.emplace_back().data = data;
        m_bytes += data.size();
    }
    return m_mark + QByteArray::number(qulonglong(known.value()));
}

qint64 LiftedPictures::bytes() const
{
    return m_bytes;
}

qint64 LiftedPictures::count() const
{
    return qint64(m_pictures.size());
}

std::optional<size_t> LiftedPictures::indexOf(QStringView token) const
{
    if (!token.startsWith(QLatin1StringView(m_mark)) || token.size() == m_mark.size() || !std::ranges::all_of(token.sliced(m_mark.size()), [](QChar c) {
            return c >= u'0' && c <= u'9';
        })) {
        return std::nullopt;
    }
    bool isNumber = false;
    const qulonglong index = token.sliced(m_mark.size()).toULongLong(&isNumber);
    return isNumber ? std::optional(size_t(index)) : std::nullopt;
}

std::optional<QByteArray> LiftedPictures::data(QStringView token) const
{
    const std::optional<size_t> index = indexOf(token);
    return index && *index < m_pictures.size() ? std::optional(m_pictures[*index].data) : std::nullopt;
}

const LiftedPictures::Shown *LiftedPictures::shown(QStringView token, SizeLimit::Gate &gate)
{
    const std::optional<size_t> index = indexOf(token);
    if (!index || *index >= m_pictures.size()) {
        return nullptr;
    }
    Picture &picture = m_pictures[*index];
    std::call_once(picture.once, [&picture, &gate] {
        if (gate.add({0, 0, Image::pixelBytes(picture.data)})) {
            auto shown = std::make_unique<Shown>();
            shown->loaded = shown->image.loadFitted(picture.data);
            picture.shown = std::move(shown);
        }
    });
    return picture.shown.get();
}

PictureLifter::PictureLifter(LiftedPictures &pictures)
    : m_pictures(pictures)
{
}

void PictureLifter::write(QByteArrayView bytes)
{
    m_xml.append(bytes);
}

void PictureLifter::add(QByteArrayView chunk)
{
    constexpr qsizetype LongestName = 9; // longer than any looked for
    qsizetype from = 0; // what is before it is written, or is of a picture
    for (qsizetype at = 0; at < chunk.size();) {
        const char c = chunk[at];
        switch (m_state) {
        case State::Passing:
            at = chunk.size();
            break;
        case State::Text: {
            const qsizetype tag = chunk.indexOf('<', at);
            at = tag < 0 ? chunk.size() : tag + 1;
            if (tag >= 0) {
                m_name.clear();
                m_state = State::TagName;
            }
            break;
        }
        case State::TagName:
            if (!endsName(c)) {
                if (m_name.size() < LongestName) {
                    m_name.append(c);
                }
                ++at;
                m_state = m_name.startsWith('!') ? State::Passing : State::TagName;
                break;
            }
            // The declaration is passed over as a tag; no other instruction is.
            m_state = !m_name.startsWith('?') || (m_name == "?xml" && !m_declared) ? State::Tag : State::Passing;
            m_declared = true;
            m_last = 0;
            break;
        case State::Tag:
            ++at;
            if (c == '"' || c == '\'') {
                m_quote = c;
                m_state = State::Quoted;
            } else if (c == '>') {
                m_state = State::Text;
                if ((m_name == "image" || m_name == "teximage") && m_last != '/') {
                    write(chunk.sliced(from, at - from));
                    from = at;
                    m_state = State::Picture;
                }
            }
            m_last = c;
            break;
        case State::Quoted: {
            const qsizetype end = chunk.indexOf(m_quote, at);
            at = end < 0 ? chunk.size() : end + 1;
            if (end >= 0) {
                m_state = State::Tag;
            }
            break;
        }
        case State::Picture: {
            const qsizetype tag = chunk.indexOf('<', at);
            const QByteArrayView text = chunk.sliced(at, (tag < 0 ? chunk.size() : tag) - at);
            const qsizetype reference = text.indexOf('&');
            decode(reference < 0 ? text : text.first(reference));
            at += reference < 0 ? text.size() : reference;
            if (reference >= 0) {
                putBack();
                m_state = State::Text;
            } else if (tag >= 0) {
                ++at;
                m_state = State::PictureEnd;
            }
            from = at;
            break;
        }
        case State::PictureEnd:
            if (c == '/') {
                if (!m_picture.isEmpty()) {
                    m_picture.squeeze();
                    const QByteArray token = m_pictures.add(std::exchange(m_picture, {}));
                    write(token);
                    m_tokenBytes += token.size();
                }
                m_bits = 0;
                m_bitCount = 0;
            } else {
                putBack();
            }
            write("<");
            m_name.clear();
            m_state = State::TagName;
            if (c == '/') {
                m_name = "/"; // its end: a tag of no interest
                ++at;
            }
            break;
        }
    }
    if (m_state != State::Picture && m_state != State::PictureEnd) {
        write(chunk.sliced(from));
    }
}

// As QByteArray::fromBase64() does it: what is no letter of base64 is passed over.
void PictureLifter::decode(QByteArrayView text)
{
    const qsizetype before = m_picture.size();
    const qsizetype most = before + text.size() * 3 / 4 + 2;
    if (most > m_picture.capacity()) {
        m_picture.reserve(std::max(most, 2 * m_picture.capacity())); // resize() alone would copy it each time
    }
    m_picture.resize(most);
    char *const start = m_picture.data();
    char *out = start + before;
    for (const char letter : text) {
        const int value = Values[static_cast<unsigned char>(letter)];
        if (value < 0) {
            continue;
        }
        m_bits = (m_bits << 6) | quint32(value);
        m_bitCount += 6;
        if (m_bitCount >= 8) {
            m_bitCount -= 8;
            *out++ = static_cast<char>(m_bits >> m_bitCount);
            m_bits &= (1U << m_bitCount) - 1;
        }
    }
    m_picture.resize(out - start);
}

void PictureLifter::putBack()
{
    QByteArray text = m_picture.toBase64(QByteArray::OmitTrailingEquals);
    if (m_bitCount == 6) { // a first letter of four, with no byte of its own yet
        text.append(Letters[m_bits]);
    } else if (m_bitCount > 0) {
        // The last letter has the bits left over, which are zeros in what the bytes alone give.
        text.back() = Letters[size_t(Values[static_cast<unsigned char>(text.back())]) | m_bits];
    }
    write(text);
    m_picture = {};
    m_bits = 0;
    m_bitCount = 0;
}

QByteArray PictureLifter::takeXml()
{
    return std::exchange(m_xml, {});
}

qint64 PictureLifter::xmlBytes() const
{
    return m_xml.size() - m_tokenBytes;
}

qint64 PictureLifter::pictureBytes() const
{
    return m_pictures.bytes() + m_picture.size();
}

qsizetype pieceBytesWithoutPictures(qsizetype pieceBytes, qint64 xmlBytes, qint64 pictureBytes)
{
    if (pictureBytes <= 0) {
        return pieceBytes;
    }
    const qreal share = static_cast<qreal>(xmlBytes) / static_cast<qreal>(xmlBytes + pictureBytes);
    return std::max<qsizetype>(1, qRound64(static_cast<qreal>(pieceBytes) * share));
}

}
