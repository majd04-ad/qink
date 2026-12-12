// SPDX-FileCopyrightText: 2026 Majd Abu Diab
// SPDX-License-Identifier: GPL-3.0-or-later

#include "app/input/glide.h"

#include <cmath>

Glide::Glide(GlideTuning tuning)
    : m_tuning(tuning)
{
}

void Glide::begin(qint64 ms)
{
    m_caught = m_running ? velocityAt(ms) : QPointF();
    m_beginMs = ms;
    m_running = false;
    m_dragged = QPointF();
    m_samples.clear();
    m_samples.push_back({ms, m_dragged});
}

void Glide::moved(qint64 ms, QPointF scrolled)
{
    m_dragged += scrolled;
    m_samples.push_back({ms, m_dragged});
    // Kept: the moves within the sample time, and the one before them, where they started from.
    while (m_samples.size() > 2 && m_samples[1].ms <= ms - m_tuning.sampleMs) {
        m_samples.pop_front();
    }
}

bool Glide::release(qint64 ms)
{
    const QPointF caught = m_caught;
    reset();
    if (m_samples.size() < 2 || ms - m_samples.back().ms >= m_tuning.restMs) {
        return false;
    }
    // From the first sample within the sample time before the lift (or the one just before it,
    // if none is) to the last move.
    auto first = m_samples.begin();
    while (std::next(first) != m_samples.end() && first->ms < ms - m_tuning.sampleMs && std::next(first)->ms < m_samples.back().ms) {
        ++first;
    }
    const Sample &last = m_samples.back();
    const qint64 span = last.ms - first->ms;
    if (span <= 0) {
        return false;
    }
    QPointF velocity = (last.position - first->position) * (1000.0 / span);
    if (std::hypot(velocity.x(), velocity.y()) < m_tuning.minimumSpeed) {
        return false;
    }
    if (ms - m_beginMs <= m_tuning.catchMs && QPointF::dotProduct(velocity, caught) > 0) {
        velocity += caught;
    }
    const qreal speed = std::hypot(velocity.x(), velocity.y());
    if (speed > m_tuning.maximumSpeed) {
        velocity *= m_tuning.maximumSpeed / speed;
    }
    m_velocity = velocity;
    m_releaseMs = ms;
    m_running = true;
    return true;
}

void Glide::stop()
{
    reset();
    m_samples.clear();
}

void Glide::reset()
{
    m_running = false;
    m_caught = QPointF();
    m_stoppedX = false;
    m_stoppedY = false;
    m_frozen = QPointF();
}

void Glide::stopAxis(Qt::Orientation axis, qint64 ms)
{
    const QPointF offset = offsetAt(ms);
    if (axis == Qt::Horizontal && !m_stoppedX) {
        m_frozen.setX(offset.x());
        m_stoppedX = true;
    } else if (axis == Qt::Vertical && !m_stoppedY) {
        m_frozen.setY(offset.y());
        m_stoppedY = true;
    }
}

bool Glide::isRunning() const
{
    return m_running;
}

qreal Glide::decayAt(qint64 ms) const
{
    return std::exp(-qMax<qint64>(0, ms - m_releaseMs) / m_tuning.timeConstantMs);
}

qreal Glide::offsetFactorAt(qint64 ms) const
{
    return m_tuning.timeConstantMs / 1000.0 * (1 - decayAt(ms));
}

QPointF Glide::velocityAt(qint64 ms) const
{
    if (!m_running) {
        return {};
    }
    const qreal decay = decayAt(ms);
    return {m_stoppedX ? 0 : m_velocity.x() * decay, m_stoppedY ? 0 : m_velocity.y() * decay};
}

QPointF Glide::offsetAt(qint64 ms) const
{
    if (!m_running) {
        return {};
    }
    const qreal factor = offsetFactorAt(ms);
    return {m_stoppedX ? m_frozen.x() : m_velocity.x() * factor, m_stoppedY ? m_frozen.y() : m_velocity.y() * factor};
}

bool Glide::finishedAt(qint64 ms) const
{
    const QPointF velocity = velocityAt(ms);
    return std::hypot(velocity.x(), velocity.y()) < m_tuning.stopSpeed;
}

QPointF Glide::velocity() const
{
    return m_velocity;
}
