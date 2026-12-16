// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef LOOKCOMPARE_H
#define LOOKCOMPARE_H

#include <QImage>
#include <QPaintDevice>
#include <QPaintEngine>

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
