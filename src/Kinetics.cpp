#include "Kinetics.h"

#include <algorithm>
#include <cmath>

namespace
{
// Only the most recent part of the gesture counts
constexpr qint64 SampleWindow = 100;
// Fingers that did not move for this long have stopped on purpose
constexpr qint64 RestingTime = 50;
// Anything shorter is too inaccurate, as timestamps are in milliseconds
constexpr qint64 MinimumSpan = 10;

// Angle units per second. A line is 40 units with the default of 3 lines per
// step of a mouse wheel.
constexpr double MinimumStartVelocity = 1200;
constexpr double MaximumVelocity = 40000;
// Slower than this, single lines are seen to jump one after another
constexpr double FinalVelocity = 240;
}

void VelocityTracker::clear()
{
    m_samples.clear();
}

void VelocityTracker::add(qint64 time, qint64 arrival, QPoint delta)
{
    if (delta.x() == 0) {
        return;
    }
    if (!m_samples.isEmpty() && (m_samples.last().delta.x() > 0) != (delta.x() > 0)) {
        m_samples.clear();
    }
    m_samples.append({time, arrival, delta});
    m_samples.removeIf([time](const Sample &sample) {
        return time - sample.time > SampleWindow;
    });
}

QPointF VelocityTracker::velocity(qint64 time, qint64 arrival) const
{
    if (m_samples.size() < 2) {
        return {};
    }
    // The arrival is checked as well in case the release has no time of its own
    const Sample &last = m_samples.last();
    if (std::max(time - last.time, arrival - last.arrival) > RestingTime) {
        return {};
    }
    const qint64 span = last.time - m_samples.first().time;
    if (span < MinimumSpan) {
        return {};
    }

    // The first delta belongs to the time before the first sample
    QPoint distance;
    for (auto it = m_samples.cbegin() + 1; it != m_samples.cend(); ++it) {
        distance += it->delta;
    }
    return QPointF(distance) * 1000.0 / span;
}

Fling::Fling(QPointF velocity, double timeConstant)
    : m_velocity(velocity)
    , m_timeConstant(timeConstant)
{
    const double speed = std::abs(velocity.x());
    if (speed < MinimumStartVelocity) {
        return;
    }
    if (speed > MaximumVelocity) {
        m_velocity *= MaximumVelocity / speed;
    }
    m_duration = timeConstant * std::log(std::min(speed, MaximumVelocity) / FinalVelocity);
}

QPoint Fling::advance(double elapsed)
{
    const double t = std::clamp(elapsed, 0.0, m_duration);
    const QPointF distance = m_velocity * (m_timeConstant / 1000) * (1 - std::exp(-t / m_timeConstant));
    const QPoint target(int(distance.x()), int(distance.y()));

    // Konsole ignores the pixels collected so far when it gets an angle without
    // pixels, so wait until there is at least one.
    const bool hasPixels = std::abs(m_velocity.y()) >= 1;
    if (hasPixels && target.y() == m_covered.y()) {
        return {};
    }
    const QPoint delta = target - m_covered;
    m_covered = target;
    return delta;
}
