// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef XOPPPICTURES_H
#define XOPPPICTURES_H

#include "core/model/image.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QHash>
#include <QStringView>

#include <deque>
#include <memory>
#include <mutex>
#include <optional>

namespace QInkDoc
{

namespace SizeLimit
{
class Gate;
}

// The pictures of a .xopp, which holds each as text again wherever it is shown: here once each, and
// named by a token in the XML instead (PictureLifter).
class LiftedPictures
{
public:
    // Tokens are mark and a number. A file must not know the mark, or it could name pictures by it.
    explicit LiftedPictures(const QByteArray &mark);
    // The token standing for a picture, added if there is none with the same bytes.
    QByteArray add(const QByteArray &data);
    qint64 bytes() const; // of all pictures, each once
    qint64 count() const;

    // What add() gave a token for; std::nullopt for any other text.
    std::optional<QByteArray> data(QStringView token) const;

    struct Shown {
        Image image{QPointF()};
        Image::Loaded loaded = Image::Loaded::No;
    };
    // The picture a token stands for, decoded the first time it is asked for and shared by all who
    // ask; from several threads at once, too. Its pixels are counted against gate once. nullptr if
    // gate stops the reading, or for no token.
    const Shown *shown(QStringView token, SizeLimit::Gate &gate);

private:
    struct Picture {
        QByteArray data;
        std::once_flag once;
        std::unique_ptr<const Shown> shown; // once asked for, if gate allowed it
    };
    std::optional<size_t> indexOf(QStringView token) const;

    QByteArray m_mark;
    std::deque<Picture> m_pictures; // which never moves them
    QHash<QByteArray, size_t> m_known; // by their bytes, compared whole
    qint64 m_bytes = 0;
};

// Takes a .xopp's XML in chunks of any size and gives it back with the text of each <image> and
// <teximage> put into pictures, a token in its place, so that the text is never held whole.
// Text with a reference or a tag in it stays in the XML, its letters of base64 as they were, and
// from the first comment, CDATA or processing instruction on nothing is lifted, as a tag may then
// be no tag. Readers take such pictures from the XML.
class PictureLifter
{
public:
    explicit PictureLifter(LiftedPictures &pictures);
    void add(QByteArrayView chunk);
    QByteArray takeXml(); // all of it, once all chunks are added
    qint64 xmlBytes() const; // so far, without tokens
    qint64 pictureBytes() const; // so far, the one being read with them

private:
    enum class State {
        Text,
        TagName, // after a <
        Tag, // after its name
        Quoted, // in an attribute's value
        Picture, // in a picture's text
        PictureEnd, // at the < after it
        Passing // nothing is lifted any more
    };
    void write(QByteArrayView bytes);
    void decode(QByteArrayView text);
    void putBack(); // the picture's text into the XML: its letters, all that counts of it

    LiftedPictures &m_pictures;
    QByteArray m_xml;
    qint64 m_tokenBytes = 0;
    State m_state = State::Text;
    QByteArray m_name; // of the tag being read, as far as it matters
    char m_quote = 0;
    char m_last = 0; // the tag's last character
    bool m_declared = false; // the XML declaration has been
    QByteArray m_picture;
    quint32 m_bits = 0; // of the picture's text, not yet a whole byte
    int m_bitCount = 0;
};

// The size of the pieces XML of xmlBytes is cut into, for the work of each to be that of pieceBytes
// with their share of the pictures taken out of it.
qsizetype pieceBytesWithoutPictures(qsizetype pieceBytes, qint64 xmlBytes, qint64 pictureBytes);

}

#endif // XOPPPICTURES_H
