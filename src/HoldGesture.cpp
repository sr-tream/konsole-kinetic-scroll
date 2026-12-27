#include "HoldGesture.h"

#include "qwayland-pointer-gestures-unstable-v1.h"

#include <QGuiApplication>
#include <QWaylandClientExtension>

#include <wayland-client-protocol.h>

class HoldGesture::Manager : public QWaylandClientExtensionTemplate<Manager>, public QtWayland::zwp_pointer_gestures_v1
{
public:
    Manager()
        : QWaylandClientExtensionTemplate<Manager>(ZWP_POINTER_GESTURES_V1_GET_HOLD_GESTURE_SINCE_VERSION)
    {
        initialize();
    }

    ~Manager() override
    {
        if (isActive() && zwp_pointer_gestures_v1::version() >= ZWP_POINTER_GESTURES_V1_RELEASE_SINCE_VERSION) {
            release();
        }
    }

    bool isSupported() const
    {
        return isActive() && zwp_pointer_gestures_v1::version() >= ZWP_POINTER_GESTURES_V1_GET_HOLD_GESTURE_SINCE_VERSION;
    }
};

class HoldGesture::Gesture : public QtWayland::zwp_pointer_gesture_hold_v1
{
public:
    Gesture(::zwp_pointer_gesture_hold_v1 *object, HoldGesture *owner)
        : QtWayland::zwp_pointer_gesture_hold_v1(object)
        , m_owner(owner)
    {
    }

    ~Gesture() override
    {
        destroy();
    }

protected:
    void zwp_pointer_gesture_hold_v1_begin(uint32_t, uint32_t, ::wl_surface *, uint32_t) override
    {
        // Queued, because the receiver deletes this object
        QMetaObject::invokeMethod(m_owner, &HoldGesture::begun, Qt::QueuedConnection);
    }

private:
    HoldGesture *const m_owner;
};

HoldGesture::HoldGesture(QObject *parent)
    : QObject(parent)
{
    // Konsole deletes its plugins after the application object
    connect(qApp, &QCoreApplication::aboutToQuit, this, &HoldGesture::release);
}

HoldGesture::~HoldGesture()
{
    if (qApp) {
        release();
    }
}

void HoldGesture::start()
{
    m_gesture.reset();
    auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    if (!wayland || !wayland->pointer() || m_released) {
        return;
    }
    if (!m_manager) {
        m_manager = std::make_unique<Manager>();
    }
    if (m_manager->isSupported()) {
        m_gesture = std::make_unique<Gesture>(m_manager->get_hold_gesture(wayland->pointer()), this);
    }
}

void HoldGesture::stop()
{
    m_gesture.reset();
}

void HoldGesture::release()
{
    m_released = true;
    m_gesture.reset();
    m_manager.reset();
}

#include "moc_HoldGesture.cpp"
