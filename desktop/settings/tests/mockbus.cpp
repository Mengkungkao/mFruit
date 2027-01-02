#include "mockbus.h"
#include "listening.h"
#include "passcodesettings.h"
#include "wifilogic.h"

#include <QDBusArgument>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusVariant>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QStandardPaths>
#include <QThread>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
const QString nm = u"org.freedesktop.NetworkManager"_s;
const QString nmMain = u"/org/freedesktop"_s;
const QString managerPath = u"/org/freedesktop/NetworkManager"_s;
const QString system1 = u"org.mfruitos.System1"_s;
const QString system1Path = u"/org/mfruitos/System1"_s;
const QString mockInterface = u"org.freedesktop.DBus.Mock"_s;
const QString testInterface = u"org.mfruitos.System1.Test"_s;
const QString polkit = u"org.freedesktop.PolicyKit1"_s;
const QString polkitPath = u"/org/freedesktop/PolicyKit1/Authority"_s;
const QString polkitInterface = u"org.freedesktop.PolicyKit1.Authority"_s;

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

QString text(const QVariant &value)
{
    if (value.metaType() == QMetaType::fromType<QByteArray>())
        return QString::fromUtf8(value.toByteArray());
    if (value.metaType() == QMetaType::fromType<bool>())
        return value.toBool() ? u"true"_s : u"false"_s;
    if (value.metaType() == QMetaType::fromType<QDBusArgument>())
        return value.value<QDBusArgument>().currentSignature();
    return value.toString();
}

// Settings as "setting.key=value" lines, sorted.
QStringList lines(const NMSettings &settings)
{
    QStringList lines;
    for (auto setting = settings.cbegin(); setting != settings.cend(); ++setting) {
        for (auto it = setting->cbegin(); it != setting->cend(); ++it)
            lines << setting.key() + u'.' + it.key() + u'=' + text(it.value());
    }
    lines.sort();
    return lines;
}
} // namespace

MockBus::MockBus(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<NMSettings>();
}

MockBus::~MockBus()
{
    for (QProcess *process : std::as_const(m_processes)) {
        process->terminate();
        if (!process->waitForFinished(3000))
            process->kill();
        process->waitForFinished(1000);
    }
    QDBusConnection::disconnectFromBus(u"mockbus"_s);
}

bool MockBus::available()
{
    if (QStandardPaths::findExecutable(u"dbus-daemon"_s).isEmpty())
        return false;
    QProcess python;
    python.start(u"python3"_s, {u"-c"_s, u"import dbusmock"_s});
    return python.waitForFinished(20000) && python.exitStatus() == QProcess::NormalExit && python.exitCode() == 0;
}

void MockBus::isolate()
{
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-settings-test-bus");
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-settings-test-bus");
}

QProcess *MockBus::spawn(const QStringList &arguments, const QString &log)
{
    auto *process = new QProcess(this);
    process->setProgram(arguments.first());
    process->setArguments(arguments.mid(1));
    process->setStandardOutputFile(m_dir.filePath(log));
    process->setStandardErrorFile(m_dir.filePath(log), QIODevice::Append);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(u"DBUS_SYSTEM_BUS_ADDRESS"_s, m_address);
    process->setProcessEnvironment(env);
    process->start();
    m_processes.append(process);
    return process;
}

bool MockBus::waitForName(const QString &name)
{
    const QDeadlineTimer deadline(20000);
    while (!deadline.hasExpired()) {
        if (bus().interface() && bus().interface()->isServiceRegistered(name))
            return true;
        QThread::msleep(50);
    }
    return false;
}

bool MockBus::start()
{
    if (!m_dir.isValid()) {
        m_why = u"no temporary folder"_s;
        return false;
    }
    QDir(m_dir.path()).mkdir(u"passcodes"_s);
    PasscodeSettings::folder = m_dir.filePath(u"passcodes"_s);
    qputenv("MFRUIT_TEST_PASSCODES", PasscodeSettings::folder.toLocal8Bit());
    const QString socket = m_dir.filePath(u"bus"_s);
    QFile config(m_dir.filePath(u"bus.conf"_s));
    if (!config.open(QIODevice::WriteOnly)) {
        m_why = config.errorString();
        return false;
    }
    config.write(QString::fromLatin1(busConfig).arg(socket).toUtf8());
    config.close();
    spawn({u"dbus-daemon"_s, u"--nofork"_s, u"--nopidfile"_s, u"--config-file="_s + config.fileName()},
          u"dbus-daemon.log"_s);
    if (!waitForListening(socket)) {
        m_why = u"dbus-daemon did not start"_s;
        return false;
    }
    m_address = u"unix:path="_s + socket;
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", m_address.toUtf8());
    // libdbus reads both addresses once, when either bus is first used.
    qputenv("DBUS_SESSION_BUS_ADDRESS", m_address.toUtf8());
    if (!QDBusConnection::connectToBus(m_address, u"mockbus"_s).isConnected()) {
        m_why = u"cannot connect to the bus"_s;
        return false;
    }
    spawn({u"python3"_s, u"-m"_s, u"dbusmock"_s, u"--system"_s, u"--template"_s, u"networkmanager"_s},
          u"networkmanager.log"_s);
    spawn({u"python3"_s, u"-m"_s, u"dbusmock"_s, u"--system"_s, polkit, polkitPath, polkitInterface},
          u"polkit.log"_s);
    startSystem();
    if (!waitForName(nm) || !waitForName(polkit) || !waitForName(system1)) {
        m_why = u"the stand-ins did not start"_s;
        return false;
    }
    // The program's system bus must be this one. Had something used the
    // system bus before start(), it would be the computer's own.
    const QString owner = bus().interface()->serviceOwner(system1).value();
    if (QDBusConnection::systemBus().interface()->serviceOwner(system1).value() != owner) {
        m_why = u"the system bus was in use before the stand-ins started"_s;
        return false;
    }
    resetSystem(u"GB"_s);
    polkitSays(u"yes"_s);
    return true;
}

QDBusConnection MockBus::bus() const
{
    return QDBusConnection(u"mockbus"_s);
}

QVariant MockBus::mock(const QString &path, const QString &method, const QVariantList &arguments) const
{
    const QString service = path.startsWith(system1Path) ? system1 : path == polkitPath ? polkit : nm;
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, mockInterface, method);
    message.setArguments(arguments);
    const QDBusMessage reply = bus().call(message, QDBus::Block, 20000);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        qWarning("mock %s %s: %s", qPrintable(path), qPrintable(method), qPrintable(reply.errorMessage()));
        return {};
    }
    return reply.arguments().value(0);
}

void MockBus::reset()
{
    mock(nmMain, u"Reset"_s);
    m_device.clear();
    polkitSays(u"yes"_s);
}

void MockBus::polkitSays(const QString &answer)
{
    const QHash<QString, QString> answers{
        {u"yes"_s, u"(True, False, {})"_s},
        {u"no"_s, u"(False, False, {})"_s},
        {u"challenge"_s, u"(False, True, {})"_s},
        {u"cancelled"_s, u"(False, False, {'polkit.dismissed': 'true'})"_s},
    };
    mock(polkitPath, u"ClearCalls"_s);
    mock(polkitPath, u"AddMethod"_s,
         {polkitInterface, u"CheckAuthorization"_s, u"(sa{sv})sa{ss}us"_s, u"(bba{ss})"_s,
          answers.contains(answer)
              ? u"a, c, d = %1\nret = (a, c, dbus.Dictionary(d, signature='ss'))"_s.arg(answers.value(answer))
              : u"raise dbus.exceptions.DBusException('no polkit', "
                "name='org.freedesktop.DBus.Error.ServiceUnknown')"_s});
}

QStringList MockBus::polkitAsked() const
{
    QStringList out;
    for (const QVariant &call : calls(polkitPath, u"CheckAuthorization"_s)) {
        const QVariantList arguments = call.toList();
        QString kind;
        QVariantMap details;
        const QDBusArgument subject = arguments.value(0).value<QDBusArgument>();
        subject.beginStructure();
        subject >> kind >> details;
        subject.endStructure();
        out << u"%1 %2 %3"_s.arg(arguments.value(1).toString(), arguments.value(3).toString(),
                                 details.value(u"name"_s).toString());
    }
    return out;
}

QString MockBus::addWifiDevice(bool activated)
{
    m_device = mock(nmMain, u"AddWiFiDevice"_s, {u"mock_wlan0"_s, u"wlan0"_s, uint(activated ? 100 : 30)}).toString();
    // NetworkManager's devices have it; the stand-in's do not.
    mock(m_device, u"AddProperty"_s,
         {u"org.freedesktop.NetworkManager.Device.Wireless"_s, u"ActiveAccessPoint"_s,
          QVariant::fromValue(QDBusVariant(QVariant::fromValue(QDBusObjectPath(u"/"_s))))});
    return m_device;
}

QString MockBus::addAccessPoint(const QString &name, const QString &ssid, int strength, uint security)
{
    const uint hash = uint(qHash(name)) & 0xffffff;
    const QString address = QString::asprintf("00:23:F8:%02X:%02X:%02X", (hash >> 16) & 0xff, (hash >> 8) & 0xff,
                                              hash & 0xff);
    return mock(nmMain, u"AddAccessPoint"_s,
                {m_device, name, ssid, address, uint(2), uint(2437), uint(5400),
                 QVariant::fromValue(uchar(strength)), security})
        .toString();
}

void MockBus::removeAccessPoint(const QString &path)
{
    mock(nmMain, u"RemoveAccessPoint"_s, {m_device, path});
}

QString MockBus::addConnection(const QString &name, const QString &ssid)
{
    const QString connection = mock(nmMain, u"AddWiFiConnection"_s, {m_device, name, ssid, u"wpa-psk"_s}).toString();
    // As NetworkManager does it: the settings given take the place of all
    // the old ones. The stand-in's own adds them to the old ones, and joins
    // the network when autoconnect is on.
    mock(connection, u"AddMethod"_s,
         {u"org.freedesktop.NetworkManager.Settings.Connection"_s, u"Update"_s, u"a{sa{sv}}"_s, QString(),
          u"self.settings = {name: dict(values) for name, values in args[0].items()}\n"
          "self.EmitSignal('org.freedesktop.NetworkManager.Settings.Connection', 'Updated', '', [])"_s});
    return connection;
}

void MockBus::python(const QString &path, const QString &code)
{
    const QString interface = u"org.mfruitos.Test"_s;
    mock(path, u"AddMethod"_s, {interface, u"Run"_s, QString(), QString(), code});
    const QDBusMessage reply = bus().call(QDBusMessage::createMethodCall(nm, path, interface, u"Run"_s));
    if (reply.type() != QDBusMessage::ReplyMessage)
        qWarning("mock %s: %s", qPrintable(path), qPrintable(reply.errorMessage()));
}

void MockBus::setAutoconnect(const QString &connection, bool on)
{
    python(connection,
           u"self.settings['connection']['autoconnect'] = %1\n"
           "self.EmitSignal('org.freedesktop.NetworkManager.Settings.Connection', 'Updated', '', [])"_s
               .arg(on ? u"True"_s : u"False"_s));
}

void MockBus::refuseUpdates(const QString &connection)
{
    mock(connection, u"AddMethod"_s,
         {u"org.freedesktop.NetworkManager.Settings.Connection"_s, u"Update"_s, u"a{sa{sv}}"_s, QString(),
          u"raise dbus.exceptions.DBusException('The disk is full', "
          "name='org.freedesktop.NetworkManager.Settings.Connection.Failed')"_s});
}

void MockBus::setAddresses(const QString &address, const QString &router, const QStringList &dns)
{
    python(nmMain,
           u"path = '/org/freedesktop/NetworkManager/IP4Config/1'\n"
           "interface = 'org.freedesktop.NetworkManager.IP4Config'\n"
           "maps = lambda items: dbus.Array([dbus.Dictionary(i, signature='sv') for i in items], "
           "signature='a{sv}', variant_level=1)\n"
           "properties = {\n"
           "    'AddressData': maps([{'address': a, 'prefix': dbus.UInt32(24)} for a in '%2'.split()]),\n"
           "    'Gateway': dbus.String('%3', variant_level=1),\n"
           "    'NameserverData': maps([{'address': a} for a in '%4'.split()]),\n"
           "}\n"
           "if path in objects:\n"
           "    objects[path].UpdateProperties(interface, properties)\n"
           "else:\n"
           "    self.AddObject(path, interface, properties, [])\n"
           "    device = objects['%1']\n"
           "    config = {'Ip4Config': dbus.ObjectPath(path, variant_level=1)}\n"
           "    interface = 'org.freedesktop.NetworkManager.Device'\n"
           "    device.AddProperties(interface, config)\n"
           "    device.EmitSignal('org.freedesktop.DBus.Properties', 'PropertiesChanged', 'sa{sv}as', "
           "[interface, config, []])"_s
               .arg(m_device, address, router, dns.join(u' ')));
}

QString MockBus::activate(const QString &connection, const QString &accessPoint)
{
    const QString active = mock(nmMain, u"AddActiveConnection"_s,
                                {QStringList{m_device}, connection, accessPoint, u"Active1"_s, uint(2)})
                               .toString();
    mock(nmMain, u"SetProperty"_s,
         {m_device, u"org.freedesktop.NetworkManager.Device.Wireless"_s, u"ActiveAccessPoint"_s,
          QVariant::fromValue(QDBusVariant(QVariant::fromValue(QDBusObjectPath(accessPoint))))});
    return active;
}

void MockBus::deviceState(uint state, uint reason)
{
    mock(nmMain, u"SetProperty"_s,
         {m_device, u"org.freedesktop.NetworkManager.Device"_s, u"State"_s,
          QVariant::fromValue(QDBusVariant(state))});
    mock(m_device, u"EmitSignal"_s,
         {u"org.freedesktop.NetworkManager.Device"_s, u"StateChanged"_s, u"uuu"_s,
          QVariantList{QVariant::fromValue(QDBusVariant(state)), QVariant::fromValue(QDBusVariant(uint(50))),
                       QVariant::fromValue(QDBusVariant(reason))}});
}

void MockBus::setManagerProperty(const QString &name, const QVariant &value)
{
    mock(nmMain, u"SetProperty"_s,
         {managerPath, u"org.freedesktop.NetworkManager"_s, name, QVariant::fromValue(QDBusVariant(value))});
}

void MockBus::failJoins(uint reason)
{
    mock(managerPath, u"AddMethod"_s,
         {u"org.freedesktop.NetworkManager"_s, u"AddAndActivateConnection"_s, u"a{sa{sv}}oo"_s, u"oo"_s,
          u"main = objects['/org/freedesktop']\n"
          "ssid = ''.join(chr(b) for b in args[0]['802-11-wireless']['ssid'])\n"
          "conn = dbus.ObjectPath(main.AddWiFiConnection(args[1], 'Failed', ssid, ''))\n"
          "device = objects[args[1]]\n"
          "device.Set('org.freedesktop.NetworkManager.Device', 'State', dbus.UInt32(120))\n"
          "device.EmitSignal('org.freedesktop.NetworkManager.Device', 'StateChanged', 'uuu', "
          "[dbus.UInt32(120), dbus.UInt32(50), dbus.UInt32(%1)])\n"
          "ret = (conn, dbus.ObjectPath('/'))"_s.arg(reason)});
}

void MockBus::refuseJoins()
{
    mock(managerPath, u"AddMethod"_s,
         {u"org.freedesktop.NetworkManager"_s, u"AddAndActivateConnection"_s, u"a{sa{sv}}oo"_s, u"oo"_s,
          u"raise dbus.exceptions.DBusException('Insufficient privileges', "
          "name='org.freedesktop.NetworkManager.PermissionDenied')"_s});
}

QVariantList MockBus::calls(const QString &path, const QString &method) const
{
    QVariantList out;
    const QVariant value = mock(path, u"GetMethodCalls"_s, {method});
    if (!value.canConvert<QDBusArgument>())
        return out;
    const QDBusArgument argument = value.value<QDBusArgument>();
    argument.beginArray();
    while (!argument.atEnd()) {
        qulonglong time = 0;
        QVariantList arguments;
        argument.beginStructure();
        argument >> time >> arguments;
        argument.endStructure();
        out.append(QVariant(arguments));
    }
    argument.endArray();
    return out;
}

QStringList MockBus::lastAddedSettings() const
{
    const QVariantList all = calls(managerPath, u"AddAndActivateConnection"_s);
    if (all.isEmpty())
        return {};
    NMSettings settings;
    all.last().toList().value(0).value<QDBusArgument>() >> settings;
    return lines(settings);
}

QStringList MockBus::settingsOf(const QString &connection) const
{
    const QDBusMessage reply = bus().call(QDBusMessage::createMethodCall(
        nm, connection, u"org.freedesktop.NetworkManager.Settings.Connection"_s, u"GetSettings"_s));
    if (reply.type() != QDBusMessage::ReplyMessage)
        return {reply.errorMessage()};
    NMSettings settings;
    reply.arguments().value(0).value<QDBusArgument>() >> settings;
    return lines(settings);
}

QStringList MockBus::connections() const
{
    const QDBusMessage reply = bus().call(QDBusMessage::createMethodCall(
        nm, u"/org/freedesktop/NetworkManager/Settings"_s, u"org.freedesktop.NetworkManager.Settings"_s,
        u"ListConnections"_s));
    QList<QDBusObjectPath> list;
    reply.arguments().value(0).value<QDBusArgument>() >> list;
    QStringList out;
    for (const QDBusObjectPath &p : std::as_const(list))
        out << p.path();
    return out;
}

bool MockBus::wirelessEnabled() const
{
    QDBusMessage message = QDBusMessage::createMethodCall(nm, managerPath, u"org.freedesktop.DBus.Properties"_s,
                                                          u"Get"_s);
    message << u"org.freedesktop.NetworkManager"_s << u"WirelessEnabled"_s;
    const QDBusMessage reply = bus().call(message);
    return reply.arguments().value(0).value<QDBusVariant>().variant().toBool();
}

void MockBus::resetSystem(const QString &wifiCountry, bool denySet)
{
    configureSystem({{u"wifiCountry"_s, wifiCountry}}, denySet);
}

void MockBus::startSystem()
{
    m_system = spawn({u"python3"_s, u"-m"_s, u"dbusmock"_s, u"--system"_s, system1, system1Path,
                      u"org.mfruitos.System1.Settings"_s},
                     u"system1.log"_s);
}

void MockBus::removeSystem()
{
    m_processes.removeAll(m_system);
    m_system->terminate();
    m_system->waitForFinished(5000);
    delete m_system;
    m_system = nullptr;
    const QDeadlineTimer deadline(5000);
    while (bus().interface()->isServiceRegistered(system1) && !deadline.hasExpired())
        QThread::msleep(10);
}

void MockBus::configureSystem(const QVariantMap &values, bool denySet)
{
    if (!m_system) {
        startSystem();
        if (!waitForName(system1))
            qWarning("the stand-in for mfruitos-system did not start again");
    }
    // The values are kept on the stand-in object itself: its own
    // Properties.Get would call the GetAll made here.
    const QString settings = u"org.mfruitos.System1.Settings"_s;
    const QString deny = u"if self.cancel:\n"
                         "    raise dbus.exceptions.DBusException('put away', name='org.mfruitos.System1.Error.Cancelled')\n"
                         "if self.deny:\n"
                         "    raise dbus.exceptions.DBusException('no', name='org.freedesktop.DBus.Error.AccessDenied')\n"_s;
    mock(system1Path, u"Reset"_s);
    // Reset leaves the calls counted.
    mock(system1Path, u"ClearCalls"_s);
    mock(system1Path, u"AddMethod"_s,
         {testInterface, u"Configure"_s, u"a{sv}b"_s, QString(),
          u"self.values = dict(args[0])\nself.started = dict(args[0])\nself.deny = bool(args[1])\n"
           "self.refuse = False\nself.cancel = False\nself.throttled = 0\nself.apt = ''\n"
           "self.waiting = (lambda me: lambda: dbus.Array(sorted(\n"
           "    n for n in ('hostname', 'i2c', 'spi', 'serial', 'camera') if me.values.get(n) != me.started.get(n)),\n"
           "    signature='s'))(self)"_s});
    mock(system1Path, u"AddMethod"_s,
         {testInterface, u"RefuseRestart"_s, QString(), QString(), u"self.refuse = True"_s});
    mock(system1Path, u"AddMethod"_s,
         {testInterface, u"CancelPrompts"_s, QString(), QString(), u"self.cancel = True"_s});
    mock(system1Path, u"AddMethod"_s,
         {testInterface, u"SetThrottled"_s, u"i"_s, QString(), u"self.throttled = int(args[0])"_s});
    mock(system1Path, u"AddMethod"_s,
         {testInterface, u"FailClearing"_s, u"s"_s, QString(), u"self.apt = str(args[0])"_s});
    mock(system1Path, u"AddMethod"_s,
         {u"org.mfruitos.System1.Storage"_s, u"ClearPackages"_s, QString(), QString(),
          deny
              + u"if self.apt:\n"
                "    raise dbus.exceptions.DBusException(self.apt, name='org.freedesktop.DBus.Error.Failed')"_s});
    // Its Power interface: what waits for a restart, restarting, and what the
    // firmware says.
    mock(system1Path, u"AddMethod"_s,
         {u"org.mfruitos.System1.Power"_s, u"GetThrottled"_s, QString(), u"u"_s,
          u"if self.throttled < 0:\n"
           "    raise dbus.exceptions.DBusException('vcgencmd is not installed', "
           "name='org.freedesktop.DBus.Error.Failed')\n"
           "ret = dbus.UInt32(self.throttled)"_s});
    mock(system1Path, u"AddMethod"_s,
         {u"org.freedesktop.DBus.Properties"_s, u"Get"_s, u"ss"_s, u"v"_s, u"ret = self.waiting()"_s});
    mock(system1Path, u"AddMethod"_s,
         {u"org.mfruitos.System1.Power"_s, u"Reboot"_s, QString(), QString(),
          u"if self.cancel:\n"
           "    raise dbus.exceptions.DBusException('put away', name='org.mfruitos.System1.Error.Cancelled')\n"
           "if self.refuse:\n"
           "    raise dbus.exceptions.DBusException('Operation inhibited by \"Backup\"', "
           "name='org.freedesktop.DBus.Error.Failed')"_s});
    mock(system1Path, u"AddMethod"_s,
         {settings, u"GetAll"_s, QString(), u"a{sv}a{ss}"_s,
          u"ret = (dbus.Dictionary(self.values, signature='sv'), dbus.Dictionary({}, signature='ss'))"_s});
    mock(system1Path, u"AddMethod"_s, {settings, u"Get"_s, u"s"_s, u"v"_s, u"ret = self.values[args[0]]"_s});
    mock(system1Path, u"AddMethod"_s,
         {settings, u"Set"_s, u"sv"_s, u"b"_s,
          deny
              + u"self.values[args[0]] = args[1]\n"
                "self.EmitSignal('org.mfruitos.System1.Settings', 'Changed', 'a{sv}', "
                "[dbus.Dictionary({args[0]: args[1]}, signature='sv')])\n"
                "self.EmitSignal('org.freedesktop.DBus.Properties', 'PropertiesChanged', 'sa{sv}as', "
                "['org.mfruitos.System1.Power', "
                "dbus.Dictionary({'RestartNeeded': self.waiting()}, signature='sv'), "
                "dbus.Array([], signature='s')])\n"
                "ret = args[0] in self.waiting()"_s});
    const QString passcodes = u"org.mfruitos.System1.Passcode"_s;
    const QString file = u"import os\npath = os.path.join(os.environ['MFRUIT_TEST_PASSCODES'], str(os.getuid()))\n"_s;
    // The password is "apple".
    const QString proof = u"def prove(password):\n"
                           "    if password != 'apple':\n"
                           "        raise dbus.exceptions.DBusException('that is not the password', "
                           "name='org.freedesktop.DBus.Error.AccessDenied')\n"
                           "prove("_s;
    mock(system1Path, u"AddMethod"_s, {passcodes, u"Confirm"_s, QString(), QString(), deny + u"pass"_s});
    // As mfruitos-system: a file beside it says that only the password does.
    mock(system1Path, u"AddMethod"_s,
         {passcodes, u"Check"_s, u"s"_s, u"s"_s,
          file + u"ret = ('password' if os.path.exists(path + '.password') or not os.path.exists(path) else\n"
                  "       'right' if open(path).read() == args[0] else 'wrong')"_s});
    mock(system1Path, u"AddMethod"_s,
         {passcodes, u"Set"_s, u"ss"_s, QString(),
          deny + proof + u"args[1])\n"_s + file + u"open(path, 'w').write(args[0])\nopen(path + '.keyring', 'w')"_s});
    mock(system1Path, u"AddMethod"_s,
         {passcodes, u"Remove"_s, u"s"_s, QString(),
          deny + proof + u"args[0])\n"_s + file
              + u"for name in (path, path + '.keyring'):\n    if os.path.exists(name):\n        os.unlink(name)"_s});
    mock(system1Path, u"AddMethod"_s, {settings, u"SetTime"_s, u"x"_s, QString(), deny + u"pass"_s});
    QDBusMessage configure = QDBusMessage::createMethodCall(system1, system1Path, testInterface, u"Configure"_s);
    configure << values << denySet;
    const QDBusMessage reply = bus().call(configure);
    if (reply.type() != QDBusMessage::ReplyMessage)
        qWarning("mock Configure: %s", qPrintable(reply.errorMessage()));
}

void MockBus::setPasscode(const QString &passcode)
{
    QFile file(PasscodeSettings::folder + u'/' + QString::number(getuid()));
    if (passcode.isEmpty())
        file.remove();
    else if (file.open(QIODevice::WriteOnly))
        file.write(passcode.toUtf8());
    // Not left from the test before.
    setPasscodeOpensSaved(false);
}

void MockBus::setPasscodeOpensSaved(bool opens)
{
    QFile file(PasscodeSettings::folder + u'/' + QString::number(getuid()) + u".keyring"_s);
    if (!opens)
        file.remove();
    else if (!file.open(QIODevice::WriteOnly))
        qWarning("no file for the saved passwords");
}

void MockBus::setPasscodeSpent(bool spent)
{
    QFile file(PasscodeSettings::folder + u'/' + QString::number(getuid()) + u".password"_s);
    if (!spent)
        file.remove();
    else if (!file.open(QIODevice::WriteOnly))
        qWarning("no file for the passcode");
}

void MockBus::setPasscodeWait(int left, int takes)
{
    QFile file(PasscodeSettings::folder + u'/' + QString::number(getuid()) + u".wait"_s);
    if (left <= 0) {
        file.remove();
        return;
    }
    QFile start(u"/proc/sys/kernel/random/boot_id"_s);
    timespec now = {};
    clock_gettime(CLOCK_BOOTTIME, &now);
    if (start.open(QIODevice::ReadOnly) && file.open(QIODevice::WriteOnly))
        file.write(start.readAll().trimmed() + ' ' + QByteArray::number(qint64(now.tv_sec) + left) + ' '
                   + QByteArray::number(takes) + '\n');
}

QString MockBus::passcode() const
{
    QFile file(PasscodeSettings::folder + u'/' + QString::number(getuid()));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

void MockBus::refuseRestart()
{
    bus().call(QDBusMessage::createMethodCall(system1, system1Path, testInterface, u"RefuseRestart"_s));
}

void MockBus::failClearing(const QString &details)
{
    QDBusMessage message = QDBusMessage::createMethodCall(system1, system1Path, testInterface, u"FailClearing"_s);
    bus().call(message << details);
}

void MockBus::cancelPrompts()
{
    bus().call(QDBusMessage::createMethodCall(system1, system1Path, testInterface, u"CancelPrompts"_s));
}

void MockBus::setThrottled(int flags)
{
    QDBusMessage message = QDBusMessage::createMethodCall(system1, system1Path, testInterface, u"SetThrottled"_s);
    message << flags;
    const QDBusMessage reply = bus().call(message);
    if (reply.type() != QDBusMessage::ReplyMessage)
        qWarning("mock SetThrottled: %s", qPrintable(reply.errorMessage()));
}

QVariantList MockBus::systemCalls(const QString &method) const
{
    return calls(system1Path, method);
}
