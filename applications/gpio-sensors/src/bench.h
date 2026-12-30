// What the window works with: the pins of the header and the I2C bus, driven
// through the helper, and the programs for Thonny.
//
// The window's life is the pins' life: deleted, it stops the helper, which
// switches off what was on.
#pragma once

#include "board.h"
#include "desktoplook.h"
#include "helper.h"
#include "i2c.h"
#include "pinlist.h"
#include "programs.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QtQmlIntegration>

class Bench : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("main() makes the one there is")

    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    // Why it Failed, for the person to tell someone.
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    Q_PROPERTY(PinList *pins READ pins CONSTANT)
    Q_PROPERTY(I2c *i2c READ i2c CONSTANT)
    // The pin that is shown, by its number on the header; 0 for none.
    Q_PROPERTY(int selected READ selected WRITE setSelected NOTIFY selectedChanged)
    // All about it (PinList::pin).
    Q_PROPERTY(QVariantMap pin READ pin NOTIFY pinChanged)
    // Those that nothing has: {gpio, name, number}.
    Q_PROPERTY(QVariantList freePins READ freePins NOTIFY freePinsChanged)
    // The pins are looked at, while someone sees them.
    Q_PROPERTY(bool watching READ watching WRITE setWatching NOTIFY watchingChanged)
    // What just went wrong, in a sentence; or "".
    Q_PROPERTY(QString notice READ notice NOTIFY noticeChanged)

    // How the desktop looks (DesktopLook), for the theme; "" when GNOME's
    // settings are not there.
    Q_PROPERTY(bool dark READ dark NOTIFY lookChanged)
    Q_PROPERTY(QString accent READ accent NOTIFY lookChanged)

public:
    enum State {
        Starting,
        Ready,
        // mFruit OS does not know this board's header.
        NoBoard,
        // Something it needs does not work: see problem.
        Failed,
    };
    Q_ENUM(State)

    // Takes the helper.
    explicit Bench(Helper *helper, QObject *parent = nullptr);
    ~Bench() override;

    State state() const { return m_state; }
    QVariantList freePins() const { return m_freePins; }
    QString problem() const { return m_problem; }
    PinList *pins() { return &m_pins; }
    I2c *i2c() { return &m_i2c; }
    int selected() const { return m_selected; }
    void setSelected(int number);
    QVariantMap pin() const { return m_pins.pin(m_selected); }
    bool watching() const { return m_watching; }
    void setWatching(bool watching);
    QString notice() const { return m_notice; }
    bool dark() const { return m_look.dark(); }
    QString accent() const { return m_look.accent(); }

    // The pins, by their GPIO number.
    Q_INVOKABLE void output(int gpio, bool on);
    Q_INVOKABLE void blink(int gpio, double onTime, double offTime);
    // For a slider: it may be called more often than the helper can follow.
    Q_INVOKABLE void pwm(int gpio, double value);
    // pull is up, down or none.
    Q_INVOKABLE void input(int gpio, const QString &pull);
    Q_INVOKABLE void release(int gpio);

    // Saves the program and opens it in Thonny, after letting go of what the
    // program needs.
    Q_INVOKABLE void openPinProgram(int gpio);
    Q_INVOKABLE void openI2cProgram();
    Q_INVOKABLE void copy(const QString &text);
    Q_INVOKABLE void openSettings();
    // The window is looked at again: something may have been turned on.
    Q_INVOKABLE void refresh();

Q_SIGNALS:
    void stateChanged();
    void selectedChanged();
    void pinChanged();
    void watchingChanged();
    void noticeChanged();
    void freePinsChanged();
    void lookChanged();
    // The helper could not have this pin.
    void refused(int gpio);

private:
    void boardAnswered();
    void hear(const QJsonObject &event);
    void helperEnded(const QString &why);
    void helperReady();
    void setState(State state, const QString &problem = {});
    void setNotice(const QString &notice);
    void watch();
    void findFreePins();
    void order(int gpio, const QJsonObject &line);
    void open(const QString &file, const QString &program);
    void launch(const QString &id, const QStringList &uris, const QString &name);

    Helper *m_helper;
    Board m_board;
    PinList m_pins;
    I2c m_i2c;
    DesktopLook m_look;
    State m_state = Starting;
    QString m_problem;
    QString m_notice;
    int m_selected = 0;
    bool m_watching = false;
    bool m_started = false;
    // Pins that a helper that crashed left on, until the next one let go of
    // them.
    QList<int> m_leftOn;
    // When it crashed, in milliseconds of m_clock.
    QList<qint64> m_crashes;
    QElapsedTimer m_clock;
    // PWM: what was not answered yet, and what came meanwhile.
    QSet<int> m_pwmSent;
    QHash<int, double> m_pwmNext;
    // The pin whose program opens once it is free; -1 for none.
    int m_opening = -1;
    QVariantList m_freePins;
};
