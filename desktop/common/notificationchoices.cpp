// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "notificationchoices.h"

#include <QCryptographicHash>
#include <QRegularExpression>

using namespace Qt::StringLiterals;
using namespace GnomeSettings;

namespace {

constexpr char gnomeSchema[] = "org.gnome.desktop.notifications";
constexpr char appSchema[] = "org.gnome.desktop.notifications.application";
constexpr char showBanners[] = "show-banners";
constexpr char applicationChildren[] = "application-children";
constexpr char applicationId[] = "application-id";
constexpr char enable[] = "enable";
constexpr char quietHoursKey[] = "quiet-hours";
constexpr char quietFromKey[] = "quiet-from";
constexpr char quietToKey[] = "quiet-to";
constexpr char bannerSecondsKey[] = "banner-seconds";
constexpr int lastMinute = 24 * 60 - 1;
constexpr int longestName = 100;

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<NotificationChoices *>(self)->changed();
}

bool hasAppSchema()
{
    GSettingsSchemaSource *source = g_settings_schema_source_get_default();
    GSettingsSchema *schema = source ? g_settings_schema_source_lookup(source, appSchema, TRUE) : nullptr;
    if (!schema)
        return false;
    const bool usable = g_settings_schema_has_key(schema, applicationId) && g_settings_schema_has_key(schema, enable)
                        && g_settings_schema_has_key(schema, showBanners);
    g_settings_schema_unref(schema);
    return usable;
}

// An app's own settings. The schema is there: available() looked.
class AppSettings
{
public:
    explicit AppSettings(const QString &key)
        : m_settings(g_settings_new_with_path(
              appSchema, u"/org/gnome/desktop/notifications/application/%1/"_s.arg(key).toUtf8().constData()))
    {
    }
    ~AppSettings() { g_object_unref(m_settings); }
    Q_DISABLE_COPY_MOVE(AppSettings)
    operator void *() const { return m_settings; }

private:
    GSettings *m_settings;
};

} // namespace

NotificationChoices::NotificationChoices(QObject *parent)
    : QObject(parent)
    , m_gnome(hasAppSchema() ? open(gnomeSchema, {showBanners, applicationChildren}) : nullptr)
    , m_own(open("org.mfruitos.desktop.notifications",
                 {quietHoursKey, quietFromKey, quietToKey, bannerSecondsKey}))
{
    for (void *settings : {m_gnome, m_own}) {
        if (settings)
            g_signal_connect(gsettings(settings), "changed", G_CALLBACK(onChanged), this);
    }
    // A key is announced only once it was read: that is GSettings' way.
    doNotDisturb();
    children();
    quietHours();
    quietFrom();
    quietTo();
    bannerSeconds();
}

NotificationChoices::~NotificationChoices()
{
    for (void *settings : {m_gnome, m_own}) {
        if (!settings)
            continue;
        g_signal_handlers_disconnect_by_data(gsettings(settings), this);
        g_object_unref(gsettings(settings));
    }
}

bool NotificationChoices::doNotDisturb() const
{
    return !getBool(m_gnome, showBanners, true);
}

bool NotificationChoices::doNotDisturbChosen() const
{
    return isChosen(m_gnome, showBanners);
}

bool NotificationChoices::quietHours() const
{
    return getBool(m_own, quietHoursKey, false);
}

int NotificationChoices::quietFrom() const
{
    return getInt(m_own, quietFromKey, 22 * 60);
}

int NotificationChoices::quietTo() const
{
    return getInt(m_own, quietToKey, 7 * 60);
}

int NotificationChoices::bannerSeconds() const
{
    return getInt(m_own, bannerSecondsKey, 5);
}

void NotificationChoices::setDoNotDisturb(bool on)
{
    setBool(m_gnome, showBanners, !on);
}

void NotificationChoices::setQuietHours(bool on)
{
    setBool(m_own, quietHoursKey, on);
}

void NotificationChoices::setQuietFrom(int minutes)
{
    setInt(m_own, quietFromKey, qBound(0, minutes, lastMinute));
}

void NotificationChoices::setQuietTo(int minutes)
{
    setInt(m_own, quietToKey, qBound(0, minutes, lastMinute));
}

void NotificationChoices::setBannerSeconds(int seconds)
{
    setInt(m_own, bannerSecondsKey, qBound(0, seconds, 60));
}

QString NotificationChoices::key(const QString &app)
{
    static const QRegularExpression others(u"[^a-z0-9]+"_s);
    QString name = app.trimmed();
    if (name.endsWith(u".desktop"_s))
        name.chop(8);
    if (name.isEmpty())
        return {};
    QString out = name.toLower().replace(others, u"-"_s);
    // GNOME gives every name in another script the same key.
    for (const QChar letter : std::as_const(name)) {
        if (letter.unicode() < 128)
            continue;
        if (!out.endsWith(u'-'))
            out += u'-';
        out += QString::fromLatin1(QCryptographicHash::hash(name.toUtf8(), QCryptographicHash::Sha256).toHex().left(8));
        break;
    }
    return out;
}

QStringList NotificationChoices::children() const
{
    QStringList out;
    if (!m_gnome)
        return out;
    gchar **keys = g_settings_get_strv(gsettings(m_gnome), applicationChildren);
    for (gchar **one = keys; *one; ++one) {
        const QString text = QString::fromUtf8(*one);
        // Any program may write here, and a path GSettings does not take
        // ends the program.
        static const QRegularExpression allowed(u"^[a-z0-9-]+$"_s);
        if (allowed.match(text).hasMatch() && !out.contains(text))
            out.append(text);
    }
    g_strfreev(keys);
    return out;
}

QStringList NotificationChoices::apps() const
{
    QStringList out;
    for (const QString &one : children()) {
        const QString app = getString(AppSettings(one), applicationId);
        if (!app.isEmpty())
            out.append(app);
    }
    return out;
}

bool NotificationChoices::add(const QString &app)
{
    const QString name = key(app);
    if (!m_gnome || name.isEmpty() || app.size() > longestName)
        return false;
    QStringList known = children();
    if (known.contains(name))
        return true;
    if (known.size() >= mostApps)
        return false;
    // The name first: who hears of a new app reads it.
    if (!setString(AppSettings(name), applicationId, app))
        return false;
    known.append(name);
    QList<QByteArray> texts;
    for (const QString &one : std::as_const(known))
        texts.append(one.toUtf8());
    QList<const gchar *> pointers;
    for (const QByteArray &one : std::as_const(texts))
        pointers.append(one.constData());
    pointers.append(nullptr);
    return g_settings_set_strv(gsettings(m_gnome), applicationChildren, pointers.constData());
}

NotificationChoices::Show NotificationChoices::show(const QString &app) const
{
    const QString name = key(app);
    // Only a known app has a choice; the rest need no look at the disk.
    if (name.isEmpty() || !children().contains(name))
        return Banners;
    const AppSettings settings(name);
    if (!getBool(settings, enable, true))
        return Off;
    return getBool(settings, showBanners, true) ? Banners : Quietly;
}

void NotificationChoices::setShow(const QString &app, Show show)
{
    if (!add(app))
        return;
    const AppSettings settings(key(app));
    setBool(settings, enable, show != Off);
    setBool(settings, showBanners, show == Banners);
    Q_EMIT changed();
}
