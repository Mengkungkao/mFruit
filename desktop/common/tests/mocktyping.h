// A compositor of the test's own, with a keyboard and zwp_text_input_v3, for
// what an app tells it about text being typed. It listens in a folder of the
// test's, and shows nothing.
//
//     MockTyping typing;  // before QGuiApplication: it sets WAYLAND_DISPLAY
//     typing.focus(true); // the window shown last has the keyboard
//     typing.enabled();   // the app says that text is typed
#pragma once

#include <atomic>
#include <functional>
#include <memory>

class MockTyping
{
public:
    enum Order { KeyboardFirst, TextFirst };

    MockTyping();
    ~MockTyping();

    bool isValid() const;
    // A window is there and has been drawn.
    bool shown() const;
    // Gives the window the keyboard, or takes it away.
    void focus(bool on, Order order = KeyboardFirst);
    // As the app committed it last.
    bool enabled() const;
    // How many times it went from off to on: each brings the on-screen
    // keyboard up.
    int timesEnabled() const;

private:
    struct Server;
    std::unique_ptr<Server> m_server;
};
