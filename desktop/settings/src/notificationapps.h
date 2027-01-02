// The apps that have sent a notification, for the Notifications page, with
// the name and the icon of each (its desktop file's), and one notification to
// see what a banner is like:
//
//     NotificationApps { id: apps; choices: notificationChoices; onFailed: message => ... }
//     ... apps.list, apps.tryOne()
//
// An app that is not installed any more is not in the list; its choice stays,
// should it come back. A sender without a desktop file, such as a script, is
// there under the name it gives.
#pragma once

#include "notificationchoices.h"

#include <QObject>
#include <QPointer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class NotificationApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(NotificationChoices *choices READ choices WRITE setChoices NOTIFY choicesChanged)
    // By name: {id, name, icon}; icon is what its desktop file says, or "".
    // It changes only with the apps, not with what was chosen for one.
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)

public:
    explicit NotificationApps(QObject *parent = nullptr);

    NotificationChoices *choices() const { return m_choices; }
    void setChoices(NotificationChoices *choices);
    QVariantList list() const { return m_list; }

    // Shows one, in place of the last one shown this way.
    Q_INVOKABLE void tryOne();

    // The desktop file with this ID, as the menus find it: the person's own,
    // then mFruit OS's, then the system's; empty when there is none. Public
    // for the tests.
    static QString desktopFile(const QString &id);
    // The folders they are in, in that order.
    static QStringList folders();

Q_SIGNALS:
    void choicesChanged();
    void listChanged();
    // The one to try could not be shown.
    void failed(const QString &message);

private:
    void read();

    QPointer<NotificationChoices> m_choices;
    QVariantList m_list;
    uint m_tried = 0;
};
