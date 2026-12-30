// When the screen turns off by itself, as the person chose it on Settings'
// Lock Screen page, in GNOME's settings (GSettings, kept by dconf):
//
//   org.gnome.desktop.session  idle-delay  in seconds; 0 is never
//
//     RestChoices { id: rest }
//     ... rest.seconds
//
// Settings writes it, and the shell follows it (Rest). A change made by
// anyone, `gsettings set` too, is announced: nothing is polled.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class RestChoices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // GNOME's settings are installed (gsettings-desktop-schemas).
    Q_PROPERTY(bool available READ available CONSTANT)
    // How long nobody touches anything before the screen turns off; 0 is
    // never.
    Q_PROPERTY(int seconds READ seconds WRITE setSeconds NOTIFY changed)

public:
    explicit RestChoices(QObject *parent = nullptr);
    ~RestChoices() override;

    bool available() const { return m_session != nullptr; }
    int seconds() const;
    void setSeconds(int seconds);

Q_SIGNALS:
    void changed();

private:
    // GSettings, as an opaque pointer: GLib's headers stay out of this one.
    void *m_session = nullptr;
};
