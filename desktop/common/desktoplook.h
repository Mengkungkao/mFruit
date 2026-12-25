// How the person wants the desktop to look, light or dark, the accent colour
// and the wallpaper, in GNOME's settings (GSettings, kept by dconf), which
// other apps read too:
//
//   org.gnome.desktop.interface   color-scheme ("prefer-dark" is dark),
//                                 accent-color, gtk-theme
//   org.gnome.desktop.background  picture-uri, picture-uri-dark,
//                                 picture-options ("none" for no picture)
//
// Settings writes the person's choice here and the shell applies it (its
// Appearance). A change made by anyone, `gsettings set` too, is announced:
// nothing is polled.
#pragma once

#include <QObject>
#include <QUrl>

class DesktopLook : public QObject
{
    Q_OBJECT

public:
    explicit DesktopLook(QObject *parent = nullptr);
    ~DesktopLook() override;

    // GNOME's settings are installed (gsettings-desktop-schemas).
    bool available() const { return m_interface != nullptr; }

    bool dark() const;
    // By GNOME's name, such as "blue"; empty before GNOME 47, which had none.
    QString accent() const;
    // The picture for light or for dark, a file here; empty for none.
    QUrl wallpaper(bool dark) const;
    QString gtkTheme() const;

    // False, with nothing changed, when GNOME's settings do not take it.
    bool setDark(bool dark);
    bool setAccent(const QString &accent);
    // Both at once; empty for no picture.
    bool setWallpaper(const QUrl &light, const QUrl &dark);
    bool setGtkTheme(const QString &theme);

    // Waits until what was set is written: before the program ends.
    static void sync();

Q_SIGNALS:
    void changed();

private:
    // GSettings, as opaque pointers: GLib's headers stay out of this one.
    void *m_interface = nullptr;
    void *m_background = nullptr;
};
