#include "users.h"

#include "account.h"
#include "logging.h"
#include "ownpicture.h"
#include "personpicture.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <QTemporaryFile>

#include <algorithm>
#include <limits>
#include <memory>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
// Someone is typing a password, or many files are being deleted.
constexpr int noLimit = std::numeric_limits<int>::max();
// As large as the login screen needs it on a sharp screen.
constexpr int pictureSide = 256;
constexpr int shortestPassword = 6;
constexpr int longestLogin = 32;
constexpr int longestName = 64;

const QString accounts = u"org.freedesktop.Accounts"_s;

QString inWords(const QDBusMessage &error)
{
    const QString kind = error.errorName();
    if (kind == u"org.freedesktop.DBus.Error.AccessDenied"_s)
        return u"That was not an administrator\u2019s password."_s;
    if (kind == u"org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_s)
        return u"Nothing could ask for an administrator\u2019s password."_s;
    if (kind == u"org.freedesktop.DBus.Error.ServiceUnknown"_s
        || kind == u"org.freedesktop.DBus.Error.UnknownMethod"_s
        || kind == u"org.freedesktop.DBus.Error.UnknownInterface"_s)
        return u"mFruit OS\u2019s system service is not installed, or is too old. Update the system, then try again."_s;
    // "ann is logged in": a sentence.
    QString message = error.errorMessage();
    if (message.isEmpty())
        return u"It did not work."_s;
    // A login name keeps its small letter.
    if (!message.endsWith(u"is logged in"_s))
        message[0] = message[0].toUpper();
    return message.endsWith(u'.') ? message : message + u'.';
}
} // namespace

QString Users::service = u"org.mfruitos.System1"_s;

Users::Users(QObject *parent)
    : QObject(parent)
{
    connect(&m_password, &PasswordChange::finished, this, [this](const QString &problem) {
        if (problem.isEmpty())
            finish(u"own-password"_s);
        else
            fail(problem);
    });
    refresh();
}

QUrl Users::startFolder() const
{
    return OwnPicture::startFolder();
}

void Users::refresh()
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, u"/org/mfruitos/System1"_s,
                                                                u"org.mfruitos.System1.People"_s, u"List"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        setPeople(watcher->reply());
    });
}

void Users::setPeople(const QDBusMessage &reply)
{
    m_others.clear();
    m_logins.clear();
    m_known = reply.type() == QDBusMessage::ReplyMessage && reply.signature() == u"a(ussbb)"_s;
    if (m_known) {
        const auto list = reply.arguments().constFirst().value<QDBusArgument>();
        list.beginArray();
        while (!list.atEnd()) {
            uint uid = 0;
            QString login;
            QString gecos;
            bool administrator = false;
            bool loggedIn = false;
            list.beginStructure();
            list >> uid >> login >> gecos >> administrator >> loggedIn;
            list.endStructure();
            m_logins.append(login);
            if (uid == getuid()) {
                m_administrator = administrator;
                continue;
            }
            const Account account = Account::from(login, gecos);
            m_others.append(QVariantMap{{u"uid"_s, uid},
                                        {u"login"_s, login},
                                        {u"name"_s, account.realName},
                                        {u"initials"_s, account.initials},
                                        {u"picture"_s, PersonPicture::of(login)},
                                        {u"administrator"_s, administrator},
                                        {u"loggedIn"_s, loggedIn}});
        }
        list.endArray();
        std::sort(m_others.begin(), m_others.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value(u"name"_s).toString().localeAwareCompare(b.toMap().value(u"name"_s).toString()) < 0;
        });
    } else {
        qCWarning(lcSettings).noquote() << "users: nobody tells who there is -" << reply.errorMessage();
    }
    Q_EMIT changed();
}

void Users::add(const QString &name, const QString &login, const QString &password, bool administrator)
{
    change(u"Add"_s, {login, name.trimmed(), password, administrator}, u"add"_s);
}

void Users::setName(uint uid, const QString &name)
{
    change(u"SetName"_s, {uid, name.trimmed()}, u"name"_s);
}

void Users::setAdministrator(uint uid, bool administrator)
{
    change(u"SetAdministrator"_s, {uid, administrator}, u"administrator"_s);
}

void Users::setPassword(uint uid, const QString &password)
{
    change(u"SetPassword"_s, {uid, password}, u"password"_s);
}

void Users::remove(uint uid, bool keepFiles)
{
    change(u"Delete"_s, {uid, keepFiles}, u"delete"_s);
}

void Users::change(const QString &method, const QVariantList &arguments, const QString &what)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, u"/org/mfruitos/System1"_s,
                                                          u"org.mfruitos.System1.People"_s, method);
    message.setArguments(arguments);
    call(what, message, [this, what](const QDBusMessage &reply) {
        finish(what, reply.arguments().value(0).toString());
    });
}

void Users::setOwnName(const QString &name)
{
    changeMine(u"SetRealName"_s, name.trimmed(), u"own-name"_s);
}

void Users::removeOwnPicture()
{
    changeMine(u"SetIconFile"_s, QString(), u"own-picture"_s);
}

void Users::setOwnPicture(const QUrl &file)
{
    if (m_busy)
        return;
    const QByteArray png = OwnPicture::round(file.toLocalFile(), pictureSide);
    if (png.isEmpty()) {
        Q_EMIT failed(u"Settings cannot read \u201c%1\u201d. It may be damaged, or not a picture."_s
                          .arg(file.fileName()));
        return;
    }
    // AccountsService takes a copy before it answers.
    auto *copy = new QTemporaryFile(QDir::tempPath() + u"/mfruit-picture-XXXXXX.png"_s, this);
    if (!copy->open() || copy->write(png) != png.size() || !copy->flush()) {
        delete copy;
        Q_EMIT failed(u"Settings cannot save the picture. The disk may be full."_s);
        return;
    }
    const auto over = std::make_shared<QMetaObject::Connection>();
    *over = connect(this, &Users::changed, copy, [this, copy, over] {
        if (m_busy)
            return;
        disconnect(*over);
        copy->deleteLater();
    });
    changeMine(u"SetIconFile"_s, copy->fileName(), u"own-picture"_s);
}

// polkit lets everybody change what is theirs.
void Users::changeMine(const QString &method, const QString &value, const QString &what)
{
    QDBusMessage find = QDBusMessage::createMethodCall(accounts, u"/org/freedesktop/Accounts"_s, accounts,
                                                       u"FindUserById"_s);
    find << qlonglong(getuid());
    call(what, find, [this, method, value, what](const QDBusMessage &reply) {
        const QString path = reply.arguments().value(0).value<QDBusObjectPath>().path();
        QDBusMessage message = QDBusMessage::createMethodCall(accounts, path, accounts + u".User"_s, method);
        message << value;
        m_busy = false;
        call(what, message, [this, what](const QDBusMessage &) { finish(what); });
    });
}

void Users::setOwnPassword(const QString &old, const QString &fresh)
{
    if (m_busy)
        return;
    setBusy(true);
    m_password.start(old, fresh);
}

void Users::call(const QString &what, const QDBusMessage &message, const Then &then)
{
    if (m_busy)
        return;
    setBusy(true);
    QDBusMessage asked = message;
    asked.setInteractiveAuthorizationAllowed(true);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(asked, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, what, then] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ReplyMessage) {
            then(reply);
        } else if (reply.errorName() == u"org.mfruitos.System1.Error.Cancelled"_s) {
            setBusy(false);
        } else {
            qCWarning(lcSettings).noquote() << "users:" << what << "-" << reply.errorName() << reply.errorMessage();
            fail(inWords(reply));
        }
    });
}

void Users::finish(const QString &what, const QString &detail)
{
    qCDebug(lcSettings).noquote() << "users:" << what;
    setBusy(false);
    refresh();
    Q_EMIT done(what, detail);
}

void Users::fail(const QString &message)
{
    setBusy(false);
    Q_EMIT failed(message);
}

void Users::setBusy(bool busy)
{
    m_busy = busy;
    Q_EMIT changed();
}

QString Users::suggestLogin(const QString &name) const
{
    // Letters without their accents, which come apart from them.
    QString login;
    const QString plain = name.trimmed().section(u' ', 0, 0).normalized(QString::NormalizationForm_KD).toLower();
    for (const QChar c : plain) {
        if ((c >= u'a' && c <= u'z') || (!login.isEmpty() && c >= u'0' && c <= u'9'))
            login += c;
    }
    login.truncate(longestLogin - 3);
    if (login.isEmpty())
        return login;
    QString free = login;
    for (int i = 2; m_logins.contains(free); ++i)
        free = login + QString::number(i);
    return free;
}

QString Users::loginProblem(const QString &login) const
{
    static const QRegularExpression pattern(u"^[a-z][a-z0-9_-]*$"_s);
    if (login.isEmpty())
        return u"Type a login name."_s;
    if (!pattern.match(login).hasMatch())
        return u"Use small letters, digits, - and _, and start with a letter."_s;
    if (login.size() > longestLogin)
        return u"A login name has up to %1 letters."_s.arg(longestLogin);
    if (m_logins.contains(login))
        return u"Somebody has that login name."_s;
    return {};
}

QString Users::nameProblem(const QString &name)
{
    if (name.trimmed().isEmpty())
        return u"Type a name."_s;
    if (name.contains(u',') || name.contains(u':'))
        return u"A name cannot have commas or colons."_s;
    if (name.trimmed().toUcs4().size() > longestName)
        return u"A name has up to %1 letters."_s.arg(longestName);
    return {};
}

QString Users::passwordProblem(const QString &password)
{
    return password.toUcs4().size() < shortestPassword
               ? u"Use %1 characters or more."_s.arg(shortestPassword)
               : QString();
}
