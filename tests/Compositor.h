#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

/**
 * Just enough of a Wayland compositor to show a window and to scroll in it with
 * a touchpad. Runs in a thread of its own.
 */
class Compositor
{
public:
    Compositor();
    ~Compositor();

    /** For WAYLAND_DISPLAY, empty if it could not be started. */
    std::string socketName() const;

    /** The time of the events is that of the call, as with a real device. */
    void enter(double x, double y);
    void scroll(double distance);
    void scrollStop();
    void hold(int fingers);
    void wheel(int steps);

    int holdGestures() const;
    bool hasPointer() const;

private:
    struct Private;
    void run(const std::function<void()> &function) const;
    std::unique_ptr<Private> d;
};
