#include "appearance.h"
#include "labwcfile.h"
#include "logging.h"
#include "sessioncontrol.h"

#include <QRegularExpression>

#include <csignal>

using namespace Qt::StringLiterals;

namespace {

const QString plainTheme = u"mFruit"_s;
// labwc's magnifier: this many pixels around the pointer, or all of it.
const QString lensSize = u"480"_s;
const QString wholeScreen = u"-1"_s;
const char pointerVariable[] = "XCURSOR_SIZE";
constexpr int plainPointer = 24;

// One of mfruitos-desktop-theme's.
bool ours(const QString &theme)
{
    static const QRegularExpression name(u"^mFruit(-[A-Z][a-z]+)?(-Contrast)?(-Dark)?$"_s);
    return name.match(theme).hasMatch();
}

} // namespace

Appearance::Appearance(QObject *parent)
    : QObject(parent)
{
    if (!m_look.available()) {
        qCWarning(lcControl) << "no GNOME settings (gsettings-desktop-schemas): Dark Mode reaches the shell only";
        return;
    }
    connect(&m_look, &DesktopLook::changed, this, &Appearance::read);
    connect(&m_access, &AccessChoices::changed, this, &Appearance::apply);
    read();
    // What was chosen while the shell did not run.
    apply();
    m_started = true;
}

QString Appearance::themeName(const QString &accent, bool dark, bool contrast)
{
    QString name = plainTheme;
    if (!accent.isEmpty() && accent != u"orange"_s)
        name += u'-' + accent.at(0).toUpper() + accent.mid(1);
    if (contrast)
        name += u"-Contrast"_s;
    return dark ? name + u"-Dark"_s : name;
}

QString Appearance::gtkThemeFor(const QString &current, const QString &theme)
{
    return current.isEmpty() || ours(current) ? theme : current;
}

void Appearance::read()
{
    const bool dark = m_look.dark();
    const QString accent = m_look.accent().isEmpty() ? u"orange"_s : m_look.accent();
    const QUrl wallpaper = m_look.wallpaper(dark);
    const bool ownPicture = !wallpaper.isEmpty() && m_look.wallpaper(!dark) == wallpaper;
    const bool darkChange = dark != m_dark;
    const bool accentChange = accent != m_accent;
    const bool wallpaperChange = wallpaper != m_wallpaper || ownPicture != m_ownPicture;
    // All of them before any is announced.
    m_dark = dark;
    m_accent = accent;
    m_wallpaper = wallpaper;
    m_ownPicture = ownPicture;
    if (darkChange) {
        qCDebug(lcControl) << "appearance:" << (dark ? "dark" : "light");
        Q_EMIT darkChanged();
    }
    if (accentChange) {
        qCDebug(lcControl).noquote() << "appearance: accent" << accent;
        Q_EMIT accentChanged();
    }
    if (wallpaperChange) {
        qCDebug(lcControl).noquote() << "appearance: wallpaper"
                                     << (wallpaper.isEmpty() ? u"none"_s : wallpaper.toLocalFile());
        Q_EMIT wallpaperChanged();
    }
    if (darkChange || accentChange)
        apply();
}

void Appearance::setDark(bool dark)
{
    qCDebug(lcControl) << "control centre: dark mode" << (dark ? "on" : "off");
    if (m_look.available()) {
        // read() follows from what GSettings announces.
        m_look.setDark(dark);
    } else if (dark != m_dark) {
        m_dark = dark;
        qCDebug(lcControl) << "appearance:" << (dark ? "dark" : "light");
        Q_EMIT darkChanged();
        apply();
    }
}

void Appearance::apply()
{
    const QString theme = themeName(m_accent, m_dark, m_access.highContrast());
    if (m_look.available()) {
        const QString current = m_look.gtkTheme();
        if (const QString next = gtkThemeFor(current, theme); next != current)
            m_look.setGtkTheme(next);
    }
    const bool config = writeLabwcConfig(theme);
    const bool pointer = writePointerSize();
    // labwc reads both again.
    if (config || pointer)
        SessionControl::signalCompositor(SIGHUP);
}

QString Appearance::labwcConfigPath()
{
    return LabwcFile::path(u"rc.xml"_s);
}

std::optional<QByteArray> Appearance::withLabwcTheme(const QByteArray &rcxml, const QString &theme)
{
    const std::optional<QString> named = LabwcFile::value(rcxml, u"theme"_s, u"name"_s);
    if (!named || (!named->isEmpty() && !ours(*named)))
        return std::nullopt;
    return LabwcFile::withValue(rcxml, u"theme"_s, u"name"_s, theme);
}

QByteArray Appearance::withZoomLens(const QByteArray &rcxml, bool lens)
{
    // labwc zooms the whole screen when one of them is -1, as the session's
    // own file says.
    const QString size = lens ? lensSize : wholeScreen;
    QByteArray out = rcxml;
    for (const QString &key : {u"width"_s, u"height"_s}) {
        const std::optional<QString> now = LabwcFile::value(out, u"magnifier"_s, key);
        // Not XML, or a size of the person's own.
        if (!now || (!now->isEmpty() && *now != lensSize && *now != wholeScreen))
            return rcxml;
        if (now->isEmpty() && !lens)
            continue;
        out = LabwcFile::withValue(out, u"magnifier"_s, key, size).value_or(out);
    }
    return out;
}

bool Appearance::writeLabwcConfig(const QString &theme)
{
    const QString path = labwcConfigPath();
    const std::optional<QByteArray> current = LabwcFile::read(path);
    if (!current)
        return false;
    QByteArray next = *current;
    // With no file, labwc has the session's own (/etc/xdg/labwc/rc.xml), which
    // names the plain theme.
    if (!next.isNull() || theme != plainTheme) {
        if (const std::optional<QByteArray> themed = withLabwcTheme(next, theme))
            next = *themed;
        else
            qCDebug(lcControl) << "appearance: leaving the theme in" << path
                               << "as it is: it names another theme or is not XML";
    }
    next = withZoomLens(next, m_access.zoomLens());
    if (next == *current || !LabwcFile::write(path, next))
        return false;
    qCDebug(lcControl) << "appearance: labwc theme" << theme << "in" << path;
    return true;
}

bool Appearance::writePointerSize()
{
    const QByteArray size = QByteArray::number(m_access.pointerSize());
    const QString path = LabwcFile::path(u"environment"_s);
    const std::optional<QByteArray> current = LabwcFile::read(path);
    if (!current)
        return false;
    const QString now = LabwcFile::variable(*current, pointerVariable);
    // With no line, the session's own says 24. When the shell starts, a line
    // the person wrote stays as long as nothing was chosen in Settings.
    if (m_access.pointerSize() == plainPointer && (now.isEmpty() || !m_started))
        return false;
    // For the apps the shell starts.
    qputenv(pointerVariable, size);
    if (now == QString::fromLatin1(size)
        || !LabwcFile::write(path, LabwcFile::withVariable(*current, pointerVariable, size)))
        return false;
    qCDebug(lcControl).noquote() << "appearance: pointer size" << size << "in" << path;
    return true;
}
