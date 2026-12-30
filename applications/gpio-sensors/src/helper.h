// The helper that has the pins (helper/helper.py), as a process of this
// program's. They talk in lines of JSON; the README lists them.
//
// It lets go of the pins, which switches them off, and ends when its standard
// input closes: so it does when this program ends, for any reason.
#pragma once

#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <QStringList>

class Helper : public QObject
{
    Q_OBJECT

public:
    // How it is started; the tests have their own.
    static QStringList command;

    using QObject::QObject;
    // Stops it.
    ~Helper() override;

    virtual void start();
    // Waits for it to let go of the pins.
    void stop();
    // Tells it one line. Nobody hears it when it does not run.
    virtual void tell(const QJsonObject &line);

    qint64 processId() const { return m_process ? m_process->processId() : 0; }
    int exitCode() const { return m_exitCode; }

Q_SIGNALS:
    void said(const QJsonObject &event);
    // It ended, or did not start, and nobody asked it to.
    void ended(const QString &why);

private:
    void read();

    QProcess *m_process = nullptr;
    int m_exitCode = -1;
};
