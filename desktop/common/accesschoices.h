// What the person chose to see and use the desktop better, on Settings'
// Accessibility page, in GNOME's settings (GSettings, kept by dconf), which
// other apps read too:
//
//   org.gnome.desktop.interface       text-scaling-factor, cursor-size,
//                                     enable-animations
//   org.gnome.desktop.a11y.interface  high-contrast
//   org.gnome.desktop.a11y.magnifier  lens-mode (zoom around the pointer)
//   org.mfruitos.desktop.a11y         screen-keyboard-always (mFruit OS's own,
//                                     from mfruitos-shell)
//
//     AccessChoices { id: access }
//     Binding { target: Theme; property: "textScale"; value: access.textScale }
//
// Settings writes them; each app follows those that are about what it draws,
// and the shell has the compositor follow the rest. A change made by anyone,
// `gsettings set` too, is announced: nothing is polled.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class AccessChoices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // GNOME's settings are installed (gsettings-desktop-schemas).
    Q_PROPERTY(bool available READ available CONSTANT)
    // From 1 to 1.5, which mFruit OS's apps are laid out for.
    Q_PROPERTY(double textScale READ textScale WRITE setTextScale NOTIFY changed)
    // In pixels, from 24 to 96.
    Q_PROPERTY(int pointerSize READ pointerSize WRITE setPointerSize NOTIFY changed)
    Q_PROPERTY(bool reduceMotion READ reduceMotion WRITE setReduceMotion NOTIFY changed)
    Q_PROPERTY(bool highContrast READ highContrast WRITE setHighContrast NOTIFY changed)
    // Zoom shows the part around the pointer, not the whole screen.
    Q_PROPERTY(bool zoomLens READ zoomLens WRITE setZoomLens NOTIFY changed)
    // The on-screen keyboard opens for every text field, also with a keyboard
    // connected.
    Q_PROPERTY(bool keyboardAlways READ keyboardAlways WRITE setKeyboardAlways NOTIFY changed)

public:
    explicit AccessChoices(QObject *parent = nullptr);
    ~AccessChoices() override;

    bool available() const { return m_interface && m_contrast && m_magnifier; }
    double textScale() const;
    int pointerSize() const;
    bool reduceMotion() const;
    bool highContrast() const;
    bool zoomLens() const;
    bool keyboardAlways() const;

    void setTextScale(double scale);
    void setPointerSize(int size);
    void setReduceMotion(bool on);
    void setHighContrast(bool on);
    void setZoomLens(bool on);
    void setKeyboardAlways(bool on);

Q_SIGNALS:
    void changed();

private:
    // GSettings, as opaque pointers: GLib's headers stay out of this one.
    void *m_interface = nullptr;
    void *m_contrast = nullptr;
    void *m_magnifier = nullptr;
    void *m_own = nullptr;
};
