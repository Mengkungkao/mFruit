// The warnings for which the light of the Whisplay HAT blinks red, as
// notifications: mfruitos-light finds them in the computer's log
// (org.mfruitos.Light1 on the system bus, platform/system). Closing the
// notification puts the warning away, and the light goes out. Without that
// service, on a computer with no such light, there are none.
#pragma once

#include <QDBusConnection>
#include <QHash>
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Notifications;
class QDBusPendingCallWatcher;
class QQmlEngine;
class QJSEngine;

class SecurityWarnings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    struct Warning
    {
        quint64 id = 0;
        QString kind;
        qint64 when = 0; // seconds since 1970
        QString who;
        QString from;
    };

    static SecurityWarnings *create(QQmlEngine *, QJSEngine *);
    SecurityWarnings(const QDBusConnection &bus, Notifications *notifications, QObject *parent = nullptr);

    static QString title(const Warning &warning);
    // Plain text. Who it was is what somebody typed, who may be a stranger.
    static QString text(const Warning &warning);

private Q_SLOTS:
    void look();

private:
    void looked(QDBusPendingCallWatcher *watcher);
    void gone();
    void closed(uint notification);

    QDBusConnection m_bus;
    Notifications *m_notifications;
    QHash<quint64, uint> m_shown; // a warning's number, its notification's
};
