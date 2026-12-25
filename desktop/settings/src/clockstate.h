// What the kernel knows of the computer's clock: whether it was set from the
// network, and whether it runs on while the computer is off.
//
//     ClockState { id: state; active: page.visible }
//     ... state.synchronised, state.keepsTime
#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

#include <functional>

class ClockState : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The network's time was taken: the kernel's word, as timedatectl's
    // "System clock synchronized". The kernel does not say when it changes,
    // so it is asked every second while active.
    Q_PROPERTY(bool synchronised READ synchronised NOTIFY synchronisedChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // There is a clock of its own (an RTC), so a time set by hand is kept.
    Q_PROPERTY(bool keepsTime READ keepsTime CONSTANT)

public:
    // The largest error of the clock, in microseconds (adjtimex(2)).
    using MaxError = std::function<long()>;

    explicit ClockState(QObject *parent = nullptr);
    // For the tests: another kernel, and folder of clocks.
    ClockState(MaxError maxError, const QString &clocks, QObject *parent = nullptr);

    bool synchronised() const { return m_synchronised; }
    bool active() const { return m_timer.isActive(); }
    void setActive(bool active);
    bool keepsTime() const { return m_keepsTime; }

    static bool isSynchronised(long maxError);

Q_SIGNALS:
    void synchronisedChanged();
    void activeChanged();

private:
    void look();

    MaxError m_maxError;
    QTimer m_timer;
    bool m_synchronised = false;
    bool m_keepsTime = false;
};
