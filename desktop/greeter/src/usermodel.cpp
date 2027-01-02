#include "usermodel.h"
#include "personname.h"
#include "personpicture.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <algorithm>
#include <pwd.h>

namespace
{
struct Account {
    QString name;
    uint uid = 0;
    QString gecos;
    QString shell;
};

bool isLoginShell(const QString &shell)
{
    return !shell.isEmpty() && !shell.endsWith(QLatin1String("/nologin")) && !shell.endsWith(QLatin1String("/false"));
}
} // namespace

UserModel::UserModel(QObject *parent)
    : QAbstractListModel(parent)
{
    reload();
}

void UserModel::setPasswdFile(const QString &file)
{
    if (file == m_passwdFile)
        return;
    m_passwdFile = file;
    Q_EMIT sourceChanged();
    reload();
}

void UserModel::setLoginDefsFile(const QString &file)
{
    if (file == m_loginDefsFile)
        return;
    m_loginDefsFile = file;
    Q_EMIT sourceChanged();
    reload();
}

void UserModel::reload()
{
    uint uidMin = 1000;
    uint uidMax = 60000;
    QFile defs(m_loginDefsFile);
    if (defs.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QTextStream in(&defs);
        static const QRegularExpression setting(QStringLiteral("^\\s*(UID_MIN|UID_MAX)\\s+(\\d+)"));
        while (!in.atEnd()) {
            const QRegularExpressionMatch match = setting.match(in.readLine());
            if (!match.hasMatch())
                continue;
            (match.captured(1) == QLatin1String("UID_MIN") ? uidMin : uidMax) = match.captured(2).toUInt();
        }
    }

    QVector<Account> accounts;
    if (m_passwdFile.isEmpty()) {
        setpwent();
        while (const passwd *entry = getpwent())
            accounts.append({QString::fromLocal8Bit(entry->pw_name), uint(entry->pw_uid),
                             QString::fromLocal8Bit(entry->pw_gecos), QString::fromLocal8Bit(entry->pw_shell)});
        endpwent();
    } else {
        QFile file(m_passwdFile);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&file);
            while (!in.atEnd()) {
                const QStringList fields = in.readLine().split(QLatin1Char(':'));
                if (fields.size() >= 7)
                    accounts.append({fields[0], fields[2].toUInt(), fields[4], fields[6]});
            }
        }
    }

    QVector<User> users;
    for (const Account &account : std::as_const(accounts)) {
        if (account.uid < uidMin || account.uid > uidMax || !isLoginShell(account.shell))
            continue;
        const QString realName = PersonName::realName(account.name, account.gecos);
        users.append({account.name, realName, PersonName::initials(realName), account.uid});
    }
    std::sort(users.begin(), users.end(), [](const User &a, const User &b) {
        return a.realName.localeAwareCompare(b.realName) < 0;
    });

    const bool countChanges = users.size() != m_users.size();
    beginResetModel();
    m_users = users;
    endResetModel();
    if (countChanges)
        Q_EMIT countChanged();
}

int UserModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_users.size());
}

QVariant UserModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_users.size())
        return {};
    const User &user = m_users.at(index.row());
    switch (role) {
    case NameRole:
        return user.name;
    case Qt::DisplayRole:
    case RealNameRole:
        return user.realName;
    case InitialsRole:
        return user.initials;
    case PictureRole:
        return PersonPicture::of(user.name);
    }
    return {};
}

QHash<int, QByteArray> UserModel::roleNames() const
{
    return {{NameRole, "name"}, {RealNameRole, "realName"}, {InitialsRole, "initials"}, {PictureRole, "picture"}};
}

int UserModel::indexOf(const QString &name) const
{
    for (int row = 0; row < m_users.size(); ++row)
        if (m_users.at(row).name == name)
            return row;
    return -1;
}

QString UserModel::nameAt(int row) const
{
    return row >= 0 && row < m_users.size() ? m_users.at(row).name : QString();
}

QString UserModel::realNameAt(int row) const
{
    return row >= 0 && row < m_users.size() ? m_users.at(row).realName : QString();
}

QString UserModel::initialsAt(int row) const
{
    return row >= 0 && row < m_users.size() ? m_users.at(row).initials : QString();
}

QUrl UserModel::pictureAt(int row) const
{
    return PersonPicture::of(nameAt(row));
}

uint UserModel::uidAt(int row) const
{
    return row >= 0 && row < m_users.size() ? m_users.at(row).uid : 0;
}

bool UserModel::passcodeAt(int row) const
{
    if (row < 0 || row >= m_users.size())
        return false;
    const QString file = m_passcodeFolder + QLatin1Char('/') + QString::number(m_users.at(row).uid);
    return QFileInfo::exists(file) && !QFileInfo::exists(file + QLatin1String(".password"));
}
