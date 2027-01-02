// The apps that open at login, for the Startup Apps page: the files of the
// person's ~/.config/autostart (the freedesktop.org Desktop Application
// Autostart Specification), which the shell opens once the desktop is there.
//
//     StartupApps { id: startup; onFailed: message => ... }
//     ... startup.list, startup.setOn("org.thonny.Thonny.desktop", false)
//
// Apps write files there themselves. One that is turned off keeps its file,
// with Hidden=true, so that it stays in the list. What is chosen here is
// noted in the file (X-mFruit-Choice), by which the shell tells it from what
// an app did by itself; one added here has X-mFruit-Added, and opens as the
// app is installed, whatever its copy says.
//
// One whose app is not installed any more, or that is for other desktops, is
// not in the list: the shell does not open it.
#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class StartupApps : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // By name: {id, name, icon, on, added}; added is false for one that the
    // app put there itself.
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)

public:
    explicit StartupApps(QObject *parent = nullptr);

    QVariantList list() const { return m_list; }

    // The apps that can be added, by name: {id, name, icon}; those whose
    // name has the text, or all.
    Q_INVOKABLE QVariantList matching(const QString &text) const;

    // False, after failed, when it could not be written.
    Q_INVOKABLE bool add(const QString &id);
    Q_INVOKABLE bool setOn(const QString &id, bool on);
    Q_INVOKABLE bool remove(const QString &id);

Q_SIGNALS:
    void listChanged();
    void failed(const QString &message);

private:
    void read();
    void watch();
    bool fail(const QString &id, const QString &why);

    QString m_folder;
    QVariantList m_list;
    QFileSystemWatcher m_watcher;
    QTimer m_read;
};
