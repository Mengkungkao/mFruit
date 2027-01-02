// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "inputchoices.h"

using namespace GnomeSettings;
using namespace Qt::StringLiterals;

namespace {

constexpr int slowestRepeat = 2000;
constexpr int fastestRepeat = 10;

// What Caps Lock can be, by xkb's options; the first of each is what Settings
// writes.
struct CapsLock {
    QString what;
    QStringList options;
};
const QList<CapsLock> &capsLocks()
{
    static const QList<CapsLock> all{{u"control"_s, {u"caps:ctrl_modifier"_s, u"ctrl:nocaps"_s}},
                                     {u"escape"_s, {u"caps:escape"_s}},
                                     {u"none"_s, {u"caps:none"_s}}};
    return all;
}
const QStringList &swaps()
{
    static const QStringList both{u"ctrl:swap_lwin_lctl"_s, u"ctrl:swap_rwin_rctl"_s};
    return both;
}

void onChanged(GSettings *, gchar *, gpointer self)
{
    Q_EMIT static_cast<InputChoices *>(self)->changed();
}

// The settings of a schema with its keys followed, or null.
void *follow(const char *schemaId, std::initializer_list<const char *> keys, InputChoices *self)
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

bool anyChosen(void *settings, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        if (isChosen(settings, key))
            return true;
    }
    return false;
}

void reset(void *settings, std::initializer_list<const char *> keys)
{
    for (const char *key : keys) {
        if (settings)
            g_settings_reset(gsettings(settings), key);
    }
}

} // namespace

InputChoices::InputChoices(QObject *parent)
    : QObject(parent)
    , m_mouse(follow("org.gnome.desktop.peripherals.mouse", {"speed", "natural-scroll", "left-handed", "double-click"},
                     this))
    , m_touchpad(follow("org.gnome.desktop.peripherals.touchpad", {"tap-to-click", "natural-scroll"}, this))
    , m_keyboard(follow("org.gnome.desktop.peripherals.keyboard", {"repeat", "repeat-interval", "delay"}, this))
    , m_sources(follow("org.gnome.desktop.input-sources", {"sources", "xkb-options"}, this))
    , m_own(follow("org.mfruitos.desktop.input", {"scroll-speed"}, this))
{
}

InputChoices::~InputChoices()
{
    for (void *settings : {m_mouse, m_touchpad, m_keyboard, m_sources, m_own}) {
        if (!settings)
            continue;
        g_signal_handlers_disconnect_by_data(gsettings(settings), this);
        g_object_unref(gsettings(settings));
    }
}

double InputChoices::pointerSpeed() const
{
    return qBound(-1.0, getDouble(m_mouse, "speed", 0), 1.0);
}

double InputChoices::scrollSpeed() const
{
    return qBound(0.1, getDouble(m_own, "scroll-speed", 1), 10.0);
}

bool InputChoices::naturalScroll() const
{
    return getBool(m_mouse, "natural-scroll", false);
}

bool InputChoices::leftHanded() const
{
    return getBool(m_mouse, "left-handed", false);
}

int InputChoices::doubleClick() const
{
    return qBound(100, getInt(m_mouse, "double-click", 400), 2000);
}

bool InputChoices::tapToClick() const
{
    return getBool(m_touchpad, "tap-to-click", true);
}

bool InputChoices::touchpadNaturalScroll() const
{
    return getBool(m_touchpad, "natural-scroll", true);
}

bool InputChoices::repeats() const
{
    return getBool(m_keyboard, "repeat", true);
}

int InputChoices::repeatInterval() const
{
    return qBound(uint(fastestRepeat), getUInt(m_keyboard, "repeat-interval", 30), uint(slowestRepeat));
}

int InputChoices::repeatDelay() const
{
    return qBound(100u, getUInt(m_keyboard, "delay", 500), 5000u);
}

QStringList InputChoices::layouts() const
{
    QStringList out;
    if (!m_sources)
        return out;
    GVariant *sources = g_settings_get_value(gsettings(m_sources), "sources");
    GVariantIter iter;
    g_variant_iter_init(&iter, sources);
    const gchar *kind = nullptr;
    const gchar *id = nullptr;
    // The others are input methods, which the compositor has nothing to do with.
    while (g_variant_iter_next(&iter, "(&s&s)", &kind, &id)) {
        if (qstrcmp(kind, "xkb") == 0 && *id)
            out << QString::fromUtf8(id);
    }
    g_variant_unref(sources);
    return out;
}

QString InputChoices::layout() const
{
    return layouts().value(0);
}

QStringList InputChoices::options() const
{
    QStringList out;
    if (!m_sources)
        return out;
    gchar **options = g_settings_get_strv(gsettings(m_sources), "xkb-options");
    for (gchar **option = options; *option; ++option)
        out << QString::fromUtf8(*option);
    g_strfreev(options);
    return out;
}

QString InputChoices::capsLock() const
{
    const QStringList now = options();
    for (const CapsLock &caps : capsLocks()) {
        for (const QString &option : caps.options) {
            if (now.contains(option))
                return caps.what;
        }
    }
    return u"caps"_s;
}

bool InputChoices::swapControl() const
{
    return options().contains(swaps().first());
}

bool InputChoices::customised() const
{
    return mouseChosen() || doubleClickChosen() || touchpadChosen() || repeatChosen() || capsLock() != u"caps"_s
           || swapControl();
}

bool InputChoices::mouseChosen() const
{
    return anyChosen(m_mouse, {"speed", "natural-scroll", "left-handed"}) || anyChosen(m_own, {"scroll-speed"});
}

bool InputChoices::doubleClickChosen() const
{
    return isChosen(m_mouse, "double-click");
}

bool InputChoices::touchpadChosen() const
{
    return anyChosen(m_touchpad, {"tap-to-click", "natural-scroll"});
}

bool InputChoices::repeatChosen() const
{
    return anyChosen(m_keyboard, {"repeat", "repeat-interval", "delay"});
}

bool InputChoices::layoutChosen() const
{
    return isChosen(m_sources, "sources") && !layouts().isEmpty();
}

bool InputChoices::optionsChosen() const
{
    return isChosen(m_sources, "xkb-options");
}

void InputChoices::setPointerSpeed(double speed)
{
    setDouble(m_mouse, "speed", qBound(-1.0, speed, 1.0));
}

void InputChoices::setScrollSpeed(double speed)
{
    setDouble(m_own, "scroll-speed", qBound(0.1, speed, 10.0));
}

void InputChoices::setNaturalScroll(bool on)
{
    setBool(m_mouse, "natural-scroll", on);
}

void InputChoices::setLeftHanded(bool on)
{
    setBool(m_mouse, "left-handed", on);
}

void InputChoices::setDoubleClick(int ms)
{
    setInt(m_mouse, "double-click", qBound(100, ms, 2000));
}

void InputChoices::setTapToClick(bool on)
{
    setBool(m_touchpad, "tap-to-click", on);
}

void InputChoices::setTouchpadNaturalScroll(bool on)
{
    setBool(m_touchpad, "natural-scroll", on);
}

void InputChoices::setRepeatInterval(int ms)
{
    setUInt(m_keyboard, "repeat-interval", qBound(fastestRepeat, ms, slowestRepeat));
    if (!repeats())
        setBool(m_keyboard, "repeat", true);
}

void InputChoices::setRepeatDelay(int ms)
{
    setUInt(m_keyboard, "delay", qBound(100, ms, 5000));
}

void InputChoices::setLayout(const QString &layout)
{
    if (!m_sources)
        return;
    if (layout.isEmpty()) {
        g_settings_reset(gsettings(m_sources), "sources");
        return;
    }
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("a(ss)"));
    g_variant_builder_add(&builder, "(ss)", "xkb", layout.toUtf8().constData());
    g_settings_set_value(gsettings(m_sources), "sources", g_variant_builder_end(&builder));
}

void InputChoices::setCapsLock(const QString &what)
{
    QStringList next = options();
    QString wanted;
    for (const CapsLock &caps : capsLocks()) {
        for (const QString &option : caps.options)
            next.removeAll(option);
        if (caps.what == what)
            wanted = caps.options.first();
    }
    if (wanted.isEmpty() && what != u"caps"_s)
        return;
    if (!wanted.isEmpty())
        next << wanted;
    setOptions(next);
}

void InputChoices::setSwapControl(bool on)
{
    QStringList next = options();
    for (const QString &option : swaps())
        next.removeAll(option);
    setOptions(on ? next + swaps() : next);
}

void InputChoices::restoreDefaults()
{
    reset(m_mouse, {"speed", "natural-scroll", "left-handed", "double-click"});
    reset(m_own, {"scroll-speed"});
    reset(m_touchpad, {"tap-to-click", "natural-scroll"});
    reset(m_keyboard, {"repeat", "repeat-interval", "delay"});
    setSwapControl(false);
    setCapsLock(u"caps"_s);
}

void InputChoices::setOptions(const QStringList &options)
{
    if (!m_sources || options == this->options())
        return;
    QList<QByteArray> texts;
    for (const QString &option : options)
        texts << option.toUtf8();
    QList<const gchar *> pointers;
    for (const QByteArray &text : std::as_const(texts))
        pointers << text.constData();
    pointers << nullptr;
    g_settings_set_strv(gsettings(m_sources), "xkb-options", pointers.constData());
}
