// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOOKCOMPARE_H
#define LOOKCOMPARE_H

#include <QImage>

#include <algorithm>
#include <cstdlib>

// How far two pictures of the same size are apart: the mean difference of all channels (alpha
// too), in 0..255, and the share of pixels with a channel more than `over` apart. Pictures of
// different sizes are as far apart as can be.
struct LookDifference {
    double mean = 255.0;
    double overFraction = 1.0;
};

inline LookDifference lookDifference(const QImage &a, const QImage &b, int over = 48)
{
    if (a.size() != b.size() || a.isNull()) {
        return {};
    }
    const QImage x = a.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage y = b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    double sum = 0.0;
    qint64 overCount = 0;
    for (int row = 0; row < x.height(); ++row) {
        const auto *p = reinterpret_cast<const QRgb *>(x.constScanLine(row));
        const auto *q = reinterpret_cast<const QRgb *>(y.constScanLine(row));
        for (int column = 0; column < x.width(); ++column) {
            const int d[] = {std::abs(qRed(p[column]) - qRed(q[column])),
                             std::abs(qGreen(p[column]) - qGreen(q[column])),
                             std::abs(qBlue(p[column]) - qBlue(q[column])),
                             std::abs(qAlpha(p[column]) - qAlpha(q[column]))};
            sum += d[0] + d[1] + d[2] + d[3];
            overCount += *std::max_element(std::begin(d), std::end(d)) > over ? 1 : 0;
        }
    }
    const double pixels = static_cast<double>(x.width()) * x.height();
    return {sum / (pixels * 4.0), static_cast<double>(overCount) / pixels};
}

#endif // LOOKCOMPARE_H
