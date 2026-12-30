// Whether there is an on-screen keyboard to choose anything about: Raspberry
// Pi's, squeekboard, is installed, and raspi-config has not turned it off,
// which takes its autostart file away.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class ScreenKeyboard : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // As it was when this was made: each time the page opens.
    Q_PROPERTY(bool offered READ isOffered CONSTANT)

public:
    explicit ScreenKeyboard(QObject *parent = nullptr);

    bool isOffered() const { return m_offered; }

    static bool offered(const QString &autostart, const QString &program);

private:
    bool m_offered;
};
