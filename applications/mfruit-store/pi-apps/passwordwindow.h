// The window that asks for the password of an administrator, for sudo, when an
// app of Pi-Apps is installed or removed. It keeps nothing: what was typed
// goes out with answered(), once.
#pragma once

#include <QObject>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

class PasswordWindow : public QObject
{
    Q_OBJECT

public:
    // again: the last one was wrong.
    PasswordWindow(const QString &app, bool installing, bool again, QObject *parent = nullptr);

    // Null when it could not be made.
    QQuickWindow *window() const { return m_window; }

Q_SIGNALS:
    void answered(const QString &password);
    // Cancel, Escape, or closed.
    void cancelled();

private:
    QQmlApplicationEngine m_engine;
    QQuickWindow *m_window = nullptr;
};
