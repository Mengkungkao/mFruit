#include "typingrule.h"

#include <QGuiApplication>
#include <QInputMethodQueryEvent>
#include <QScopedValueRollback>

#include <QtGui/private/qguiapplication_p.h>
#include <QtWaylandClient/private/qwaylanddisplay_p.h>
#include <QtWaylandClient/private/qwaylandinputdevice_p.h>
#include <QtWaylandClient/private/qwaylandintegration_p.h>
#include <QtWaylandClient/private/qwaylandtextinputv3_p.h>

namespace {
// Qt's own, or null.
QtWaylandClient::QWaylandTextInputv3 *textInput()
{
    auto *integration = dynamic_cast<QtWaylandClient::QWaylandIntegration *>(
        QGuiApplicationPrivate::platformIntegration());
    QtWaylandClient::QWaylandDisplay *display = integration ? integration->display() : nullptr;
    // With this one, it is what Qt uses.
    if (!display || !display->textInputManagerv3() || !display->defaultInputDevice())
        return nullptr;
    return static_cast<QtWaylandClient::QWaylandTextInputv3 *>(display->defaultInputDevice()->textInput());
}
} // namespace

void TypingRule::install()
{
    static bool installed = false;
    if (installed || !QGuiApplication::platformName().startsWith(QLatin1String("wayland")))
        return;
    installed = true;
    new TypingRule(qGuiApp);
}

TypingRule::TypingRule(QObject *parent)
    : QObject(parent)
{
    qGuiApp->installEventFilter(this);
    connect(qGuiApp, &QGuiApplication::focusObjectChanged, this, &TypingRule::focusChanged);
}

bool TypingRule::isField(QObject *object)
{
    const QScopedValueRollback asking(m_asking, true);
    QInputMethodQueryEvent query(Qt::ImEnabled);
    QCoreApplication::sendEvent(object, &query);
    return query.value(Qt::ImEnabled).toBool();
}

// Qt asks what has the keyboard about its text, and then tells the compositor:
// in between, what it said before is taken back, so the compositor never
// hears it.
bool TypingRule::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() != QEvent::InputMethodQuery || m_asking || object != QGuiApplication::focusObject())
        return false;
    // Only whether it is a text field: nothing is told after that.
    if (static_cast<QInputMethodQueryEvent *>(event)->queries() == Qt::ImEnabled || isField(object))
        return false;
    if (auto *input = textInput()) {
        zwp_text_input_v3_disable(input->object());
        input->commit();
        m_takenBack = true;
    }
    return false;
}

void TypingRule::focusChanged(QObject *object)
{
    auto *input = textInput();
    if (!input || !object)
        return;
    if (!isField(object)) {
        zwp_text_input_v3_disable(input->object());
        input->commit();
        m_takenBack = true;
    } else if (m_takenBack) {
        m_takenBack = false;
        zwp_text_input_v3_enable(input->object());
        input->updateState(Qt::ImQueryAll, QtWaylandClient::QWaylandTextInputInterface::update_state_enter);
    }
}
