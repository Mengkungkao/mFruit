// UserModel: the people who can log in, for the greeter to show. They are
// the accounts with a user ID in the range /etc/login.defs gives to people
// (UID_MIN to UID_MAX, 1000 to 60000 by default) and a shell that is not
// nologin or false, sorted by name.
//
//     ListView { model: UserModel {} ; delegate: Text { text: model.realName } }
//
// Roles: name (the login name), realName (the first field of GECOS, or the
// name), initials (one or two letters, for an avatar) and picture (the one they
// chose in Settings, or empty).
#pragma once

#include <QAbstractListModel>
#include <QString>
#include <QUrl>
#include <QVector>
#include <QtQml/qqmlregistration.h>

class UserModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    // Read accounts from this file, in passwd(5) format, instead of the
    // system's database (for tests). loginDefs likewise for /etc/login.defs.
    Q_PROPERTY(QString passwdFile READ passwdFile WRITE setPasswdFile NOTIFY sourceChanged)
    Q_PROPERTY(QString loginDefsFile READ loginDefsFile WRITE setLoginDefsFile NOTIFY sourceChanged)
    // Where mfruitos-system keeps the passcodes: a file for each person that
    // has one, which only root may read, by their number.
    Q_PROPERTY(QString passcodeFolder MEMBER m_passcodeFolder NOTIFY sourceChanged)

public:
    enum Role { NameRole = Qt::UserRole + 1, RealNameRole, InitialsRole, PictureRole };

    explicit UserModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_users.size()); }
    QString passwdFile() const { return m_passwdFile; }
    void setPasswdFile(const QString &file);
    QString loginDefsFile() const { return m_loginDefsFile; }
    void setLoginDefsFile(const QString &file);

    // The row of a login name, or -1.
    Q_INVOKABLE int indexOf(const QString &name) const;
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE QString realNameAt(int row) const;
    Q_INVOKABLE QString initialsAt(int row) const;
    Q_INVOKABLE QUrl pictureAt(int row) const;
    // They have a passcode, and it was not wrong too often. Looks each time.
    Q_INVOKABLE bool passcodeAt(int row) const;
    // Their number; 0 for nobody.
    Q_INVOKABLE uint uidAt(int row) const;

Q_SIGNALS:
    void countChanged();
    void sourceChanged();

private:
    struct User {
        QString name;
        QString realName;
        QString initials;
        uint uid = 0;
    };
    void reload();

    QVector<User> m_users;
    QString m_passwdFile;
    QString m_passcodeFolder = QStringLiteral("/var/lib/mfruitos-passcode");
    QString m_loginDefsFile = QStringLiteral("/etc/login.defs");
};
