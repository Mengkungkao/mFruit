// The button of the HAT, where the kernel has one (the Whisplay HAT Plus:
// mfruitos-whisplay-drivers describes it, and mfruitos-system's udev rule
// marks it with MFRUITOS_BUTTON and lets whoever is at the screen read it).
// It is no key of the keyboard: the
// compositor leaves it alone, and the shell alone says what it does
// (Main.qml).
//
// It says pressed() as it goes down; then clicked() once it is let go of, or
// held() after three seconds, and nothing more. Whoever has done all there is
// to do at pressed() calls swallow(). Nothing is polled; only a button that is
// not there yet, as the session starts, is looked for for half a minute.
#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;
class QSocketNotifier;

class HatButton : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    // The one udev has marked, or with $MFRUIT_SHELL_BUTTON a file with the
    // same events.
    static HatButton *create(QQmlEngine *, QJSEngine *);
    // No path: whichever udev has marked.
    explicit HatButton(const QString &path, QObject *parent = nullptr);
    ~HatButton() override;

    bool available() const { return m_fd >= 0; }
    // No clicked() or held() for the press that is going on.
    Q_INVOKABLE void swallow();

    static constexpr int holdTime = 3000;
    static constexpr int lookAgain = 2000;
    static constexpr int looks = 15;

Q_SIGNALS:
    void pressed();
    void clicked();
    void held();

private:
    static QString marked();
    void open();
    void close();
    void read();
    void hold();

    QString m_path;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QTimer m_again;
    QTimer m_hold;
    int m_left = looks;
    // Down, and nothing said of it but pressed().
    bool m_down = false;
    qint64 m_since = 0; // milliseconds, the kernel's
};
