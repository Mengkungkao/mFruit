// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "restchoices.h"

using namespace GnomeSettings;

namespace {

constexpr char idleDelay[] = "idle-delay";
// The longest that is kept: a day.
constexpr int longest = 24 * 60 * 60;

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<RestChoices *>(self)->changed();
}

} // namespace

RestChoices::RestChoices(QObject *parent)
    : QObject(parent)
    , m_session(open("org.gnome.desktop.session", {idleDelay}))
{
    if (!m_session)
        return;
    g_signal_connect(gsettings(m_session), "changed::idle-delay", G_CALLBACK(onChanged), this);
    // A key is announced only once it was read: that is GSettings' way.
    seconds();
}

RestChoices::~RestChoices()
{
    if (!m_session)
        return;
    g_signal_handlers_disconnect_by_data(gsettings(m_session), this);
    g_object_unref(gsettings(m_session));
}

int RestChoices::seconds() const
{
    return int(qMin(getUInt(m_session, idleDelay, 0), uint(longest)));
}

void RestChoices::setSeconds(int seconds)
{
    setUInt(m_session, idleDelay, uint(qBound(0, seconds, longest)));
}
