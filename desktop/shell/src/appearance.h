// Light or dark, for the whole desktop: Control Centre's Dark Mode. The
// choice is GNOME's interface settings in GSettings (dconf), which GTK and
// Qt apps follow (Qt through its GTK platform theme):
//
//   - color-scheme is "prefer-dark" or "default", for GTK 4, libadwaita and
//     the shell itself;
//   - gtk-theme goes between mFruit and mFruit-Dark (mfruitos-desktop-theme),
//     for GTK 3 and Qt apps; a theme the person chose that is not one of
//     those is left alone.
//
// labwc's title bars and menus follow the theme named in the person's own
// ~/.config/labwc/rc.xml, which the session merges over /etc/xdg/labwc/: the
// shell writes <theme><name> there (and no more), as Raspberry Pi's own
// appearance settings do, then asks labwc to read its settings again
// (SIGHUP to $LABWC_PID, which is what labwc --reconfigure does).
//
// The shell follows GSettings' change signals, so a change made elsewhere
// (gsettings set ...) reaches it too: nothing is polled.
#pragma once

#include <QObject>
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

public:
    explicit Appearance(QObject *parent = nullptr);
    ~Appearance() override;

    bool available() const { return m_settings != nullptr; }
    bool dark() const { return m_dark; }

    Q_INVOKABLE void setDark(bool dark);
    // Reads the settings again; GSettings' changed signal calls it.
    void read();

    // The rules, public for the tests.
    // Whether these settings mean dark.
    static bool isDark(const QString &colorScheme, const QString &gtkTheme);
    // The GTK theme for light or dark: mFruit and mFruit-Dark change places,
    // any other theme stays.
    static QString gtkThemeFor(const QString &current, bool dark);
    // labwc's rc.xml with its theme named: a new file when there is none
    // (rcxml null), the same file with <theme><name> set otherwise. Nothing
    // (nullopt) when the file names another theme than mFruit or
    // mFruit-Dark, or cannot be read as XML: it is left as it is.
    static std::optional<QByteArray> withLabwcTheme(const QByteArray &rcxml, const QString &theme);
    // ~/.config/labwc/rc.xml, or where $XDG_CONFIG_HOME says.
    static QString labwcConfigPath();

Q_SIGNALS:
    void darkChanged();

private:
    void writeLabwcTheme(bool dark);

    // GSettings, as an opaque pointer: GLib's headers stay out of this one.
    void *m_settings = nullptr;
    bool m_dark = false;
};
