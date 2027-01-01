// The size of the Settings window: a plain window at a size to suit the
// screen, in the middle of it (mfruitos-session's labwc has a rule that
// leaves Settings out of "apps open maximised"). On a screen too small for a
// window with anything around it, Settings fills the screen.
//
// The screen can change under it, on the Display page above all: the
// compositor keeps the title bar on the screen but does not make a window
// smaller, and the question whether to keep a setting has to be in sight. So
// the window follows the screen, unless a person gave it another size that
// still fits, or maximised it.
//
// While the on-screen keyboard shows, the window takes the room there is over
// it: the compositor keeps maximised windows off the keyboard, and leaves the
// others under it, with what is being typed out of sight.
#pragma once

#include <QObject>
#include <QPointer>
#include <QScreen>
#include <QSize>
#include <QWindow>

class SettingsWindow : public QObject
{
    Q_OBJECT

public:
    explicit SettingsWindow(QWindow *window, QObject *parent = nullptr);

    // The size of the window on a screen of this size, without its title
    // bar; empty where it should fill the screen.
    static QSize openingSize(const QSize &screen);

    // Shows the window, and follows its screen from then on.
    void open();
    void open(const QSize &screen);
    // The screen's size is now this.
    void fit(const QSize &screen);
    // The on-screen keyboard shows, or has gone.
    void setKeyboardShown(bool shown);

private:
    void follow(QScreen *screen);
    void makeRoom();

    QPointer<QWindow> m_window;
    QPointer<QScreen> m_screen;
    // The size it last gave the window, and whether it maximised it.
    QSize m_given;
    bool m_filling = false;
    bool m_keyboardShown = false;
    // The size to go back to once the keyboard has gone; empty when it made
    // no difference.
    QSize m_beforeKeyboard;
};
