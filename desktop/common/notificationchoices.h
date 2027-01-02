// What may interrupt, as the person chose it on Settings' Notifications page
// or in Control Centre, in GNOME's settings (GSettings, kept by dconf):
//
//   org.gnome.desktop.notifications              show-banners (false is Do
//                                                Not Disturb),
//                                                application-children
//   org.gnome.desktop.notifications.application  enable, show-banners, for
//                                                each app
//   org.mfruitos.desktop.notifications           quiet-hours, quiet-from,
//                                                quiet-to, banner-seconds
//                                                (mFruit OS's own, from
//                                                mfruitos-shell)
//
// Settings writes them, and the shell follows them (Notifications,
// QuietHours). A change made by anyone is announced: nothing is polled. Only
// an app's own two keys are read when they are needed.
#pragma once

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class NotificationChoices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // GNOME's settings are installed (gsettings-desktop-schemas).
    Q_PROPERTY(bool available READ available CONSTANT)
    // mFruit OS's own are there too.
    Q_PROPERTY(bool canSchedule READ canSchedule CONSTANT)
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY changed)
    Q_PROPERTY(bool quietHours READ quietHours WRITE setQuietHours NOTIFY changed)
    // In minutes after midnight.
    Q_PROPERTY(int quietFrom READ quietFrom WRITE setQuietFrom NOTIFY changed)
    Q_PROPERTY(int quietTo READ quietTo WRITE setQuietTo NOTIFY changed)
    // 0 is until the person closes it.
    Q_PROPERTY(int bannerSeconds READ bannerSeconds WRITE setBannerSeconds NOTIFY changed)

public:
    // What an app's notifications do.
    enum Show { Banners, Quietly, Off };
    Q_ENUM(Show)

    explicit NotificationChoices(QObject *parent = nullptr);
    ~NotificationChoices() override;

    bool available() const { return m_gnome != nullptr; }
    bool canSchedule() const { return m_own != nullptr; }
    bool doNotDisturb() const;
    // The person, or a program for them, chose it on or off.
    bool doNotDisturbChosen() const;
    bool quietHours() const;
    int quietFrom() const;
    int quietTo() const;
    int bannerSeconds() const;

    void setDoNotDisturb(bool on);
    void setQuietHours(bool on);
    void setQuietFrom(int minutes);
    void setQuietTo(int minutes);
    void setBannerSeconds(int seconds);

    // The apps that have sent a notification: desktop file IDs, or the name
    // one gave that has no desktop file.
    QStringList apps() const;
    // Remembers one; false when it is not one to remember: no name, a name
    // too long, or there are mostApps already.
    bool add(const QString &app);
    Q_INVOKABLE NotificationChoices::Show show(const QString &app) const;
    Q_INVOKABLE void setShow(const QString &app, NotificationChoices::Show show);

    static constexpr int mostApps = 100;
    // An app's name in the settings' paths, as GNOME makes it: small letters,
    // digits and single dashes. Public for the tests.
    static QString key(const QString &app);

Q_SIGNALS:
    void changed();

private:
    QStringList children() const;

    // GSettings, as opaque pointers: GLib's headers stay out of this one.
    void *m_gnome = nullptr;
    void *m_own = nullptr;
};
