// How the whole desktop looks: light or dark (Control Centre's Dark Mode), the
// accent colour and the wallpaper. The choice is in GNOME's settings
// (DesktopLook, desktop/common), where the Settings app writes it and other
// apps read it: color-scheme, accent-color and the pictures. The shell draws
// itself with it, and has the rest follow, here at any change and when it
// starts:
//
//   - gtk-theme, for GTK 3 and Qt apps: mfruitos-desktop-theme has a theme for
//     each accent, light and dark (mFruit, mFruit-Dark, mFruit-Blue,
//     mFruit-Blue-Dark). A theme the person chose that is not one of those is
//     left alone;
//   - labwc's title bars and menus, which follow the theme named in the
//     person's own ~/.config/labwc/rc.xml, which the session merges over
//     /etc/xdg/labwc/: the shell writes <theme><name> there (and no more), as
//     Raspberry Pi's own appearance settings do, then asks labwc to read its
//     settings again (SIGHUP to $LABWC_PID, which is what labwc --reconfigure
//     does).
//   - what labwc does of the Accessibility page's choices (AccessChoices): more
//     contrast is themes of their own (mFruit-Blue-Contrast-Dark), zoom around
//     the pointer is <magnifier> in the same rc.xml, and the pointer's size is
//     XCURSOR_SIZE in ~/.config/labwc/environment.
//
// It follows GSettings' change signals, so a change made elsewhere
// (gsettings set ...) reaches everything too: nothing is polled.
#pragma once

#include "accesschoices.h"
#include "desktoplook.h"

#include <QObject>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <optional>

class Appearance : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // GSettings has GNOME's interface settings (gsettings-desktop-schemas).
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool dark READ dark NOTIFY darkChanged)
    // By GNOME's name, as Theme.accent takes it.
    Q_PROPERTY(QString accent READ accent NOTIFY accentChanged)
    // The picture for light or dark, as it is now; empty for the gradient.
    Q_PROPERTY(QUrl wallpaper READ wallpaper NOTIFY wallpaperChanged)
    // The wallpaper is the same picture in light and dark: a photo of the
    // person's, made for neither, so text on it brings its own contrast.
    Q_PROPERTY(bool ownPicture READ ownPicture NOTIFY wallpaperChanged)

public:
    explicit Appearance(QObject *parent = nullptr);

    bool available() const { return m_look.available(); }
    bool dark() const { return m_dark; }
    QString accent() const { return m_accent; }
    QUrl wallpaper() const { return m_wallpaper; }
    bool ownPicture() const { return m_ownPicture; }

    Q_INVOKABLE void setDark(bool dark);

    // The rules, public for the tests.
    // The theme for an accent, in light or dark, by the name
    // mfruitos-desktop-theme gives it.
    static QString themeName(const QString &accent, bool dark, bool contrast = false);
    // The GTK theme to use when it is current now: one of mFruit OS's gives
    // way to theme, any other stays.
    static QString gtkThemeFor(const QString &current, const QString &theme);
    // labwc's rc.xml with its theme named: a new file when there is none
    // (rcxml null), the same file with <theme><name> set otherwise. Nothing
    // (nullopt) when the file names a theme that is not mFruit OS's, or
    // cannot be read as XML: it is left as it is.
    static std::optional<QByteArray> withLabwcTheme(const QByteArray &rcxml, const QString &theme);
    // The same with zoom around the pointer, or of the whole screen. A size
    // that is neither, the person's own, stays, and so does what is not XML.
    static QByteArray withZoomLens(const QByteArray &rcxml, bool lens);
    // ~/.config/labwc/rc.xml, or where $XDG_CONFIG_HOME says.
    static QString labwcConfigPath();

Q_SIGNALS:
    void darkChanged();
    void accentChanged();
    void wallpaperChanged();

private:
    void read();
    void apply();
    // Whether it wrote something.
    bool writeLabwcConfig(const QString &theme);
    bool writePointerSize();

    DesktopLook m_look;
    AccessChoices m_access;
    bool m_started = false;
    bool m_dark = false;
    QString m_accent = QStringLiteral("orange");
    QUrl m_wallpaper;
    bool m_ownPicture = false;
};
