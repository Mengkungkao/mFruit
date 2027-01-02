// The apps that open the person's links and files, for the Default Apps page.
//
//     DefaultApps { id: defaults; onFailed: message => ... }
//     ... defaults.apps.browser.name, defaults.choose("browser", "chromium.desktop")
//
// The choice is the one every app goes by (the freedesktop.org MIME
// Applications specification, through GIO): the person's own file
// ~/.config/mimeapps.list, before what the system comes with
// (mfruit-mimeapps.list of mfruitos-desktop). Choosing one sets it for all the
// types of its kind that it opens; the others stay as they were.
//
// An app that runs in a terminal, that is for other desktops or that the menus
// hide cannot be chosen, and is not named: there is none, then.
#pragma once

#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

typedef struct _GAppInfoMonitor GAppInfoMonitor;

class DefaultApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // By kind (browser, email, pictures, pdf, music, videos, text, folders):
    // {id, name, icon}, empty when there is none.
    Q_PROPERTY(QVariantMap apps READ apps NOTIFY appsChanged)

public:
    explicit DefaultApps(QObject *parent = nullptr);
    ~DefaultApps() override;

    QVariantMap apps() const { return m_apps; }

    // The apps there are for a kind, by name: {id, name, icon, current}.
    Q_INVOKABLE QVariantList choices(const QString &kind) const;
    // False, after failed, when it could not be.
    Q_INVOKABLE bool choose(const QString &kind, const QString &id);
    // mFruit Store, to find one.
    Q_INVOKABLE void openStore();

Q_SIGNALS:
    void appsChanged();
    void failed(const QString &message);

private:
    void read();

    QVariantMap m_apps;
    // An app was installed or removed, or another program chose one.
    GAppInfoMonitor *m_monitor;
    unsigned long m_changed;
    QTimer m_read;
};
