#pragma once

#include <QObject>

#include <memory>

/**
 * Tells when fingers are put on the touchpad, even if they do not move. Qt
 * supports only the other gestures of the Wayland protocol. On other platforms
 * and with compositors without this gesture nothing is ever reported.
 */
class HoldGesture : public QObject
{
    Q_OBJECT

public:
    explicit HoldGesture(QObject *parent = nullptr);
    ~HoldGesture() override;

    /** Has to be called again after each gesture and after stop(). */
    void start();
    void stop();

Q_SIGNALS:
    void begun();

private:
    class Manager;
    class Gesture;

    /** The objects must not outlive the connection to the compositor. */
    void release();

    std::unique_ptr<Manager> m_manager;
    std::unique_ptr<Gesture> m_gesture;
    bool m_released = false;
};
