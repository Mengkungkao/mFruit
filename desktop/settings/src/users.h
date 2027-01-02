// The people on this computer, for the Users page: the others, whom
// mfruitos-system adds, changes and deletes (org.mfruitos.System1.People), and
// who is logged in: their name and picture, which AccountsService keeps, and
// their password (PasswordChange).
//
//     Users { id: users; onDone: what => ...; onFailed: message => ... }
//
// mfruitos-system asks for an administrator's password before it changes
// anybody else. When the person puts that prompt away, nothing is said.
#pragma once

#include "passwordchange.h"

#include <QDBusMessage>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>

class Users : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Everybody else, by name: uid, login, name, initials, picture,
    // administrator and loggedIn.
    Q_PROPERTY(QVariantList others READ others NOTIFY changed)
    Q_PROPERTY(bool administrator READ administrator NOTIFY changed)
    // mfruitos-system told who there is.
    Q_PROPERTY(bool known READ known NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Where the file chooser begins.
    Q_PROPERTY(QUrl startFolder READ startFolder CONSTANT)

public:
    explicit Users(QObject *parent = nullptr);

    QVariantList others() const { return m_others; }
    bool administrator() const { return m_administrator; }
    bool known() const { return m_known; }
    bool busy() const { return m_busy; }
    QUrl startFolder() const;

    Q_INVOKABLE void refresh();

    Q_INVOKABLE void add(const QString &name, const QString &login, const QString &password, bool administrator);
    Q_INVOKABLE void setName(uint uid, const QString &name);
    Q_INVOKABLE void setAdministrator(uint uid, bool administrator);
    Q_INVOKABLE void setPassword(uint uid, const QString &password);
    Q_INVOKABLE void remove(uint uid, bool keepFiles);

    Q_INVOKABLE void setOwnName(const QString &name);
    Q_INVOKABLE void setOwnPicture(const QUrl &file);
    Q_INVOKABLE void removeOwnPicture();
    Q_INVOKABLE void setOwnPassword(const QString &old, const QString &fresh);

    // A login name from a name that nobody has: "Zoë O'Brien" is "zoe".
    Q_INVOKABLE QString suggestLogin(const QString &name) const;
    // Why it will not do, or "".
    Q_INVOKABLE QString loginProblem(const QString &login) const;
    Q_INVOKABLE static QString nameProblem(const QString &name);
    Q_INVOKABLE static QString passwordProblem(const QString &password);

    // mfruitos-system; the tests have their own.
    static QString service;

Q_SIGNALS:
    void changed();
    // "add", "name", "administrator", "password", "delete", "own-name",
    // "own-picture" or "own-password"; detail is where a deleted person's
    // files are, if they were kept.
    void done(const QString &what, const QString &detail);
    void failed(const QString &message);

private:
    using Then = std::function<void(const QDBusMessage &)>;
    void call(const QString &what, const QDBusMessage &message, const Then &then);
    void change(const QString &method, const QVariantList &arguments, const QString &what);
    void changeMine(const QString &method, const QString &value, const QString &what);
    void finish(const QString &what, const QString &detail = {});
    void fail(const QString &message);
    void setBusy(bool busy);
    void setPeople(const QDBusMessage &reply);

    QVariantList m_others;
    QStringList m_logins;
    PasswordChange m_password;
    bool m_administrator = false;
    bool m_known = false;
    bool m_busy = false;
};
