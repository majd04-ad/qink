// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/formats/numbertext.h"

#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace QInkDoc::NumberText
{

namespace
{

// The powers of ten a double holds exactly.
constexpr std::array<double, 23> PowersOfTen = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                                                1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};

// The value scaled to have its first digit in the units: |value| * 10^shift, with one rounding.
double scaled(double magnitude, int shift)
{
    return shift >= 0 ? magnitude * PowersOfTen[shift] : magnitude / PowersOfTen[-shift];
}

// The text as QString::number(value, 'g', precision) writes it, for |value| in [1e-5, 1e15) and
// precision up to 10, into text; its length, or 0 where it cannot be sure, as when the value is
// within a hair of half-way between two last digits (Qt rounds exact halves away from zero).
int quickText(char *text, double value, int precision)
{
    const double magnitude = std::abs(value);
    if (precision < 1 || precision > 10 || !(magnitude >= 1e-5 && magnitude < 1e15)) {
        return 0;
    }
    // The decimal exponent, from the binary one (log10(2) = 0.30103), put right below; and the
    // precision's digits as a whole number in [10^(p-1), 10^p).
    int binaryExponent = 0;
    std::frexp(magnitude, &binaryExponent);
    int exponent = int(std::floor((binaryExponent - 1) * 0.30102999566398120));
    double digits = scaled(magnitude, precision - 1 - exponent);
    while (digits < PowersOfTen[precision - 1]) {
        --exponent;
        digits = scaled(magnitude, precision - 1 - exponent);
    }
    while (digits >= PowersOfTen[precision]) {
        ++exponent;
        digits = scaled(magnitude, precision - 1 - exponent);
    }
    // One rounding of a number below 10^10 errs by under 2e-6: a fraction this far from a half
    // rounds as the exact value would.
    const double fraction = digits - std::floor(digits);
    if (std::abs(fraction - 0.5) < 1e-5) {
        return 0;
    }
    auto whole = std::uint64_t(std::floor(digits)) + (fraction > 0.5 ? 1 : 0);
    if (whole >= std::uint64_t(PowersOfTen[precision])) { // rounded up to the next power of ten
        whole /= 10;
        ++exponent;
    }
    char digit[10];
    for (int i = precision - 1; i >= 0; --i) {
        digit[i] = char('0' + whole % 10);
        whole /= 10;
    }
    int count = precision;
    while (count > 1 && digit[count - 1] == '0') {
        --count;
    }

    char *at = text;
    if (value < 0) {
        *at++ = '-';
    }
    const auto copy = [&](const char *from, int n) {
        for (int i = 0; i < n; ++i) {
            *at++ = from[i];
        }
    };
    if (exponent < -4 || exponent >= precision) {
        // d.ddde+XX, as printf's %g.
        *at++ = digit[0];
        if (count > 1) {
            *at++ = '.';
            copy(digit + 1, count - 1);
        }
        *at++ = 'e';
        *at++ = exponent < 0 ? '-' : '+';
        const int power = std::abs(exponent);
        if (power >= 100) {
            *at++ = char('0' + power / 100);
        }
        *at++ = char('0' + power / 10 % 10);
        *at++ = char('0' + power % 10);
    } else if (exponent >= 0) {
        if (count <= exponent + 1) {
            copy(digit, count);
            for (int i = count; i < exponent + 1; ++i) {
                *at++ = '0';
            }
        } else {
            copy(digit, exponent + 1);
            *at++ = '.';
            copy(digit + exponent + 1, count - exponent - 1);
        }
    } else {
        *at++ = '0';
        *at++ = '.';
        for (int i = 0; i < -exponent - 1; ++i) {
            *at++ = '0';
        }
        copy(digit, count);
    }
    return int(at - text);
}

} // namespace

char *write(char *to, double value, int precision)
{
    Q_ASSERT(precision <= 17);
    precision = std::min(precision, 17); // a double holds no more digits; and the text must fit
    if (value == 0) {
        *to = '0'; // Qt writes -0 as 0
        return to + 1;
    }
    if (const int length = quickText(to, value, precision)) {
        return to + length;
    }
    const QByteArray text = QString::number(value, 'g', precision).toLatin1();
    std::copy(text.cbegin(), text.cend(), to);
    return to + text.size();
}

void append(QByteArray &out, double value, int precision)
{
    if (precision > 17) {
        out += QString::number(value, 'g', precision).toLatin1(); // longer than write() writes
        return;
    }
    char text[MaxLength];
    out.append(text, write(text, value, precision) - text);
}

QByteArray of(double value, int precision)
{
    QByteArray out;
    append(out, value, precision);
    return out;
}

std::optional<double> read(QStringView text)
{
    bool ok = false;
    const double value = text.toDouble(&ok);
    return ok && std::abs(value) <= Largest ? std::optional(value) : std::nullopt; // nan is not either
}

} // namespace QInkDoc::NumberText
