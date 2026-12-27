#include "Compositor.h"

#include "pointer-gestures-unstable-v1-server.h"
#include "xdg-shell-server.h"

#include <wayland-server.h>

#include <algorithm>
#include <chrono>
#include <future>
#include <list>
#include <mutex>
#include <set>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

namespace
{
uint32_t now()
{
    using namespace std::chrono;
    return uint32_t(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

void destroyResource(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

template<typename... Arguments>
void ignore(wl_client *, wl_resource *, Arguments...)
{
}

struct Surface {
    wl_resource *resource = nullptr;
    wl_resource *buffer = nullptr;
    std::vector<wl_resource *> frames;
};
}

struct Compositor::Private {
    wl_display *display = nullptr;
    std::string socket;
    std::thread thread;
    int wakeup = -1;
    std::mutex mutex;
    std::list<std::packaged_task<void()>> tasks;

    std::set<wl_resource *> pointers;
    std::set<wl_resource *> holds;
    wl_resource *window = nullptr; // the surface of the first toplevel
    uint32_t serial = 0;

    static Private *of(wl_resource *resource)
    {
        return static_cast<Private *>(wl_resource_get_user_data(resource));
    }

    /** Only the client whose window is shown gets events. */
    bool hasFocus(wl_resource *resource) const
    {
        return window && wl_resource_get_client(resource) == wl_resource_get_client(window);
    }

    template<typename Function>
    void forPointers(Function function)
    {
        for (wl_resource *pointer : pointers) {
            if (hasFocus(pointer)) {
                function(pointer);
                wl_pointer_send_frame(pointer);
            }
        }
    }

    void createGlobals();
};

namespace
{
// wl_surface

const struct wl_surface_interface surfaceImplementation = {
    .destroy = destroyResource,
    .attach =
        [](wl_client *, wl_resource *resource, wl_resource *buffer, int32_t, int32_t) {
            static_cast<Surface *>(wl_resource_get_user_data(resource))->buffer = buffer;
        },
    .damage = ignore,
    .frame =
        [](wl_client *client, wl_resource *resource, uint32_t id) {
            auto *surface = static_cast<Surface *>(wl_resource_get_user_data(resource));
            surface->frames.push_back(wl_resource_create(client, &wl_callback_interface, 1, id));
        },
    .set_opaque_region = ignore,
    .set_input_region = ignore,
    .commit =
        [](wl_client *, wl_resource *resource) {
            auto *surface = static_cast<Surface *>(wl_resource_get_user_data(resource));
            if (surface->buffer) {
                wl_buffer_send_release(surface->buffer);
                surface->buffer = nullptr;
            }
            for (wl_resource *frame : std::exchange(surface->frames, {})) {
                wl_callback_send_done(frame, now());
                wl_resource_destroy(frame);
            }
        },
    .set_buffer_transform = ignore,
    .set_buffer_scale = ignore,
    .damage_buffer = ignore,
    .offset = ignore,
};

const struct wl_region_interface regionImplementation = {
    .destroy = destroyResource,
    .add = ignore,
    .subtract = ignore,
};

const struct wl_compositor_interface compositorImplementation = {
    .create_surface =
        [](wl_client *client, wl_resource *resource, uint32_t id) {
            auto *surface = new Surface;
            surface->resource = wl_resource_create(client, &wl_surface_interface, wl_resource_get_version(resource), id);
            wl_resource_set_implementation(surface->resource, &surfaceImplementation, surface, [](wl_resource *destroyed) {
                delete static_cast<Surface *>(wl_resource_get_user_data(destroyed));
            });
        },
    .create_region =
        [](wl_client *client, wl_resource *, uint32_t id) {
            wl_resource_set_implementation(wl_resource_create(client, &wl_region_interface, 1, id), &regionImplementation, nullptr, nullptr);
        },
};

// xdg_shell. The user data of an xdg_surface is its wl_surface.

const struct xdg_positioner_interface positionerImplementation = {
    .destroy = destroyResource,
    .set_size = ignore,
    .set_anchor_rect = ignore,
    .set_anchor = ignore,
    .set_gravity = ignore,
    .set_constraint_adjustment = ignore,
    .set_offset = ignore,
    .set_reactive = ignore,
    .set_parent_size = ignore,
    .set_parent_configure = ignore,
};

const struct xdg_toplevel_interface toplevelImplementation = {
    .destroy = destroyResource,
    .set_parent = ignore,
    .set_title = ignore,
    .set_app_id = ignore,
    .show_window_menu = ignore,
    .move = ignore,
    .resize = ignore,
    .set_max_size = ignore,
    .set_min_size = ignore,
    .set_maximized = ignore,
    .unset_maximized = ignore,
    .set_fullscreen = ignore,
    .unset_fullscreen = ignore,
    .set_minimized = ignore,
};

const struct xdg_popup_interface popupImplementation = {
    .destroy = destroyResource,
    .grab = ignore,
    .reposition = ignore,
};
}

void Compositor::Private::createGlobals()
{
    wl_display_init_shm(display);

    wl_global_create(display, &wl_compositor_interface, 4, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        wl_resource_set_implementation(wl_resource_create(client, &wl_compositor_interface, int(version), id), &compositorImplementation, data, nullptr);
    });

    wl_global_create(display, &wl_output_interface, 2, this, [](wl_client *client, void *, uint32_t version, uint32_t id) {
        wl_resource *output = wl_resource_create(client, &wl_output_interface, int(version), id);
        wl_output_send_geometry(output, 0, 0, 500, 300, WL_OUTPUT_SUBPIXEL_UNKNOWN, "Test", "Test", WL_OUTPUT_TRANSFORM_NORMAL);
        wl_output_send_mode(output, WL_OUTPUT_MODE_CURRENT, 1920, 1080, 60000);
        wl_output_send_scale(output, 1);
        wl_output_send_done(output);
    });

    static const struct wl_pointer_interface pointerImplementation = {
        .set_cursor = ignore,
        .release = destroyResource,
    };
    static const struct wl_seat_interface seatImplementation = {
        .get_pointer =
            [](wl_client *client, wl_resource *resource, uint32_t id) {
                wl_resource *pointer = wl_resource_create(client, &wl_pointer_interface, wl_resource_get_version(resource), id);
                wl_resource_set_implementation(pointer, &pointerImplementation, of(resource), [](wl_resource *destroyed) {
                    of(destroyed)->pointers.erase(destroyed);
                });
                of(resource)->pointers.insert(pointer);
            },
        .get_keyboard = ignore,
        .get_touch = ignore,
        .release = destroyResource,
    };
    wl_global_create(display, &wl_seat_interface, 5, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        wl_resource *seat = wl_resource_create(client, &wl_seat_interface, int(version), id);
        wl_resource_set_implementation(seat, &seatImplementation, data, nullptr);
        wl_seat_send_capabilities(seat, WL_SEAT_CAPABILITY_POINTER);
        wl_seat_send_name(seat, "seat0");
    });

    static const struct xdg_surface_interface xdgSurfaceImplementation = {
        .destroy = destroyResource,
        .get_toplevel =
            [](wl_client *client, wl_resource *resource, uint32_t id) {
                wl_resource *toplevel = wl_resource_create(client, &xdg_toplevel_interface, wl_resource_get_version(resource), id);
                auto *surface = static_cast<wl_resource *>(wl_resource_get_user_data(resource));
                auto *d = static_cast<Private *>(wl_client_get_user_data(client));
                d->window = surface;
                wl_resource_set_implementation(toplevel, &toplevelImplementation, d, [](wl_resource *destroyed) {
                    of(destroyed)->window = nullptr;
                });
                wl_array states;
                wl_array_init(&states);
                *static_cast<uint32_t *>(wl_array_add(&states, sizeof(uint32_t))) = XDG_TOPLEVEL_STATE_ACTIVATED;
                xdg_toplevel_send_configure(toplevel, 0, 0, &states);
                wl_array_release(&states);
                xdg_surface_send_configure(resource, ++d->serial);
            },
        .get_popup =
            [](wl_client *client, wl_resource *resource, uint32_t id, wl_resource *, wl_resource *) {
                wl_resource *popup = wl_resource_create(client, &xdg_popup_interface, wl_resource_get_version(resource), id);
                wl_resource_set_implementation(popup, &popupImplementation, nullptr, nullptr);
            },
        .set_window_geometry = ignore,
        .ack_configure = ignore,
    };
    static const struct xdg_wm_base_interface shellImplementation = {
        .destroy = destroyResource,
        .create_positioner =
            [](wl_client *client, wl_resource *resource, uint32_t id) {
                wl_resource *positioner = wl_resource_create(client, &xdg_positioner_interface, wl_resource_get_version(resource), id);
                wl_resource_set_implementation(positioner, &positionerImplementation, nullptr, nullptr);
            },
        .get_xdg_surface =
            [](wl_client *client, wl_resource *resource, uint32_t id, wl_resource *surface) {
                wl_client_set_user_data(client, of(resource), nullptr);
                wl_resource *xdgSurface = wl_resource_create(client, &xdg_surface_interface, wl_resource_get_version(resource), id);
                wl_resource_set_implementation(xdgSurface, &xdgSurfaceImplementation, surface, nullptr);
            },
        .pong = ignore,
    };
    wl_global_create(display, &xdg_wm_base_interface, 3, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        wl_resource_set_implementation(wl_resource_create(client, &xdg_wm_base_interface, int(version), id), &shellImplementation, data, nullptr);
    });

    static const struct zwp_pointer_gesture_swipe_v1_interface swipeImplementation = {.destroy = destroyResource};
    static const struct zwp_pointer_gesture_pinch_v1_interface pinchImplementation = {.destroy = destroyResource};
    static const struct zwp_pointer_gesture_hold_v1_interface holdImplementation = {.destroy = destroyResource};
    static const struct zwp_pointer_gestures_v1_interface gesturesImplementation = {
        .get_swipe_gesture =
            [](wl_client *client, wl_resource *, uint32_t id, wl_resource *) {
                wl_resource_set_implementation(wl_resource_create(client, &zwp_pointer_gesture_swipe_v1_interface, 2, id), &swipeImplementation, nullptr, nullptr);
            },
        .get_pinch_gesture =
            [](wl_client *client, wl_resource *, uint32_t id, wl_resource *) {
                wl_resource_set_implementation(wl_resource_create(client, &zwp_pointer_gesture_pinch_v1_interface, 2, id), &pinchImplementation, nullptr, nullptr);
            },
        .release = destroyResource,
        .get_hold_gesture =
            [](wl_client *client, wl_resource *resource, uint32_t id, wl_resource *) {
                wl_resource *hold = wl_resource_create(client, &zwp_pointer_gesture_hold_v1_interface, 3, id);
                wl_resource_set_implementation(hold, &holdImplementation, of(resource), [](wl_resource *destroyed) {
                    of(destroyed)->holds.erase(destroyed);
                });
                of(resource)->holds.insert(hold);
            },
    };
    wl_global_create(display, &zwp_pointer_gestures_v1_interface, 3, this, [](wl_client *client, void *data, uint32_t version, uint32_t id) {
        wl_resource_set_implementation(wl_resource_create(client, &zwp_pointer_gestures_v1_interface, int(version), id), &gesturesImplementation, data, nullptr);
    });
}

Compositor::Compositor()
    : d(std::make_unique<Private>())
{
    d->display = wl_display_create();
    if (const char *name = wl_display_add_socket_auto(d->display)) {
        d->socket = name;
    }
    d->createGlobals();
    d->wakeup = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    wl_event_loop_add_fd(
        wl_display_get_event_loop(d->display),
        d->wakeup,
        WL_EVENT_READABLE,
        [](int fd, uint32_t, void *data) {
            uint64_t count = 0;
            [[maybe_unused]] const auto size = read(fd, &count, sizeof(count));
            auto *self = static_cast<Private *>(data);
            std::list<std::packaged_task<void()>> tasks;
            {
                const std::lock_guard lock(self->mutex);
                tasks.swap(self->tasks);
            }
            for (auto &task : tasks) {
                task();
            }
            return 0;
        },
        d.get());
    d->thread = std::thread([this] {
        wl_display_run(d->display);
    });
}

Compositor::~Compositor()
{
    run([this] {
        wl_display_terminate(d->display);
    });
    d->thread.join();
    wl_display_destroy_clients(d->display);
    wl_display_destroy(d->display);
    close(d->wakeup);
}

std::string Compositor::socketName() const
{
    return d->socket;
}

void Compositor::run(const std::function<void()> &function) const
{
    std::packaged_task<void()> task(function);
    std::future<void> done = task.get_future();
    {
        const std::lock_guard lock(d->mutex);
        d->tasks.push_back(std::move(task));
    }
    const uint64_t one = 1;
    [[maybe_unused]] const auto size = write(d->wakeup, &one, sizeof(one));
    done.wait();
}

void Compositor::enter(double x, double y)
{
    run([=, this] {
        d->forPointers([=, this](wl_resource *pointer) {
            wl_pointer_send_enter(pointer, ++d->serial, d->window, wl_fixed_from_double(x), wl_fixed_from_double(y));
        });
    });
}

void Compositor::scroll(double distance)
{
    run([=, this] {
        d->forPointers([=](wl_resource *pointer) {
            wl_pointer_send_axis_source(pointer, WL_POINTER_AXIS_SOURCE_FINGER);
            wl_pointer_send_axis(pointer, now(), WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_double(distance));
        });
    });
}

void Compositor::scrollStop()
{
    run([this] {
        d->forPointers([](wl_resource *pointer) {
            wl_pointer_send_axis_source(pointer, WL_POINTER_AXIS_SOURCE_FINGER);
            wl_pointer_send_axis_stop(pointer, now(), WL_POINTER_AXIS_VERTICAL_SCROLL);
        });
    });
}

void Compositor::wheel(int steps)
{
    run([=, this] {
        d->forPointers([=](wl_resource *pointer) {
            wl_pointer_send_axis_source(pointer, WL_POINTER_AXIS_SOURCE_WHEEL);
            wl_pointer_send_axis_discrete(pointer, WL_POINTER_AXIS_VERTICAL_SCROLL, steps);
            wl_pointer_send_axis(pointer, now(), WL_POINTER_AXIS_VERTICAL_SCROLL, wl_fixed_from_int(15 * steps));
        });
    });
}

void Compositor::hold(int fingers)
{
    run([=, this] {
        for (wl_resource *hold : d->holds) {
            if (d->hasFocus(hold)) {
                zwp_pointer_gesture_hold_v1_send_begin(hold, ++d->serial, now(), d->window, uint32_t(fingers));
            }
        }
    });
}

int Compositor::holdGestures() const
{
    int count = 0;
    run([&, this] {
        count = int(d->holds.size());
    });
    return count;
}

bool Compositor::hasPointer() const
{
    bool result = false;
    run([&, this] {
        result = std::any_of(d->pointers.cbegin(), d->pointers.cend(), [this](wl_resource *pointer) {
            return d->hasFocus(pointer);
        });
    });
    return result;
}
