// Whether the on-screen keyboard shows: squeekboard says so on the session
// bus (sm.puri.OSK0, its Visible property). Nothing is polled, and it is
// never started from here.
#pragma once

#include <QObject>
#include <QVariantMap>

class KeyboardWatch : public QObject
{
    Q_OBJECT

public:
    explicit KeyboardWatch(QObject *parent = nullptr);

    bool isShown() const { return m_shown; }

Q_SIGNALS:
    void shownChanged(bool shown);

private Q_SLOTS:
    void propertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void read();
    void setShown(bool shown);

    bool m_shown = false;
};
