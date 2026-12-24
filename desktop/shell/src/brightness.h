// The screen's brightness for Control Centre, from its backlight in sysfs
// (/sys/class/backlight). Screens without one, such as HDMI monitors, have
// none, and Control Centre shows no brightness. It is set through
// systemd-logind's Session.SetBrightness, which lets the person at the
// screen change it without root. The kernel tells of every change by waking
// poll() on actual_brightness: nothing is polled.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class QFileSystemWatcher;
class QSocketNotifier;

class Brightness : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The screen has a backlight to set.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // From 0, the lowest it goes (never off), to 1, the brightest.
    Q_PROPERTY(double brightness READ brightness NOTIFY changed)

public:
    explicit Brightness(QObject *parent = nullptr);
    ~Brightness() override;

    bool available() const { return !m_name.isEmpty(); }
    double brightness() const { return m_value; }

    // Asks logind for this brightness, from 0 to 1. Shown at once; back to
    // the backlight's own value if logind refuses. One call at a time: the
    // last asked for goes when the one before is answered.
    Q_INVOKABLE void setBrightness(double brightness);
    // Looks for the backlight again (Control Centre does as it opens): a
    // screen with one may have come or gone.
    Q_INVOKABLE void rescan();

    // The backlight to use in a class directory: firmware before platform
    // before raw, as systemd-backlight prefers, then by name. One whose
    // maximum is not above 0, or whose files cannot be read, does not
    // count. Empty if there is none.
    static QString pick(const QString &classDir);
    // From 0..1 to the backlight's own scale and back: 0 is 5% of the
    // maximum (at least 1), so the screen never goes off.
    static int toRaw(double value, int max);
    static double fromRaw(int raw, int max);

    // How many times it has called logind (for the tests).
    int calls() const { return m_calls; }

Q_SIGNALS:
    void changed();

private:
    void stopWatching();
    void read();
    void send(int raw);
    // logind has answered the last call: empty if it did as asked.
    void finish(const QString &error);

    QString m_root;
    QString m_name;
    int m_max = 0;
    double m_value = 0;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QFileSystemWatcher *m_files = nullptr;
    bool m_inFlight = false;
    int m_pending = -1;
    int m_calls = 0;
};
