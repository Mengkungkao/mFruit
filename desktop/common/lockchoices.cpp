// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "account.h"
#include "lockchoices.h"

#include <QFile>

using namespace GnomeSettings;
using namespace Qt::StringLiterals;

namespace {

constexpr char lockEnabled[] = "lock-enabled";
constexpr char lockDelay[] = "lock-delay";
// The longest that is kept: a day.
constexpr int longest = 24 * 60 * 60;

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<LockChoices *>(self)->changed();
}

} // namespace

std::function<bool()> LockChoices::askPassword = [] { return Account::me().password() == Account::Usable; };
std::function<bool()> LockChoices::askAutomatic = [] {
    QFile dropIn(u"/etc/systemd/system/getty@tty1.service.d/autologin.conf"_s);
    return dropIn.open(QIODevice::ReadOnly) && logsInAutomatically(dropIn.readAll(), Account::me().name);
};

LockChoices::LockChoices(QObject *parent)
    : QObject(parent)
    , m_screensaver(open("org.gnome.desktop.screensaver", {lockEnabled, lockDelay}))
    , m_hasPassword(askPassword())
{
    if (!m_screensaver)
        return;
    g_signal_connect(gsettings(m_screensaver), "changed", G_CALLBACK(onChanged), this);
    // A key is announced only once it was read: that is GSettings' way.
    getBool(m_screensaver, lockEnabled, false);
    getUInt(m_screensaver, lockDelay, 0);
}

LockChoices::~LockChoices()
{
    if (!m_screensaver)
        return;
    g_signal_handlers_disconnect_by_data(gsettings(m_screensaver), this);
    g_object_unref(gsettings(m_screensaver));
}

int LockChoices::seconds() const
{
    if (!m_hasPassword || !getBool(m_screensaver, lockEnabled, false))
        return never;
    if (!isChosen(m_screensaver, lockEnabled) && askAutomatic())
        return never;
    return int(qMin(getUInt(m_screensaver, lockDelay, 0), uint(longest)));
}

void LockChoices::setSeconds(int seconds)
{
    // The time first: with it, turning it on means what was chosen.
    if (seconds >= 0)
        setUInt(m_screensaver, lockDelay, uint(qMin(seconds, longest)));
    setBool(m_screensaver, lockEnabled, seconds >= 0);
}

void LockChoices::refresh()
{
    const bool has = askPassword();
    if (has == m_hasPassword)
        return;
    m_hasPassword = has;
    Q_EMIT changed();
}

bool LockChoices::logsInAutomatically(const QByteArray &dropIn, const QString &name)
{
    // The last ExecStart= counts: "ExecStart=-/sbin/agetty --autologin pi ...".
    QByteArray command;
    const QList<QByteArray> lines = dropIn.split('\n');
    for (const QByteArray &line : lines) {
        if (line.trimmed().startsWith("ExecStart="))
            command = line.trimmed();
    }
    QList<QByteArray> words = command.replace("--autologin=", "--autologin ").simplified().split(' ');
    const qsizetype at = words.indexOf("--autologin");
    return at >= 0 && at + 1 < words.size() && !name.isEmpty() && words.at(at + 1) == name.toLocal8Bit();
}
