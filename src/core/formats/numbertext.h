// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef NUMBERTEXT_H
#define NUMBERTEXT_H

#include <QByteArray>
#include <QStringView>

#include <optional>

// Numbers as the files hold them: the same characters as QString::number(value, 'g', precision),
// always with a point whatever the system's language, and without making a QString for each.
namespace QInkDoc::NumberText
{

// The most characters write() writes, for a precision up to 17.
constexpr int MaxLength = 32;

// Writes the number's text at to, which has room for MaxLength characters; returns its end.
char *write(char *to, double value, int precision);
// Adds the number's text to the end of out, for any precision.
void append(QByteArray &out, double value, int precision);
// The number's text.
QByteArray of(double value, int precision);

// The largest number a file may hold, either way: 3.5 km in points. Drawn at any zoom it is still
// within what an int holds.
inline constexpr double Largest = 1e7;
// The number text is; nothing if it is none, not finite or past Largest.
std::optional<double> read(QStringView text);

// The numbers of a list, told apart by white space, each given to out as read() reads it. Read
// where they stand: no string is made for each, as a large document has millions.
template<typename Out>
void forEach(QStringView text, Out &&out)
{
    const auto isSpace = [](QChar c) {
        return c == u' ' || c == u'\n' || c == u'\t' || c == u'\r' || c == u'\v' || c == u'\f';
    };
    qsizetype start = -1; // of the number at hand
    for (qsizetype at = 0; at <= text.size(); ++at) {
        const bool between = at == text.size() || isSpace(text[at]);
        if (!between && start < 0) {
            start = at;
        } else if (between && start >= 0) {
            out(read(text.sliced(start, at - start)));
            start = -1;
        }
    }
}

} // namespace QInkDoc::NumberText

#endif // NUMBERTEXT_H
