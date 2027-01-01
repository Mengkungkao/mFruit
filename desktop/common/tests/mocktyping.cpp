#include "mocktyping.h"

#include "text-input-unstable-v3-server-protocol.h"
#include "xdg-shell-server-protocol.h"
#include <wayland-server.h>

#include <algorithm>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <string>
#include <sys/eventfd.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

struct MockTyping::Server {
    wl_display *display = nullptr;
    std::string folder;
    std::thread thread;
    int wake = -1;
    std::mutex mutex;
    std::condition_variable answered;
    std::function<void()> task;

    // Of the thread.
    wl_resource *surface = nullptr;
    wl_resource *xdgSurface = nullptr;
    wl_resource *toplevel = nullptr;
    wl_resource *buffer = nullptr;
    std::vector<wl_resource *> frames;
    std::vector<wl_resource *> keyboards;
    std::vector<wl_resource *> inputs;
    bool configured = false;
    bool pending = false;

    std::atomic_bool isShown = false;
    std::atomic_bool isEnabled = false;
    std::atomic_int times = 0;

    void run(std::function<void()> what)
    {
        std::unique_lock lock(mutex);
        task = std::move(what);
        const uint64_t one = 1;
        [[maybe_unused]] const auto wrote = write(wake, &one, sizeof one);
        answered.wait(lock, [this] { return !task; });
    }
};

namespace {
template<typename T>
T *self(wl_resource *resource)
{
    return static_cast<T *>(wl_resource_get_user_data(resource));
}

void destroy(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

// Requests that change nothing here, whatever they carry.
template<typename... Args>
void ignore(wl_client *, wl_resource *, Args...)
{
}
} // namespace

// The handlers need MockTyping::Server, which is private: they are its own.
struct Handlers
{
    template<typename S>
    struct Of
    {
        static void forget(std::vector<wl_resource *> &list, wl_resource *resource)
        {
            list.erase(std::remove(list.begin(), list.end(), resource), list.end());
        }

        // wl_surface
        static void attach(wl_client *, wl_resource *resource, wl_resource *buffer, int32_t, int32_t)
        {
            self<S>(resource)->buffer = buffer;
        }
        static void frame(wl_client *client, wl_resource *resource, uint32_t id)
        {
            self<S>(resource)->frames.push_back(wl_resource_create(client, &wl_callback_interface, 1, id));
        }
        static void commit(wl_client *, wl_resource *resource)
        {
            S *s = self<S>(resource);
            if (resource == s->surface && s->toplevel && !s->configured) {
                s->configured = true;
                wl_array states;
                wl_array_init(&states);
                xdg_toplevel_send_configure(s->toplevel, 0, 0, &states);
                wl_array_release(&states);
                xdg_surface_send_configure(s->xdgSurface, wl_display_next_serial(s->display));
            }
            if (s->buffer) {
                wl_buffer_send_release(s->buffer);
                s->buffer = nullptr;
                if (resource == s->surface && s->configured)
                    s->isShown = true;
            }
            for (wl_resource *callback : std::exchange(s->frames, {})) {
                wl_callback_send_done(callback, 0);
                wl_resource_destroy(callback);
            }
        }

        // wl_compositor
        static void createSurface(wl_client *client, wl_resource *resource, uint32_t id)
        {
            static const struct wl_surface_interface surface = {
                destroy, attach, ignore<int32_t, int32_t, int32_t, int32_t>, frame, ignore<wl_resource *>,
                ignore<wl_resource *>, commit, ignore<int32_t>, ignore<int32_t>,
                ignore<int32_t, int32_t, int32_t, int32_t>, ignore<int32_t, int32_t>,
            };
            wl_resource *made = wl_resource_create(client, &wl_surface_interface, wl_resource_get_version(resource), id);
            wl_resource_set_implementation(made, &surface, self<S>(resource), [](wl_resource *gone) {
                S *s = self<S>(gone);
                if (s->surface == gone) {
                    s->surface = nullptr;
                    s->isShown = false;
                }
            });
        }
        static void createRegion(wl_client *client, wl_resource *, uint32_t id)
        {
            static const struct wl_region_interface region = {
                destroy, ignore<int32_t, int32_t, int32_t, int32_t>, ignore<int32_t, int32_t, int32_t, int32_t>,
            };
            wl_resource_set_implementation(wl_resource_create(client, &wl_region_interface, 1, id), &region, nullptr,
                                           nullptr);
        }

        // xdg_wm_base
        static void getToplevel(wl_client *client, wl_resource *resource, uint32_t id)
        {
            static const struct xdg_toplevel_interface toplevel = {
                destroy, ignore<wl_resource *>, ignore<const char *>, ignore<const char *>,
                ignore<wl_resource *, uint32_t, int32_t, int32_t>, ignore<wl_resource *, uint32_t>,
                ignore<wl_resource *, uint32_t, uint32_t>, ignore<int32_t, int32_t>, ignore<int32_t, int32_t>,
                ignore<>, ignore<>, ignore<wl_resource *>, ignore<>, ignore<>,
            };
            S *s = self<S>(resource);
            s->toplevel = wl_resource_create(client, &xdg_toplevel_interface, 1, id);
            s->configured = false;
            wl_resource_set_implementation(s->toplevel, &toplevel, s, [](wl_resource *gone) {
                if (self<S>(gone)->toplevel == gone)
                    self<S>(gone)->toplevel = nullptr;
            });
        }
        static void getXdgSurface(wl_client *client, wl_resource *resource, uint32_t id, wl_resource *surface)
        {
            static const struct xdg_surface_interface xdgSurface = {
                destroy, getToplevel, ignore<uint32_t, wl_resource *, wl_resource *>,
                ignore<int32_t, int32_t, int32_t, int32_t>, ignore<uint32_t>,
            };
            S *s = self<S>(resource);
            s->surface = surface;
            s->isShown = false;
            s->xdgSurface = wl_resource_create(client, &xdg_surface_interface, 1, id);
            wl_resource_set_implementation(s->xdgSurface, &xdgSurface, s, nullptr);
        }

        // wl_seat
        static void getKeyboard(wl_client *client, wl_resource *resource, uint32_t id)
        {
            static const struct wl_keyboard_interface keyboard = { destroy };
            S *s = self<S>(resource);
            wl_resource *made = wl_resource_create(client, &wl_keyboard_interface, wl_resource_get_version(resource), id);
            wl_resource_set_implementation(made, &keyboard, s,
                                           [](wl_resource *gone) { forget(self<S>(gone)->keyboards, gone); });
            s->keyboards.push_back(made);
            const int none = open("/dev/null", O_RDONLY | O_CLOEXEC);
            wl_keyboard_send_keymap(made, WL_KEYBOARD_KEYMAP_FORMAT_NO_KEYMAP, none, 0);
            close(none);
        }

        // zwp_text_input_v3
        static void enable(wl_client *, wl_resource *resource) { self<S>(resource)->pending = true; }
        static void disable(wl_client *, wl_resource *resource) { self<S>(resource)->pending = false; }
        static void commitText(wl_client *, wl_resource *resource)
        {
            S *s = self<S>(resource);
            if (s->pending && !s->isEnabled)
                ++s->times;
            s->isEnabled = s->pending;
        }
        static void getTextInput(wl_client *client, wl_resource *resource, uint32_t id, wl_resource *)
        {
            static const struct zwp_text_input_v3_interface input = {
                destroy, enable, disable, ignore<const char *, int32_t, int32_t>, ignore<uint32_t>,
                ignore<uint32_t, uint32_t>, ignore<int32_t, int32_t, int32_t, int32_t>, commitText,
            };
            S *s = self<S>(resource);
            wl_resource *made = wl_resource_create(client, &zwp_text_input_v3_interface, 1, id);
            wl_resource_set_implementation(made, &input, s,
                                           [](wl_resource *gone) { forget(self<S>(gone)->inputs, gone); });
            s->inputs.push_back(made);
        }

        template<const wl_interface *interface, int version, const auto *implementation>
        static void offer(S *s)
        {
            wl_global_create(s->display, interface, version, s, [](wl_client *client, void *data, uint32_t v, uint32_t id) {
                wl_resource *made = wl_resource_create(client, interface, int(v), id);
                wl_resource_set_implementation(made, implementation, data, nullptr);
                if (interface == &wl_seat_interface)
                    wl_seat_send_capabilities(made, WL_SEAT_CAPABILITY_KEYBOARD);
            });
        }

        static constexpr struct wl_compositor_interface compositor = { createSurface, createRegion };
        static constexpr struct wl_seat_interface seat = { ignore<uint32_t>, getKeyboard, ignore<uint32_t>, destroy };
        static constexpr struct xdg_wm_base_interface shell = { destroy, ignore<uint32_t>, getXdgSurface,
                                                                ignore<uint32_t> };
        static constexpr struct zwp_text_input_manager_v3_interface manager = { destroy, getTextInput };

        static void offerAll(S *s)
        {
            wl_display_init_shm(s->display);
            offer<&wl_compositor_interface, 4, &compositor>(s);
            offer<&wl_seat_interface, 5, &seat>(s);
            offer<&xdg_wm_base_interface, 1, &shell>(s);
            offer<&zwp_text_input_manager_v3_interface, 1, &manager>(s);
        }

        static void focus(S *s, bool on, bool textFirst)
        {
            if (!s->surface)
                return;
            const auto keyboard = [&] {
                for (wl_resource *k : s->keyboards) {
                    const uint32_t serial = wl_display_next_serial(s->display);
                    if (on) {
                        wl_array keys;
                        wl_array_init(&keys);
                        wl_keyboard_send_enter(k, serial, s->surface, &keys);
                        wl_keyboard_send_modifiers(k, serial, 0, 0, 0, 0);
                        wl_array_release(&keys);
                    } else {
                        wl_keyboard_send_leave(k, serial, s->surface);
                    }
                }
            };
            const auto text = [&] {
                for (wl_resource *input : s->inputs)
                    on ? zwp_text_input_v3_send_enter(input, s->surface)
                       : zwp_text_input_v3_send_leave(input, s->surface);
            };
            if (textFirst)
                text();
            keyboard();
            if (!textFirst) {
                // In a batch of its own, as over a busy socket.
                wl_display_flush_clients(s->display);
                usleep(50000);
                text();
            }
        }
    };
};

MockTyping::MockTyping()
    : m_server(new Server)
{
    char folder[] = "/tmp/mfruit-typing-XXXXXX";
    if (!mkdtemp(folder))
        return;
    m_server->folder = folder;
    const std::string socket = m_server->folder + "/wayland";
    m_server->wake = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    m_server->display = wl_display_create();
    setenv("XDG_RUNTIME_DIR", folder, 1);
    if (wl_display_add_socket(m_server->display, "wayland") != 0) {
        wl_display_destroy(std::exchange(m_server->display, nullptr));
        return;
    }
    setenv("WAYLAND_DISPLAY", socket.c_str(), 1);
    unsetenv("WAYLAND_SOCKET");
    Handlers::Of<Server>::offerAll(m_server.get());
    wl_event_loop_add_fd(wl_display_get_event_loop(m_server->display), m_server->wake, WL_EVENT_READABLE,
        [](int fd, uint32_t, void *data) {
            auto *s = static_cast<Server *>(data);
            uint64_t count;
            [[maybe_unused]] const auto got = read(fd, &count, sizeof count);
            const std::lock_guard lock(s->mutex);
            if (s->task)
                s->task();
            s->task = nullptr;
            s->answered.notify_all();
            return 0;
        }, m_server.get());
    m_server->thread = std::thread([display = m_server->display] { wl_display_run(display); });
}

MockTyping::~MockTyping()
{
    if (m_server->thread.joinable()) {
        m_server->run([this] { wl_display_terminate(m_server->display); });
        m_server->thread.join();
    }
    if (m_server->display) {
        wl_display_destroy_clients(m_server->display);
        wl_display_destroy(m_server->display);
    }
    if (m_server->wake >= 0)
        close(m_server->wake);
    if (!m_server->folder.empty())
        rmdir(m_server->folder.c_str());
}

bool MockTyping::isValid() const
{
    return m_server->display != nullptr;
}

bool MockTyping::shown() const
{
    return m_server->isShown;
}

void MockTyping::focus(bool on, Order order)
{
    m_server->run([&] { Handlers::Of<Server>::focus(m_server.get(), on, order == TextFirst); });
}

bool MockTyping::enabled() const
{
    return m_server->isEnabled;
}

int MockTyping::timesEnabled() const
{
    return m_server->times;
}
