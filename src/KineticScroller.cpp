#include "KineticScroller.h"

#include <session/Session.h>
#include <terminalDisplay/TerminalDisplay.h>
#include <terminalDisplay/TerminalScrollBar.h>

#include <QCoreApplication>
#include <QScreen>
#include <QTimerEvent>
#include <QWheelEvent>

using namespace Konsole;

KineticScroller::KineticScroller(QObject *parent)
    : QObject(parent)
{
    m_clock.start();
    connect(&m_hold, &HoldGesture::begun, this, &KineticScroller::stop);
}

void KineticScroller::setEnabled(bool enabled)
{
    // For the whole application, as there is no notification about new views.
    // Installing it again does not result in a second one.
    if (enabled) {
        qApp->installEventFilter(this);
    } else {
        qApp->removeEventFilter(this);
        m_tracker.clear();
        stop();
    }
}

void KineticScroller::setTimeConstant(double timeConstant)
{
    m_timeConstant = timeConstant;
}

bool KineticScroller::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Wheel:
        if (auto *display = qobject_cast<TerminalDisplay *>(watched)) {
            wheelEvent(display, static_cast<QWheelEvent *>(event));
        }
        break;
    case QEvent::ShortcutOverride:
    case QEvent::KeyPress:
    case QEvent::MouseButtonPress:
    case QEvent::TouchBegin:
        stop();
        break;
    default:
        break;
    }
    return false;
}

void KineticScroller::wheelEvent(TerminalDisplay *display, const QWheelEvent *event)
{
    const Qt::ScrollPhase phase = event->phase();
    if (phase == Qt::ScrollMomentum) {
        // One of those sent below
        return;
    }

    // Qt delivers the end a second time if it was ignored, which must not stop
    // what the first one has started
    if (phase != Qt::ScrollEnd) {
        stop();
    }

    // Only touchpads have phases, a mouse wheel does not
    if (phase == Qt::NoScrollPhase || phase == Qt::ScrollBegin) {
        m_tracker.clear();
    }
    if (phase == Qt::NoScrollPhase) {
        return;
    }

    const QPoint angle = event->angleDelta();
    if (qAbs(angle.y()) >= qAbs(angle.x())) {
        const qint64 now = m_clock.elapsed();
        m_tracker.add(event->timestamp() ? qint64(event->timestamp()) : now, now, QPoint(angle.y(), event->pixelDelta().y()));
    }
    if (phase == Qt::ScrollEnd) {
        start(display, event);
        m_tracker.clear();
    }
}

void KineticScroller::start(TerminalDisplay *display, const QWheelEvent *event)
{
    // Ctrl changes the font size
    if (event->modifiers() & Qt::ControlModifier) {
        return;
    }
    const qint64 now = m_clock.elapsed();
    const QPointF velocity = m_tracker.velocity(event->timestamp() ? qint64(event->timestamp()) : now, now);
    const Fling fling(velocity, m_timeConstant);
    if (!fling.isValid()) {
        return;
    }

    m_fling = fling;
    m_display = display;
    m_target = targetOf(display);
    m_position = event->position();
    m_modifiers = event->modifiers();
    if (!canContinue(velocity.x() > 0 ? 1 : -1)) {
        return;
    }

    const qreal refreshRate = display->screen() ? display->screen()->refreshRate() : 60;
    m_timer.start(qBound(4, int(1000 / qMax(refreshRate, 1.0)), 16), Qt::PreciseTimer, this);
    m_elapsed.start();
    m_hold.start();
}

void KineticScroller::stop()
{
    if (m_timer.isActive()) {
        m_timer.stop();
        m_hold.stop();
    }
}

void KineticScroller::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_timer.timerId()) {
        QObject::timerEvent(event);
        return;
    }

    const double elapsed = double(m_elapsed.nsecsElapsed()) / 1e6;
    const QPoint delta = m_fling.advance(elapsed);
    if (!delta.isNull()) {
        if (!canContinue(delta.x() > 0 ? 1 : -1)) {
            stop();
            return;
        }
        QWheelEvent wheel(m_position,
                          m_display->mapToGlobal(m_position),
                          QPoint(0, delta.y()),
                          QPoint(0, delta.x()),
                          Qt::NoButton,
                          m_modifiers,
                          Qt::ScrollMomentum,
                          false,
                          Qt::MouseEventSynthesizedByApplication);
        QCoreApplication::sendEvent(m_display, &wheel);
    }
    if (m_fling.isFinished(elapsed)) {
        stop();
    }
}

KineticScroller::Target KineticScroller::targetOf(const TerminalDisplay *display)
{
    if (display->usesMouseTracking()) {
        return Target::MouseTracking;
    }
    if (display->scrollBar()->maximum() > 0) {
        return Target::Scrollback;
    }
    const Session::Ptr session = display->session();
    if (session && !session->isPrimaryScreen() && display->scrollBar()->alternateScrolling()) {
        return Target::ArrowKeys;
    }
    return Target::Nothing;
}

bool KineticScroller::canContinue(int direction) const
{
    // If a program exits or starts, it must not get what was meant for another
    if (!m_display || !m_display->isVisible() || m_target == Target::Nothing || targetOf(m_display) != m_target) {
        return false;
    }
    if (m_target == Target::Scrollback) {
        const QScrollBar *bar = m_display->scrollBar();
        return direction > 0 ? bar->value() > bar->minimum() : bar->value() < bar->maximum();
    }
    return true;
}

#include "moc_KineticScroller.cpp"
