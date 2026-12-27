#pragma once

#include "HoldGesture.h"
#include "Kinetics.h"

#include <QBasicTimer>
#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

class QWheelEvent;

namespace Konsole
{
class TerminalDisplay;
}

/**
 * Watches the terminals for touchpad scrolling and continues it with wheel
 * events of its own, so that everything is handled like a real scroll.
 */
class KineticScroller : public QObject
{
    Q_OBJECT

public:
    explicit KineticScroller(QObject *parent = nullptr);

    void setEnabled(bool enabled);
    /** In milliseconds, see Fling. */
    void setTimeConstant(double timeConstant);

    bool isScrolling() const
    {
        return m_timer.isActive();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private:
    /** What TerminalDisplay::wheelEvent() does with the events. */
    enum class Target {
        Nothing,
        Scrollback,
        ArrowKeys,
        MouseTracking,
    };

    static Target targetOf(const Konsole::TerminalDisplay *display);

    void wheelEvent(Konsole::TerminalDisplay *display, const QWheelEvent *event);
    void start(Konsole::TerminalDisplay *display, const QWheelEvent *event);
    void stop();
    /** Whether the terminal still is what was scrolled, and is not at its end. */
    bool canContinue(int direction) const;

    double m_timeConstant = 325;
    QElapsedTimer m_clock;
    VelocityTracker m_tracker;
    HoldGesture m_hold;

    QBasicTimer m_timer;
    QElapsedTimer m_elapsed;
    Fling m_fling;
    QPointer<Konsole::TerminalDisplay> m_display;
    Target m_target = Target::Nothing;
    QPointF m_position;
    Qt::KeyboardModifiers m_modifiers;
};
