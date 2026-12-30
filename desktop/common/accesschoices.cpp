// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "accesschoices.h"

using namespace GnomeSettings;

namespace {

constexpr double smallestText = 1.0;
constexpr double largestText = 1.5;
constexpr int smallestPointer = 24;
constexpr int largestPointer = 96;

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<AccessChoices *>(self)->changed();
}

// The settings of a schema with its keys followed, or null.
void *follow(const char *schemaId, std::initializer_list<const char *> keys, AccessChoices *self)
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

} // namespace

AccessChoices::AccessChoices(QObject *parent)
    : QObject(parent)
    , m_interface(follow("org.gnome.desktop.interface", {"text-scaling-factor", "cursor-size", "enable-animations"},
                         this))
    , m_contrast(follow("org.gnome.desktop.a11y.interface", {"high-contrast"}, this))
    , m_magnifier(follow("org.gnome.desktop.a11y.magnifier", {"lens-mode"}, this))
    , m_own(follow("org.mfruitos.desktop.a11y", {"screen-keyboard-always"}, this))
{
}

AccessChoices::~AccessChoices()
{
    for (void *settings : {m_interface, m_contrast, m_magnifier, m_own}) {
        if (!settings)
            continue;
        g_signal_handlers_disconnect_by_data(gsettings(settings), this);
        g_object_unref(gsettings(settings));
    }
}

double AccessChoices::textScale() const
{
    return qBound(smallestText, getDouble(m_interface, "text-scaling-factor", smallestText), largestText);
}

int AccessChoices::pointerSize() const
{
    return qBound(smallestPointer, getInt(m_interface, "cursor-size", smallestPointer), largestPointer);
}

bool AccessChoices::reduceMotion() const
{
    return !getBool(m_interface, "enable-animations", true);
}

bool AccessChoices::highContrast() const
{
    return getBool(m_contrast, "high-contrast", false);
}

bool AccessChoices::zoomLens() const
{
    return getBool(m_magnifier, "lens-mode", false);
}

bool AccessChoices::keyboardAlways() const
{
    return getBool(m_own, "screen-keyboard-always", false);
}

void AccessChoices::setTextScale(double scale)
{
    setDouble(m_interface, "text-scaling-factor", qBound(smallestText, scale, largestText));
}

void AccessChoices::setPointerSize(int size)
{
    setInt(m_interface, "cursor-size", qBound(smallestPointer, size, largestPointer));
}

void AccessChoices::setReduceMotion(bool on)
{
    setBool(m_interface, "enable-animations", !on);
}

void AccessChoices::setHighContrast(bool on)
{
    setBool(m_contrast, "high-contrast", on);
}

void AccessChoices::setZoomLens(bool on)
{
    setBool(m_magnifier, "lens-mode", on);
}

void AccessChoices::setKeyboardAlways(bool on)
{
    setBool(m_own, "screen-keyboard-always", on);
}
