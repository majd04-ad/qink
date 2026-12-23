// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOOKCOMPARE_H
#define LOOKCOMPARE_H

#include <QImage>
#include <QPaintDevice>
#include <QPaintEngine>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <vector>

// How far two pictures of the same size are apart where they are furthest: the mean difference of a
// colour channel over a block of this many pixels a side, in 0..255. Signed within the block, so
// that an edge softened differently evens out while ink missing, added or of another colour does
// not; and of one block, so that the paper around a small stroke does not hide it. Pictures of
// different sizes are as far apart as can be.
inline double largestBlockDifference(const QImage &a, const QImage &b, int block)
{
    if (a.size() != b.size() || a.isNull()) {
        return 255.0;
    }
    const QImage x = a.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage y = b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    using Sums = std::array<qint64, 4>;
    double largest = 0.0;
    for (int top = 0; top < x.height(); top += block) {
        std::vector<Sums> sums(static_cast<size_t>((x.width() + block - 1) / block), Sums{});
        for (int row = top; row < std::min(top + block, x.height()); ++row) {
            const auto *p = reinterpret_cast<const QRgb *>(x.constScanLine(row));
            const auto *q = reinterpret_cast<const QRgb *>(y.constScanLine(row));
            for (int column = 0; column < x.width(); ++column) {
                Sums &sum = sums[static_cast<size_t>(column / block)];
                sum[0] += qRed(p[column]) - qRed(q[column]);
                sum[1] += qGreen(p[column]) - qGreen(q[column]);
                sum[2] += qBlue(p[column]) - qBlue(q[column]);
                sum[3] += qAlpha(p[column]) - qAlpha(q[column]);
            }
        }
        for (const Sums &sum : sums) {
            for (const qint64 channel : sum) {
                largest = std::max(largest, static_cast<double>(std::abs(channel)) / (block * block));
            }
        }
    }
    return largest;
}

// How many pixels of two pictures have a channel (alpha too) more than `over` apart; all of them
// for pictures of different sizes.
inline qint64 pixelsApart(const QImage &a, const QImage &b, int over)
{
    if (a.size() != b.size() || a.isNull()) {
        return std::max<qint64>(1, qint64(a.width()) * a.height());
    }
    const QImage x = a.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    const QImage y = b.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    qint64 count = 0;
    for (int row = 0; row < x.height(); ++row) {
        const auto *p = reinterpret_cast<const QRgb *>(x.constScanLine(row));
        const auto *q = reinterpret_cast<const QRgb *>(y.constScanLine(row));
        for (int column = 0; column < x.width(); ++column) {
            const int d[] = {std::abs(qRed(p[column]) - qRed(q[column])),
                             std::abs(qGreen(p[column]) - qGreen(q[column])),
                             std::abs(qBlue(p[column]) - qBlue(q[column])),
                             std::abs(qAlpha(p[column]) - qAlpha(q[column]))};
            count += *std::max_element(std::begin(d), std::end(d)) > over ? 1 : 0;
        }
    }
    return count;
}

// A paint device that draws nothing and counts what it is asked to draw, for telling how a shape
// reaches the paint engine: one path, or many lines.
class CallCounter : public QPaintDevice
{
public:
    int paths = 0;
    int lines = 0;
    int polygons = 0;

    QPaintEngine *paintEngine() const override
    {
        return &m_engine;
    }

protected:
    int metric(PaintDeviceMetric metric) const override
    {
        switch (metric) {
        case PdmWidth:
        case PdmHeight:
            return 2000;
        case PdmDpiX:
        case PdmDpiY:
        case PdmPhysicalDpiX:
        case PdmPhysicalDpiY:
            return 96;
        case PdmDepth:
            return 32;
        case PdmDevicePixelRatio:
            return 1;
        case PdmDevicePixelRatioScaled:
            return static_cast<int>(QPaintDevice::devicePixelRatioFScale());
        default:
            return 0;
        }
    }

private:
    class Engine : public QPaintEngine
    {
    public:
        explicit Engine(CallCounter &counter)
            : QPaintEngine(QPaintEngine::AllFeatures)
            , m_counter(counter)
        {
        }
        bool begin(QPaintDevice *) override
        {
            return true;
        }
        bool end() override
        {
            return true;
        }
        void updateState(const QPaintEngineState &) override
        {
        }
        void drawPixmap(const QRectF &, const QPixmap &, const QRectF &) override
        {
        }
        void drawPath(const QPainterPath &) override
        {
            ++m_counter.paths;
        }
        void drawLines(const QLineF *, int count) override
        {
            m_counter.lines += count;
        }
        void drawLines(const QLine *, int count) override
        {
            m_counter.lines += count;
        }
        void drawPolygon(const QPointF *, int, PolygonDrawMode) override
        {
            ++m_counter.polygons;
        }
        Type type() const override
        {
            return QPaintEngine::User;
        }

    private:
        CallCounter &m_counter;
    };
    mutable Engine m_engine{*this};
};

#endif // LOOKCOMPARE_H
