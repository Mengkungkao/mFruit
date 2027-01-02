// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "deskchoices.h"

using namespace GnomeSettings;
using namespace Qt::StringLiterals;

namespace {

const char doubleClickKey[] = "action-double-click-titlebar";

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<DeskChoices *>(self)->changed();
}

// The settings of a schema with its keys followed, or null.
void *follow(const char *schemaId, std::initializer_list<const char *> keys, DeskChoices *self)
{
    GSettings *settings = open(schemaId, keys);
    if (!settings)
        return nullptr;
    for (const char *key : keys) {
        g_signal_connect(settings, (QByteArray("changed::") + key).constData(), G_CALLBACK(onChanged), self);
        // A key is announced only once it was read: that is GSettings' way.
        g_variant_unref(g_settings_get_value(settings, key));
    }
    return settings;
}

QString textOr(void *settings, const char *key, const QString &otherwise)
{
    const QString text = getString(settings, key);
    return text.isEmpty() ? otherwise : text;
}

void reset(void *settings, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        if (settings)
            g_settings_reset(gsettings(settings), key);
    }
}

} // namespace

DeskChoices::DeskChoices(QObject *parent)
    : QObject(parent)
    , m_own(follow("org.mfruitos.desktop.dock",
                   {"size", "magnification", "with-windows", "running-apps", "home-icon-size", "edge-split"}, this))
    , m_windows(follow("org.gnome.desktop.wm.preferences", {doubleClickKey}, this))
{
}

DeskChoices::~DeskChoices()
{
    for (void *settings : {m_own, m_windows}) {
        if (!settings)
            continue;
        g_signal_handlers_disconnect_by_data(gsettings(settings), this);
        g_object_unref(gsettings(settings));
    }
}

double DeskChoices::dockSize() const
{
    return qBound(0.5, getDouble(m_own, "size", 1), 2.0);
}

double DeskChoices::magnification() const
{
    return qBound(1.0, getDouble(m_own, "magnification", 1.5), 2.0);
}

QString DeskChoices::withWindows() const
{
    return textOr(m_own, "with-windows", u"behind"_s);
}

bool DeskChoices::runningApps() const
{
    return getBool(m_own, "running-apps", true);
}

QString DeskChoices::homeIconSize() const
{
    return textOr(m_own, "home-icon-size", u"medium"_s);
}

double DeskChoices::homeIconScale() const
{
    const QString size = homeIconSize();
    return size == "small"_L1 ? 0.8 : size == "large"_L1 ? 1.25 : 1;
}

QString DeskChoices::doubleClick() const
{
    // GNOME has more, which labwc's rules are not written for.
    const QString action = getString(m_windows, doubleClickKey);
    return action == "minimize"_L1 ? u"minimise"_s : action == "none"_L1 ? u"nothing"_s : u"full-screen"_s;
}

bool DeskChoices::edgeSplit() const
{
    return getBool(m_own, "edge-split", true);
}

bool DeskChoices::doubleClickChosen() const
{
    return isChosen(m_windows, doubleClickKey);
}

bool DeskChoices::edgeSplitChosen() const
{
    return isChosen(m_own, "edge-split");
}

void DeskChoices::setDockSize(double size)
{
    setDouble(m_own, "size", qBound(0.5, size, 2.0));
}

void DeskChoices::setMagnification(double magnification)
{
    setDouble(m_own, "magnification", qBound(1.0, magnification, 2.0));
}

void DeskChoices::setWithWindows(const QString &what)
{
    setString(m_own, "with-windows", what);
}

void DeskChoices::setRunningApps(bool on)
{
    setBool(m_own, "running-apps", on);
}

void DeskChoices::setHomeIconSize(const QString &size)
{
    setString(m_own, "home-icon-size", size);
}

void DeskChoices::setDoubleClick(const QString &what)
{
    const QString action = what == "minimise"_L1 ? u"minimize"_s : what == "nothing"_L1 ? u"none"_s
                         : what == "full-screen"_L1 ? u"toggle-maximize"_s : QString();
    if (!action.isEmpty())
        setString(m_windows, doubleClickKey, action);
}

void DeskChoices::setEdgeSplit(bool on)
{
    setBool(m_own, "edge-split", on);
}

void DeskChoices::restoreDock()
{
    reset(m_own, {"size", "magnification", "with-windows", "running-apps"});
}

void DeskChoices::restoreHome()
{
    reset(m_own, {"home-icon-size"});
}
