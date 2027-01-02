#include "inputsettings.h"
#include "keyboardlayouts.h"
#include "labwcfile.h"
#include "logging.h"
#include "sessioncontrol.h"

#include <csignal>

using namespace Qt::StringLiterals;

namespace {

const QString english = u"us"_s;
const QString switchLayout = u"grp:win_space_toggle"_s;
const char layoutVariable[] = "XKB_DEFAULT_LAYOUT";
const char variantVariable[] = "XKB_DEFAULT_VARIANT";
const char optionsVariable[] = "XKB_DEFAULT_OPTIONS";

QString yes(bool on)
{
    return on ? u"yes"_s : u"no"_s;
}

// What Settings has rows for is Settings' alone to say, once anything of it
// was chosen.
QStringList withoutOurs(QStringList options)
{
    options.removeIf([](const QString &option) {
        return option.startsWith(u"caps:"_s) || option.startsWith(u"ctrl:"_s) || option == switchLayout;
    });
    return options;
}

QString number(double value)
{
    return QString::number(value, 'g', 3);
}

} // namespace

InputSettings::InputSettings(QObject *parent)
    : QObject(parent)
    , m_systemOptions(qEnvironmentVariable(optionsVariable).split(u',', Qt::SkipEmptyParts))
{
    if (!m_choices.available()) {
        qCWarning(lcControl) << "no GNOME settings (gsettings-desktop-schemas): the mouse and the keyboard stay as they are";
        return;
    }
    m_settle.setSingleShot(true);
    m_settle.setInterval(settleMs);
    connect(&m_settle, &QTimer::timeout, this, &InputSettings::apply);
    connect(&m_choices, &InputChoices::changed, &m_settle, qOverload<>(&QTimer::start));
    // What was chosen while the shell did not run.
    apply();
    m_started = true;
}

InputSettings::Parts InputSettings::read() const
{
    Parts parts;
    parts.mouse = {number(m_choices.pointerSpeed()), yes(m_choices.naturalScroll()), yes(m_choices.leftHanded()),
                   number(m_choices.scrollSpeed())};
    parts.touchpad = {yes(m_choices.tapToClick()), yes(m_choices.touchpadNaturalScroll()),
                      yes(m_choices.leftHanded())};
    // Times in a second; 0 for a key that does not repeat.
    parts.repeat = {QString::number(m_choices.repeats() ? qMax(1, qRound(1000.0 / m_choices.repeatInterval())) : 0),
                    QString::number(m_choices.repeatDelay())};
    parts.doubleClick = QString::number(m_choices.doubleClick());
    parts.layouts = m_choices.layouts();
    parts.options = m_choices.options();
    return parts;
}

void InputSettings::apply()
{
    const Parts next = read();
    const bool config = writeConfig(next);
    const bool environment = writeEnvironment(next);
    m_last = next;
    // labwc reads both again.
    if (config || environment)
        SessionControl::signalCompositor(SIGHUP);
}

bool InputSettings::writeConfig(const Parts &next)
{
    const QString path = LabwcFile::path(u"rc.xml"_s);
    const std::optional<QByteArray> current = LabwcFile::read(path);
    if (!current)
        return false;
    QByteArray text = *current;
    bool readable = true;
    const auto take = [&](const std::optional<QByteArray> &changed) {
        readable = readable && changed.has_value();
        if (changed)
            text = *changed;
    };
    // At the start what was ever chosen, later what has just changed.
    const auto due = [this](bool chosen, bool changed) { return m_started ? changed : chosen; };

    if (due(m_choices.mouseChosen(), next.mouse != m_last.mouse)) {
        take(LabwcFile::withDevice(text, u"non-touch"_s,
                                   {{u"pointerSpeed"_s, next.mouse[0]}, {u"naturalScroll"_s, next.mouse[1]},
                                    {u"leftHanded"_s, next.mouse[2]}, {u"scrollFactor"_s, next.mouse[3]}}));
    }
    if (due(m_choices.touchpadChosen() || m_choices.leftHanded(), next.touchpad != m_last.touchpad)) {
        take(LabwcFile::withDevice(text, u"touchpad"_s,
                                   {{u"tap"_s, next.touchpad[0]}, {u"naturalScroll"_s, next.touchpad[1]},
                                    {u"leftHanded"_s, next.touchpad[2]}}));
    }
    if (due(m_choices.repeatChosen(), next.repeat != m_last.repeat)) {
        take(LabwcFile::withValue(text, u"keyboard"_s, u"repeatRate"_s, next.repeat[0]));
        take(LabwcFile::withValue(text, u"keyboard"_s, u"repeatDelay"_s, next.repeat[1]));
    }
    if (due(m_choices.doubleClickChosen(), next.doubleClick != m_last.doubleClick))
        take(LabwcFile::withValue(text, u"mouse"_s, u"doubleClickTime"_s, next.doubleClick));
    if (!readable) {
        qCWarning(lcControl) << "input: leaving" << path << "as it is: it is not XML";
        return false;
    }
    if (text == *current || !LabwcFile::write(path, text))
        return false;
    qCDebug(lcControl) << "input: the mouse and the keys' repeat in" << path;
    return true;
}

bool InputSettings::writeEnvironment(const Parts &next)
{
    const bool layout = m_started ? next.layouts != m_last.layouts : m_choices.layoutChosen();
    const bool options = m_started ? next.options != m_last.options : m_choices.optionsChosen();
    if (!layout && !options)
        return false;
    const QString path = LabwcFile::path(u"environment"_s);
    const std::optional<QByteArray> current = LabwcFile::read(path);
    if (!current)
        return false;
    QByteArray text = *current;

    QStringList layouts = next.layouts;
    const bool withEnglish = layouts.size() == 1 && !KeyboardLayouts::typesLatin(layouts.first());
    if (withEnglish)
        layouts << english;
    if (layout && !layouts.isEmpty()) {
        QStringList names;
        QStringList variants;
        for (const QString &id : std::as_const(layouts)) {
            names << id.section(u'+', 0, 0);
            variants << id.section(u'+', 1);
        }
        text = LabwcFile::withVariable(text, layoutVariable, names.join(u',').toUtf8());
        text = LabwcFile::withVariable(text, variantVariable, variants.join(u',').toUtf8());
    }

    // Until options were chosen, those of the file or the system.
    QStringList all = next.options;
    const QString written = LabwcFile::variable(text, optionsVariable);
    if (!m_choices.optionsChosen())
        all = written.isEmpty() ? m_systemOptions : written.split(u',', Qt::SkipEmptyParts);
    else
        all = withoutOurs(m_systemOptions) + all;
    all.removeDuplicates();
    if (!next.options.contains(switchLayout))
        all.removeAll(switchLayout);
    if (withEnglish && !all.contains(switchLayout))
        all << switchLayout;
    if (options || withEnglish || !written.isEmpty())
        text = LabwcFile::withVariable(text, optionsVariable, all.join(u',').toUtf8());

    if (text == *current || !LabwcFile::write(path, text))
        return false;
    qCDebug(lcControl).noquote() << "input: layout" << layouts.join(u',') << "options" << all.join(u',') << "in"
                                 << path;
    return true;
}
