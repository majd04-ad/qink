// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/numbertext.h"

#include <QString>

#include <charconv>
#include <cmath>
#include <system_error>

namespace QInkDoc::NumberText
{

void append(QByteArray &out, double value, int precision)
{
    if (!std::isfinite(value)) {
        out += QString::number(value, 'g', precision).toLatin1(); // as Qt names them
        return;
    }
    if (value == 0) {
        out += '0'; // Qt writes -0 as 0
        return;
    }
    // to_chars reads no locale. Its general form at the precisions files use fits easily: a sign,
    // the digits, a point and an exponent of up to five characters.
    char text[64];
    const std::to_chars_result result = std::to_chars(text, text + sizeof text, value, std::chars_format::general, precision);
    if (result.ec != std::errc()) {
        out += QString::number(value, 'g', precision).toLatin1(); // more digits than fit
        return;
    }
    out.append(text, result.ptr - text);
}

QByteArray of(double value, int precision)
{
    QByteArray out;
    append(out, value, precision);
    return out;
}

} // namespace QInkDoc::NumberText
