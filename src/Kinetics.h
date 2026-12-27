#pragma once

#include <QList>
#include <QPoint>
#include <QPointF>

/**
 * Scroll distances here are pairs as in QWheelEvent: x is the angle delta (1/8
 * degree), y the pixel delta, both of the vertical axis. Konsole uses either of
 * them, depending on what is running in the terminal.
 */

/** Measures how fast the fingers were moving when they left the touchpad. */
class VelocityTracker
{
public:
    void clear();
    /** @p time is that of the event, @p arrival that of its processing, both in ms. */
    void add(qint64 time, qint64 arrival, QPoint delta);
    /** Units per second, or zero if the fingers were resting before the release. */
    QPointF velocity(qint64 time, qint64 arrival) const;

private:
    struct Sample {
        qint64 time;
        qint64 arrival;
        QPoint delta;
    };
    QList<Sample> m_samples;
};

/** Movement that slows down exponentially. */
class Fling
{
public:
    Fling() = default;
    /** @p timeConstant is the time in ms after which 1/e of the velocity is left. */
    Fling(QPointF velocity, double timeConstant);

    /** False if the velocity is too low to begin with. */
    bool isValid() const
    {
        return m_duration > 0;
    }
    bool isFinished(double elapsed) const
    {
        return elapsed >= m_duration;
    }
    /** The distance since the previous call, @p elapsed ms after the start. */
    QPoint advance(double elapsed);

private:
    QPointF m_velocity;
    double m_timeConstant = 1;
    double m_duration = 0;
    QPoint m_covered;
};
