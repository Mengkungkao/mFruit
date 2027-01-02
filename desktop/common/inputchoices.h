// How the person wants the mouse, the trackpad and the keyboard, on Settings'
// Keyboard & Mouse page, in GNOME's settings (GSettings, kept by dconf),
// which other apps and the on-screen keyboard read too:
//
//   org.gnome.desktop.peripherals.mouse     speed, natural-scroll,
//                                           left-handed, double-click
//   org.gnome.desktop.peripherals.touchpad  tap-to-click, natural-scroll
//   org.gnome.desktop.peripherals.keyboard  repeat, repeat-interval, delay
//   org.gnome.desktop.input-sources         sources (the layout), xkb-options
//                                           (what Caps Lock, Control and
//                                           Command do)
//   org.mfruitos.desktop.input              scroll-speed (mFruit OS's own,
//                                           from mfruitos-shell)
//
// Settings writes them, and the shell has the compositor follow
// (InputSettings). A change made by anyone is announced: nothing is polled.
#pragma once

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class InputChoices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // GNOME's settings are installed (gsettings-desktop-schemas).
    Q_PROPERTY(bool available READ available CONSTANT)
    // From -1, the slowest, to 1.
    Q_PROPERTY(double pointerSpeed READ pointerSpeed WRITE setPointerSpeed NOTIFY changed)
    // How many times as far as the wheel says, from 0.1 to 10.
    Q_PROPERTY(double scrollSpeed READ scrollSpeed WRITE setScrollSpeed NOTIFY changed)
    // mFruit OS's own settings are there too.
    Q_PROPERTY(bool canScrollSpeed READ canScrollSpeed CONSTANT)
    Q_PROPERTY(bool naturalScroll READ naturalScroll WRITE setNaturalScroll NOTIFY changed)
    // The right button is the main one.
    Q_PROPERTY(bool leftHanded READ leftHanded WRITE setLeftHanded NOTIFY changed)
    // The longest time between the two clicks, in milliseconds.
    Q_PROPERTY(int doubleClick READ doubleClick WRITE setDoubleClick NOTIFY changed)
    Q_PROPERTY(bool tapToClick READ tapToClick WRITE setTapToClick NOTIFY changed)
    Q_PROPERTY(bool touchpadNaturalScroll READ touchpadNaturalScroll WRITE setTouchpadNaturalScroll NOTIFY changed)
    // Milliseconds from one repeat of a held key to the next, and before the
    // first.
    Q_PROPERTY(int repeatInterval READ repeatInterval WRITE setRepeatInterval NOTIFY changed)
    Q_PROPERTY(int repeatDelay READ repeatDelay WRITE setRepeatDelay NOTIFY changed)
    // The first layout, as GNOME writes it: "au", "us+dvorak"; empty when
    // none was ever set, and set to that, as it came.
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY changed)
    // What Caps Lock does: "caps", "control", "escape" or "none".
    Q_PROPERTY(QString capsLock READ capsLock WRITE setCapsLock NOTIFY changed)
    Q_PROPERTY(bool swapControl READ swapControl WRITE setSwapControl NOTIFY changed)
    // Something other than the layout is not as it was at first.
    Q_PROPERTY(bool customised READ customised NOTIFY changed)

public:
    explicit InputChoices(QObject *parent = nullptr);
    ~InputChoices() override;

    bool available() const { return m_mouse && m_touchpad && m_keyboard && m_sources; }
    bool canScrollSpeed() const { return m_own; }
    double pointerSpeed() const;
    double scrollSpeed() const;
    bool naturalScroll() const;
    bool leftHanded() const;
    int doubleClick() const;
    bool tapToClick() const;
    bool touchpadNaturalScroll() const;
    // A held key repeats at all.
    bool repeats() const;
    int repeatInterval() const;
    int repeatDelay() const;
    QString layout() const;
    // Every layout there is: other programs can set several.
    QStringList layouts() const;
    // As xkb takes them, "caps:escape", those Settings knows nothing of too.
    QStringList options() const;
    QString capsLock() const;
    bool swapControl() const;
    bool customised() const;

    // Whether the person chose anything of it, or it is as it came.
    bool mouseChosen() const;
    bool doubleClickChosen() const;
    bool touchpadChosen() const;
    bool repeatChosen() const;
    bool layoutChosen() const;
    bool optionsChosen() const;

    void setPointerSpeed(double speed);
    void setScrollSpeed(double speed);
    void setNaturalScroll(bool on);
    void setLeftHanded(bool on);
    void setDoubleClick(int ms);
    void setTapToClick(bool on);
    void setTouchpadNaturalScroll(bool on);
    void setRepeatInterval(int ms);
    void setRepeatDelay(int ms);
    void setLayout(const QString &layout);
    void setCapsLock(const QString &what);
    void setSwapControl(bool on);

    // Everything but the layout, which the person's password is typed with.
    Q_INVOKABLE void restoreDefaults();

Q_SIGNALS:
    void changed();

private:
    void setOptions(const QStringList &options);

    // GSettings, as opaque pointers: GLib's headers stay out of this one.
    void *m_mouse = nullptr;
    void *m_touchpad = nullptr;
    void *m_keyboard = nullptr;
    void *m_sources = nullptr;
    void *m_own = nullptr;
};
