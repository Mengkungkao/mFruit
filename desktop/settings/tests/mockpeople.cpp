#include "mockpeople.h"

#include "passwordchange.h"
#include "person.h"
#include "users.h"

#include <QDBusArgument>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>

#include <algorithm>
#include <unistd.h>

using namespace Qt::StringLiterals;

// As List gives them.
struct PersonOnTheBus {
    uint uid = 0;
    QString login;
    QString name;
    bool administrator = false;
    bool loggedIn = false;
};
Q_DECLARE_METATYPE(PersonOnTheBus)

static QDBusArgument &operator<<(QDBusArgument &argument, const PersonOnTheBus &p)
{
    argument.beginStructure();
    argument << p.uid << p.login << p.name << p.administrator << p.loggedIn;
    argument.endStructure();
    return argument;
}

static const QDBusArgument &operator>>(const QDBusArgument &argument, PersonOnTheBus &p)
{
    argument.beginStructure();
    argument >> p.uid >> p.login >> p.name >> p.administrator >> p.loggedIn;
    argument.endStructure();
    return argument;
}

namespace {
const QString service = u"org.mfruitos.test.People"_s;
const QString accounts = u"org.freedesktop.Accounts"_s;

// As passwd and PAM ask, with the password in a file beside it.
const char *passwdScript = R"sh(#!/bin/sh
here=$(dirname "$0")
echo "Changing password for ann."
printf 'Current password: ' >&2; read -r old
if [ "$old" != "$(cat "$here/password")" ]; then
    echo 'passwd: Authentication token manipulation error' >&2
    echo 'passwd: password unchanged' >&2
    exit 10
fi
for try in 1 2 3; do
    printf 'New password: ' >&2; read -r new
    printf 'Retype new password: ' >&2; read -r again
    if [ "$new" = "$old" ]; then echo 'Password unchanged' >&2; continue; fi
    if [ "$new" = "$old"1 ]; then echo 'Bad: new password is too similar' >&2; continue; fi
    printf %s "$new" >"$here/password"
    echo 'passwd: password updated successfully' >&2
    exit 0
done
exit 10
)sh";
} // namespace

MockPeople::MockPeople(QObject *parent)
    : QDBusVirtualObject(parent)
    , m_bus(QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"), u"mock-people"_s))
{
}

QString MockPeople::introspect(const QString &) const
{
    return {};
}

bool MockPeople::start()
{
    qDBusRegisterMetaType<PersonOnTheBus>();
    qDBusRegisterMetaType<QList<PersonOnTheBus>>();
    QDir(m_folder.path()).mkdir(u"icons"_s);
    qputenv("MFRUIT_PERSON_PICTURES", m_folder.filePath(u"icons"_s).toLocal8Bit());
    QFile passwd(m_folder.filePath(u"passwd"_s));
    if (!passwd.open(QIODevice::WriteOnly) || passwd.write(passwdScript) < 0)
        return false;
    passwd.close();
    passwd.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    PasswordChange::program = passwd.fileName();
    Users::service = service;
    Person::ask = [this] { return Account::from(m_people.first().login, m_people.first().name); };
    reset();
    return m_bus.registerVirtualObject(u"/"_s, this, QDBusConnection::SubPath) && m_bus.registerService(service)
           && m_bus.registerService(accounts);
}

void MockPeople::reset()
{
    const uint me = getuid();
    m_people = {{me, u"ann"_s, u"Ann Lee"_s, true, true},
                {me + 1, u"bob"_s, u"Bob"_s, false, false},
                {me + 2, u"cleo"_s, u"Cleo"_s, true, true}};
    m_failures.clear();
    m_calls.clear();
    QFile::remove(m_folder.filePath(u"icons/ann"_s));
    QFile password(m_folder.filePath(u"password"_s));
    if (password.open(QIODevice::WriteOnly))
        password.write("apple pie");
}

QString MockPeople::password() const
{
    QFile file(m_folder.filePath(u"password"_s));
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QString MockPeople::picture()
{
    QImage image(900, 300, QImage::Format_RGB32);
    image.fill(Qt::blue);
    QPainter(&image).fillRect(300, 0, 300, 300, Qt::red);
    const QString file = m_folder.filePath(u"photo.jpg"_s);
    image.save(file, "jpg", 95);
    return u"file://"_s + file;
}

bool MockPeople::handleMessage(const QDBusMessage &message, const QDBusConnection &)
{
    if (message.interface() == u"org.mfruitos.System1.People"_s || message.interface().startsWith(accounts))
        return answer(message);
    return false;
}

bool MockPeople::answer(const QDBusMessage &message)
{
    const QString method = message.member();
    const QVariantList given = message.arguments();
    if (method == u"List"_s) {
        QList<PersonOnTheBus> list;
        for (const Somebody &p : std::as_const(m_people))
            list.append({p.uid, p.login, p.name, p.administrator, p.loggedIn});
        return m_bus.send(message.createReply(QVariant::fromValue(list)));
    }
    if (method == u"FindUserById"_s)
        return m_bus.send(message.createReply(QVariant::fromValue(
            QDBusObjectPath(u"/org/freedesktop/Accounts/User%1"_s.arg(given.at(0).toLongLong())))));

    QStringList words{method};
    for (const QVariant &value : given)
        words.append(method == u"SetIconFile"_s && !value.toString().isEmpty() ? u"a file"_s : value.toString());
    m_calls.append(words.join(u' '));
    if (m_failures.contains(method)) {
        const QString how = m_failures.value(method);
        const QString kind = how == u"Cancelled"_s      ? u"org.mfruitos.System1.Error.Cancelled"_s
                             : how == u"AccessDenied"_s ? u"org.freedesktop.DBus.Error.AccessDenied"_s
                                                        : u"org.freedesktop.DBus.Error.InvalidArgs"_s;
        return m_bus.send(message.createErrorReply(kind, how));
    }

    if (method == u"SetRealName"_s) {
        m_people.first().name = given.at(0).toString();
    } else if (method == u"SetIconFile"_s) {
        const QString icon = m_folder.filePath(u"icons/ann"_s);
        QFile::remove(icon);
        if (!given.at(0).toString().isEmpty() && !QFile::copy(given.at(0).toString(), icon))
            return m_bus.send(message.createErrorReply(u"org.freedesktop.Accounts.Error.Failed"_s, u"no file"_s));
    } else if (method == u"Add"_s) {
        const uint uid = m_people.last().uid + 1;
        m_people.append({uid, given.at(0).toString(), given.at(1).toString(), given.at(3).toBool(), false});
        return m_bus.send(message.createReply(uid));
    } else {
        const uint uid = given.at(0).toUInt();
        const auto person = std::find_if(m_people.begin(), m_people.end(),
                                         [uid](const Somebody &p) { return p.uid == uid; });
        if (person == m_people.end())
            return m_bus.send(message.createErrorReply(u"org.freedesktop.DBus.Error.InvalidArgs"_s,
                                                       u"there is no such person"_s));
        if (method == u"SetName"_s) {
            person->name = given.at(1).toString();
        } else if (method == u"SetAdministrator"_s) {
            person->administrator = given.at(1).toBool();
        } else if (method == u"Delete"_s) {
            const QString kept = given.at(1).toBool() ? u"/home/"_s + person->login : QString();
            m_people.erase(person);
            return m_bus.send(message.createReply(kept));
        }
    }
    return m_bus.send(message.createReply());
}
