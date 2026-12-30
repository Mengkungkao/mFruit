#include "testbus.h"
#include "listening.h"

#include <QDeadlineTimer>
#include <QFile>
#include <QThread>

using namespace Qt::StringLiterals;

namespace {
// Anyone may use it, and own any name.
const char *busConfig = R"(<!DOCTYPE busconfig PUBLIC "-//freedesktop//DTD D-BUS Bus Configuration 1.0//EN"
 "http://www.freedesktop.org/standards/dbus/1.0/busconfig.dtd">
<busconfig>
  <listen>unix:path=%1</listen>
  <auth>EXTERNAL</auth>
  <policy context="default">
    <allow user="*"/>
    <allow own="*"/>
    <allow send_destination="*" eavesdrop="true"/>
    <allow eavesdrop="true"/>
  </policy>
</busconfig>
)";
} // namespace

TestBus::TestBus(Kind kind)
    : m_kind(kind)
{
}

TestBus::~TestBus()
{
    m_daemon.terminate();
    if (!m_daemon.waitForFinished(3000)) {
        m_daemon.kill();
        m_daemon.waitForFinished(1000);
    }
}

void TestBus::isolate()
{
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-processing-test-bus");
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-processing-test-bus");
    qputenv("GSETTINGS_BACKEND", "memory");
}

bool TestBus::start()
{
    const QString socket = m_dir.filePath(u"bus"_s);
    QFile config(m_dir.filePath(u"bus.conf"_s));
    if (!m_dir.isValid() || !config.open(QIODevice::WriteOnly)) {
        m_why = u"no temporary folder"_s;
        return false;
    }
    config.write(QString::fromLatin1(busConfig).arg(socket).toUtf8());
    config.close();
    m_daemon.setStandardErrorFile(m_dir.filePath(u"log"_s));
    m_daemon.start(u"dbus-daemon"_s,
                   {u"--nofork"_s, u"--nopidfile"_s, u"--config-file="_s + config.fileName()});
    const QDeadlineTimer deadline(20000);
    while (!listening(socket)) {
        if (deadline.hasExpired() || (m_daemon.state() == QProcess::NotRunning)) {
            m_why = u"dbus-daemon did not start"_s;
            return false;
        }
        QThread::msleep(10);
        m_daemon.waitForFinished(0);
    }
    m_address = u"unix:path="_s + socket;
    qputenv(m_kind == System ? "DBUS_SYSTEM_BUS_ADDRESS" : "DBUS_SESSION_BUS_ADDRESS", m_address.toUtf8());
    return true;
}
