#include "settingswindow.h"

#include "logging.h"

SettingsWindow::SettingsWindow(QWindow *window, QObject *parent)
    : QObject(parent)
    , m_window(window)
{
    // The keyboard was there for another window first.
    connect(window, &QWindow::activeChanged, this, &SettingsWindow::makeRoom);
}

void SettingsWindow::setKeyboardShown(bool shown)
{
    m_keyboardShown = shown;
    if (shown) {
        makeRoom();
        return;
    }
    const QSize before = m_beforeKeyboard;
    m_beforeKeyboard = {};
    // A person may have given it a size of its own meanwhile.
    if (before.isEmpty() || !m_window || !m_window->windowStates().testFlag(Qt::WindowMaximized))
        return;
    m_window->showNormal();
    m_window->resize(before);
}

void SettingsWindow::makeRoom()
{
    if (!m_keyboardShown || !m_window || !m_window->isVisible() || !m_window->isActive()
        || !m_beforeKeyboard.isEmpty() || m_window->windowStates() != Qt::WindowNoState)
        return;
    qCDebug(lcSettings, "window: makes room for the on-screen keyboard");
    m_beforeKeyboard = m_window->size();
    m_window->showMaximized();
}

QSize SettingsWindow::openingSize(const QSize &screen)
{
    // Below this, what the status bar and the title bar leave is no more
    // than a page needs.
    if (screen.width() < 800 || screen.height() < 640)
        return {};
    // The list and a page beside it, when there is room (SettingsView). A
    // page is a column of rows: past this width their two ends are only
    // further apart. Three quarters of the height, in the middle, leaves the
    // dock in sight.
    return {qBound(640, screen.width() * 3 / 4, 980), qMin(screen.height() * 3 / 4, 860)};
}

void SettingsWindow::open()
{
    if (!m_window)
        return;
    connect(m_window, &QWindow::screenChanged, this, &SettingsWindow::follow);
    follow(m_window->screen());
    open(m_screen ? m_screen->size() : QSize());
}

void SettingsWindow::open(const QSize &screen)
{
    if (!m_window)
        return;
    m_given = openingSize(screen);
    m_filling = m_given.isEmpty();
    if (m_filling) {
        qCDebug(lcSettings, "window: fills a screen of %d × %d", screen.width(), screen.height());
        m_window->showMaximized();
        return;
    }
    qCDebug(lcSettings, "window: %d × %d on a screen of %d × %d", m_given.width(), m_given.height(), screen.width(),
            screen.height());
    m_window->resize(m_given);
    m_window->show();
}

void SettingsWindow::fit(const QSize &screen)
{
    if (!m_window || screen.isEmpty())
        return;
    const bool maximised = m_window->windowStates().testFlag(Qt::WindowMaximized);
    const QSize size = openingSize(screen);
    if (maximised && !m_beforeKeyboard.isEmpty()) {
        // For the keyboard: it is the size to go back to that changes.
        if (size.isEmpty()) {
            m_beforeKeyboard = {};
            m_filling = true;
            return;
        }
        if (m_beforeKeyboard == m_given)
            m_beforeKeyboard = size;
        else
            m_beforeKeyboard = m_beforeKeyboard.boundedTo(size);
        m_given = size;
        return;
    }
    if (maximised && !m_filling)
        return; // by a person
    if (size.isEmpty()) {
        if (!maximised) {
            qCDebug(lcSettings, "window: fills a screen of %d × %d", screen.width(), screen.height());
            m_filling = true;
            m_window->showMaximized();
        }
        return;
    }
    const bool asGiven = m_filling || m_window->size() == m_given;
    if (maximised)
        m_window->showNormal();
    m_filling = false;
    const QSize wanted = asGiven ? size : m_window->size().boundedTo(size);
    if (asGiven)
        m_given = size;
    if (wanted == m_window->size())
        return;
    qCDebug(lcSettings, "window: %d × %d on a screen of %d × %d", wanted.width(), wanted.height(), screen.width(),
            screen.height());
    m_window->resize(wanted);
}

void SettingsWindow::follow(QScreen *screen)
{
    if (screen == m_screen)
        return;
    if (m_screen)
        disconnect(m_screen, nullptr, this, nullptr);
    const bool moved = m_screen != nullptr;
    m_screen = screen;
    if (!screen)
        return;
    connect(screen, &QScreen::geometryChanged, this, [this](const QRect &geometry) { fit(geometry.size()); });
    if (moved)
        fit(screen->size());
}
