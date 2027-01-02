#include "windowsettings.h"
#include "labwcfile.h"
#include "logging.h"
#include "sessioncontrol.h"

#include <csignal>

using namespace Qt::StringLiterals;

namespace {

// A context of its own: labwc takes the last rule for a place and a click,
// so what the person has in another for the title bar stays.
QString doubleClickContext(const QString &action)
{
    return u"<context name=\"Title\"><mousebind button=\"Left\" action=\"DoubleClick\">"
           "<action name=\"%1\"/></mousebind></context>"_s.arg(action);
}

// labwc's names; None takes a rule away that came before it.
QString actionFor(const QString &what)
{
    return what == "minimise"_L1 ? u"Iconify"_s : what == "nothing"_L1 ? u"None"_s : u"ToggleMaximize"_s;
}

} // namespace

WindowSettings::WindowSettings(QObject *parent)
    : QObject(parent)
{
    m_settle.setSingleShot(true);
    m_settle.setInterval(settleMs);
    connect(&m_settle, &QTimer::timeout, this, &WindowSettings::apply);
    connect(&m_choices, &DeskChoices::changed, &m_settle, qOverload<>(&QTimer::start));
    // What was chosen while the shell did not run.
    apply();
    m_started = true;
}

std::optional<QByteArray> WindowSettings::withDoubleClick(const QByteArray &rcxml, const QString &what)
{
    const auto ours = [](const QString &, const QString &text) {
        return text == doubleClickContext(u"Iconify"_s) || text == doubleClickContext(u"None"_s)
               || text == doubleClickContext(u"ToggleMaximize"_s);
    };
    return LabwcFile::withChild(rcxml, u"mouse"_s, ours, doubleClickContext(actionFor(what)));
}

std::optional<QByteArray> WindowSettings::withEdgeSplit(const QByteArray &rcxml, bool on)
{
    const auto range = [](const QString &name, const QString &) {
        return name.compare("range"_L1, Qt::CaseInsensitive) == 0;
    };
    // 10 is labwc's own.
    return LabwcFile::withChild(rcxml, u"snapping"_s, range,
                                on ? u"<range inner=\"10\" outer=\"10\"/>"_s : u"<range inner=\"0\" outer=\"0\"/>"_s);
}

void WindowSettings::apply()
{
    const QString doubleClick = m_choices.doubleClick();
    const bool edgeSplit = m_choices.edgeSplit();
    // At the start what was ever chosen, later what has just changed.
    const bool click = m_started ? doubleClick != m_doubleClick : m_choices.doubleClickChosen();
    const bool split = m_started ? edgeSplit != m_edgeSplit : m_choices.edgeSplitChosen();
    m_doubleClick = doubleClick;
    m_edgeSplit = edgeSplit;
    if (!click && !split)
        return;

    const QString path = LabwcFile::path(u"rc.xml"_s);
    const std::optional<QByteArray> current = LabwcFile::read(path);
    if (!current)
        return;
    std::optional<QByteArray> next = current;
    if (click)
        next = withDoubleClick(*next, doubleClick);
    if (split && next)
        next = withEdgeSplit(*next, edgeSplit);
    if (!next) {
        qCWarning(lcControl) << "windows: leaving" << path << "as it is: it is not XML";
        return;
    }
    if (*next == *current || !LabwcFile::write(path, *next))
        return;
    qCDebug(lcControl).noquote() << "windows: a double-click on the title bar:" << doubleClick + u", at the edges:"_s
                                 << (edgeSplit ? "split" : "nothing") << "in" << path;
    SessionControl::signalCompositor(SIGHUP);
}
