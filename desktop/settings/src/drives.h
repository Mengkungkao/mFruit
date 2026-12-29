// The USB drives that are connected, for the Storage page, from UDisks
// (org.freedesktop.UDisks2 on the system bus), and taking one out safely:
// everything on it is written and closed, then it is turned off.
//
//     Drives { id: drives; active: page.isOpen }
//     ... drives.list, drives.eject(drive.id)
//
// A drive the system runs from is not in the list, nor is one with nothing
// on it that can be opened.
#pragma once

#include <QDBusMessage>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class Drives : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The page is open: it follows what is plugged in and out.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // Each { id, name, text, ejecting }; text is "4.1 GB of 32.0 GB used",
    // or its size when it is not open.
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)

public:
    explicit Drives(QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool active);
    QVariantList list() const;

    Q_INVOKABLE void eject(const QString &id);

Q_SIGNALS:
    void activeChanged();
    void listChanged();
    // It can be unplugged.
    void ejected(const QString &name);
    // It could not be; message says why.
    void failed(const QString &name, const QString &message);

private Q_SLOTS:
    void onChanged();

private:
    struct Volume
    {
        QString path;
        QStringList mounts;
        qulonglong size = 0;
    };
    struct Drive
    {
        QString name;
        bool canPowerOff = false;
        bool canEject = false;
        QList<Volume> volumes;
    };

    void read();
    void parse(const QDBusMessage &reply);
    // The next step of taking a drive out.
    void closeNext(const QString &id);
    void turnOff(const QString &id);
    void end(const QString &id, const QString &problem);

    bool m_active = false;
    bool m_reading = false;
    bool m_again = false;
    QTimer m_soon;
    QMap<QString, Drive> m_drives;
    // Those being taken out, as they were.
    QMap<QString, Drive> m_ejecting;
};
