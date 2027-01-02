#include "displayserver.h"

#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QDeadlineTimer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <algorithm>
#include <cstring>
#include <limits>
#include <optional>
#include <poll.h>
#include <vector>

#include "wlr-output-management-unstable-v1-client-protocol.h"

using namespace Qt::StringLiterals;
using DisplayLogic::Mode;
using DisplayLogic::Screen;
using DisplayLogic::Setting;

namespace {

// The newest version of the protocol this knows.
constexpr uint32_t newestVersion = 4;
// How often a change is sent again when the screens change under it.
constexpr int tries = 5;
// How long the program waits for the compositor as it closes, in ms.
constexpr int patience = 2000;
// How long after the last word about the screens it is clear where they
// stand, in ms: kanshi answers a new one at once.
constexpr int settling = 300;

const QString arrangementName = u"arrangement"_s;
const QStringList sideNames = {u"left"_s, u"right"_s, u"above"_s, u"below"_s};
const QStringList settingNames = {u"resolution"_s, u"refresh"_s, u"scale"_s, u"rotation"_s};

std::optional<Setting> settingCalled(const QString &name)
{
    const qsizetype index = settingNames.indexOf(name);
    return index < 0 ? std::nullopt : std::optional(Setting(index));
}

const Screen *find(const QList<Screen> &screens, const QString &name)
{
    const auto screen = std::find_if(screens.cbegin(), screens.cend(), [&](const Screen &s) { return s.name == name; });
    return screen == screens.cend() ? nullptr : &*screen;
}

QList<Screen> thoseOn(const QList<Screen> &screens)
{
    QList<Screen> on;
    std::copy_if(screens.cbegin(), screens.cend(), std::back_inserter(on), [](const Screen &s) { return s.enabled; });
    return on;
}

} // namespace

// The connection to the compositor and what it holds: its heads (screens)
// and their modes, as they are described, before "done" says that is all.
struct DisplayWire {
    struct Head;
    struct ModeObject {
        Head *head = nullptr;
        zwlr_output_mode_v1 *proxy = nullptr;
        Mode mode;
    };
    struct Head {
        DisplayWire *wire = nullptr;
        zwlr_output_head_v1 *proxy = nullptr;
        Screen screen;
        std::vector<std::unique_ptr<ModeObject>> modes;
        ModeObject *current = nullptr;
    };

    explicit DisplayWire(DisplayServer *owner)
        : owner(owner)
    {
    }
    ~DisplayWire();
    DisplayWire(const DisplayWire &) = delete;
    DisplayWire &operator=(const DisplayWire &) = delete;

    // False if there is no compositor.
    bool connect();
    // What has come is read, and acted on; false if the connection is gone.
    bool read();
    // The same, waiting until condition holds or the deadline is over.
    template<typename Condition>
    bool wait(Condition condition, const QDeadlineTimer &deadline);
    QList<Screen> screens() const;
    // Asks for these; owner->answered() has the answer.
    void send(const QList<Screen> &screens);
    // Sends them again if the screens have changed since; or when they do.
    void sendAgain();
    // Whether they stand where they were sent.
    bool inPlace() const;
    void answered(bool applied);
    void forget(Head *head);
    void forget(ModeObject *mode);

    DisplayServer *owner;
    wl_display *display = nullptr;
    wl_registry *registry = nullptr;
    zwlr_output_manager_v1 *manager = nullptr;
    std::unique_ptr<QSocketNotifier> notifier;
    std::vector<std::unique_ptr<Head>> heads;
    uint32_t serial = 0;
    bool described = false;

    // The change on its way.
    zwlr_output_configuration_v1 *configuration = nullptr;
    QList<Screen> sent;
    uint32_t sentWith = 0;
    int sentTimes = 0;
    bool waitingForDone = false;
};

namespace {

const zwlr_output_mode_v1_listener modeListener = {
    .size =
        [](void *data, zwlr_output_mode_v1 *, int32_t width, int32_t height) {
            auto *mode = static_cast<DisplayWire::ModeObject *>(data);
            mode->mode.width = width;
            mode->mode.height = height;
        },
    .refresh = [](void *data, zwlr_output_mode_v1 *,
                  int32_t refresh) { static_cast<DisplayWire::ModeObject *>(data)->mode.refresh = refresh; },
    .preferred = [](void *data, zwlr_output_mode_v1 *) { static_cast<DisplayWire::ModeObject *>(data)->mode.preferred = true; },
    .finished =
        [](void *data, zwlr_output_mode_v1 *) {
            auto *mode = static_cast<DisplayWire::ModeObject *>(data);
            mode->head->wire->forget(mode);
        },
};

Screen &screenOf(void *head)
{
    return static_cast<DisplayWire::Head *>(head)->screen;
}

const zwlr_output_head_v1_listener headListener = {
    .name = [](void *data, zwlr_output_head_v1 *, const char *name) { screenOf(data).name = QString::fromUtf8(name); },
    // What wlroots says of a screen without a plug.
    .description =
        [](void *data, zwlr_output_head_v1 *, const char *description) {
            screenOf(data).isVirtual = QByteArrayView(description).startsWith("Headless output");
        },
    .physical_size = [](void *, zwlr_output_head_v1 *, int32_t, int32_t) {},
    .mode =
        [](void *data, zwlr_output_head_v1 *, zwlr_output_mode_v1 *proxy) {
            auto *head = static_cast<DisplayWire::Head *>(data);
            auto mode = std::make_unique<DisplayWire::ModeObject>();
            mode->head = head;
            mode->proxy = proxy;
            zwlr_output_mode_v1_add_listener(proxy, &modeListener, mode.get());
            head->modes.push_back(std::move(mode));
        },
    .enabled = [](void *data, zwlr_output_head_v1 *, int32_t enabled) { screenOf(data).enabled = enabled != 0; },
    .current_mode =
        [](void *data, zwlr_output_head_v1 *, zwlr_output_mode_v1 *proxy) {
            auto *head = static_cast<DisplayWire::Head *>(data);
            for (const auto &mode : head->modes) {
                if (mode->proxy == proxy)
                    head->current = mode.get();
            }
        },
    .position =
        [](void *data, zwlr_output_head_v1 *, int32_t x, int32_t y) {
            screenOf(data).x = x;
            screenOf(data).y = y;
        },
    .transform = [](void *data, zwlr_output_head_v1 *, int32_t transform) { screenOf(data).transform = transform; },
    .scale = [](void *data, zwlr_output_head_v1 *, wl_fixed_t scale) { screenOf(data).scale = wl_fixed_to_double(scale); },
    .finished =
        [](void *data, zwlr_output_head_v1 *) {
            auto *head = static_cast<DisplayWire::Head *>(data);
            head->wire->forget(head);
        },
    .make = [](void *data, zwlr_output_head_v1 *, const char *make) { screenOf(data).make = QString::fromUtf8(make); },
    .model = [](void *data, zwlr_output_head_v1 *, const char *model) { screenOf(data).model = QString::fromUtf8(model); },
    .serial_number = [](void *data, zwlr_output_head_v1 *,
                        const char *serial) { screenOf(data).serial = QString::fromUtf8(serial); },
    .adaptive_sync = [](void *, zwlr_output_head_v1 *, uint32_t) {},
};

} // namespace

// The manager's listener needs what is private to DisplayServer, through
// DisplayWire.
struct ManagerListener {
    static void head(void *data, zwlr_output_manager_v1 *, zwlr_output_head_v1 *proxy)
    {
        auto *wire = static_cast<DisplayWire *>(data);
        auto head = std::make_unique<DisplayWire::Head>();
        head->wire = wire;
        head->proxy = proxy;
        zwlr_output_head_v1_add_listener(proxy, &headListener, head.get());
        wire->heads.push_back(std::move(head));
    }
    static void done(void *data, zwlr_output_manager_v1 *, uint32_t serial);
    static void finished(void *, zwlr_output_manager_v1 *) {}
};

namespace {

const zwlr_output_manager_v1_listener managerListener = {
    .head = ManagerListener::head,
    .done = ManagerListener::done,
    .finished = ManagerListener::finished,
};

const wl_registry_listener registryListener = {
    .global =
        [](void *data, wl_registry *registry, uint32_t name, const char *interface, uint32_t version) {
            auto *wire = static_cast<DisplayWire *>(data);
            if (wire->manager != nullptr || std::strcmp(interface, zwlr_output_manager_v1_interface.name) != 0)
                return;
            wire->manager = static_cast<zwlr_output_manager_v1 *>(wl_registry_bind(
                registry, name, &zwlr_output_manager_v1_interface, std::min(version, newestVersion)));
            zwlr_output_manager_v1_add_listener(wire->manager, &managerListener, wire);
        },
    .global_remove = [](void *, wl_registry *, uint32_t) {},
};

const zwlr_output_configuration_v1_listener configurationListener = {
    .succeeded = [](void *data, zwlr_output_configuration_v1 *) { static_cast<DisplayWire *>(data)->answered(true); },
    .failed = [](void *data, zwlr_output_configuration_v1 *) { static_cast<DisplayWire *>(data)->answered(false); },
    .cancelled = [](void *data, zwlr_output_configuration_v1 *) { static_cast<DisplayWire *>(data)->sendAgain(); },
};

} // namespace

DisplayWire::~DisplayWire()
{
    notifier.reset();
    if (display == nullptr)
        return;
    if (configuration != nullptr)
        zwlr_output_configuration_v1_destroy(configuration);
    while (!heads.empty())
        forget(heads.back().get());
    if (manager != nullptr)
        zwlr_output_manager_v1_destroy(manager);
    if (registry != nullptr)
        wl_registry_destroy(registry);
    wl_display_disconnect(display);
}

bool DisplayWire::connect()
{
    display = wl_display_connect(nullptr);
    if (display == nullptr)
        return false;
    registry = wl_display_get_registry(display);
    wl_registry_add_listener(registry, &registryListener, this);
    wl_display_flush(display);
    notifier = std::make_unique<QSocketNotifier>(wl_display_get_fd(display), QSocketNotifier::Read);
    return true;
}

bool DisplayWire::read()
{
    while (wl_display_prepare_read(display) != 0) {
        if (wl_display_dispatch_pending(display) < 0)
            return false;
    }
    wl_display_flush(display);
    if (wl_display_read_events(display) < 0 || wl_display_dispatch_pending(display) < 0)
        return false;
    wl_display_flush(display);
    return true;
}

template<typename Condition>
bool DisplayWire::wait(Condition condition, const QDeadlineTimer &deadline)
{
    while (!condition()) {
        wl_display_flush(display);
        pollfd ready = {.fd = wl_display_get_fd(display), .events = POLLIN, .revents = 0};
        // Nothing is left unread in the queue here: read() empties it.
        if (deadline.hasExpired() || poll(&ready, 1, int(deadline.remainingTime())) <= 0 || !read())
            return false;
    }
    return true;
}

void DisplayWire::forget(ModeObject *mode)
{
    if (mode->head->current == mode)
        mode->head->current = nullptr;
    if (zwlr_output_mode_v1_get_version(mode->proxy) >= ZWLR_OUTPUT_MODE_V1_RELEASE_SINCE_VERSION)
        zwlr_output_mode_v1_release(mode->proxy);
    else
        zwlr_output_mode_v1_destroy(mode->proxy);
    std::erase_if(mode->head->modes, [&](const auto &m) { return m.get() == mode; });
}

void DisplayWire::forget(Head *head)
{
    // Before its modes: wlroots takes for granted that whoever knows a screen
    // knows its mode, and ends the session if not.
    if (zwlr_output_head_v1_get_version(head->proxy) >= ZWLR_OUTPUT_HEAD_V1_RELEASE_SINCE_VERSION)
        zwlr_output_head_v1_release(head->proxy);
    else
        zwlr_output_head_v1_destroy(head->proxy);
    while (!head->modes.empty())
        forget(head->modes.back().get());
    std::erase_if(heads, [&](const auto &h) { return h.get() == head; });
}

QList<Screen> DisplayWire::screens() const
{
    QList<Screen> list;
    for (const auto &head : heads) {
        Screen screen = head->screen;
        for (const auto &mode : head->modes)
            screen.modes << mode->mode;
        if (head->current != nullptr)
            screen.mode = head->current->mode;
        // One that is on and says nothing of its size cannot be set.
        if (screen.enabled && screen.mode.width <= 0)
            continue;
        list << screen;
    }
    std::sort(list.begin(), list.end(), [](const Screen &a, const Screen &b) { return a.name < b.name; });
    return list;
}

void DisplayWire::send(const QList<Screen> &screens)
{
    sent = screens;
    sentWith = serial;
    ++sentTimes;
    waitingForDone = false;
    configuration = zwlr_output_manager_v1_create_configuration(manager, serial);
    zwlr_output_configuration_v1_add_listener(configuration, &configurationListener, this);
    // Those that move come last. labwc takes the last first, and leaves one
    // alone that is where it should be; but if it chose that place itself, it
    // moves it aside for the next one it puts somewhere.
    std::vector<Head *> order;
    for (const auto &head : heads)
        order.push_back(head.get());
    std::stable_partition(order.begin(), order.end(), [&](const Head *head) {
        const Screen *screen = find(screens, head->screen.name);
        return screen == nullptr || (screen->x == head->screen.x && screen->y == head->screen.y);
    });
    // Each screen there is has to be in it.
    for (const Head *head : order) {
        const Screen *screen = find(screens, head->screen.name);
        if (!(screen == nullptr ? head->screen.enabled : screen->enabled)) {
            zwlr_output_configuration_v1_disable_head(configuration, head->proxy);
            continue;
        }
        zwlr_output_configuration_head_v1 *set = zwlr_output_configuration_v1_enable_head(configuration, head->proxy);
        // One that came meanwhile stays as it is.
        if (screen != nullptr) {
            const auto mode = std::find_if(head->modes.cbegin(), head->modes.cend(),
                                           [&](const auto &m) { return m->mode == screen->mode; });
            if (mode != head->modes.cend())
                zwlr_output_configuration_head_v1_set_mode(set, (*mode)->proxy);
            zwlr_output_configuration_head_v1_set_position(set, screen->x, screen->y);
            zwlr_output_configuration_head_v1_set_transform(set, screen->transform);
            zwlr_output_configuration_head_v1_set_scale(set, wl_fixed_from_double(screen->scale));
        }
        zwlr_output_configuration_head_v1_destroy(set);
    }
    zwlr_output_configuration_v1_apply(configuration);
    wl_display_flush(display);
}

void DisplayWire::sendAgain()
{
    zwlr_output_configuration_v1_destroy(configuration);
    configuration = nullptr;
    if (sentTimes >= tries) {
        answered(false);
    } else if (serial != sentWith) {
        send(sent);
    } else {
        waitingForDone = true;
    }
}

bool DisplayWire::inPlace() const
{
    return std::all_of(heads.cbegin(), heads.cend(), [&](const auto &head) {
        const Screen *screen = find(sent, head->screen.name);
        return screen == nullptr || !screen->enabled || (screen->x == head->screen.x && screen->y == head->screen.y);
    });
}

void DisplayWire::answered(bool applied)
{
    if (configuration != nullptr)
        zwlr_output_configuration_v1_destroy(configuration);
    configuration = nullptr;
    // It has said by now where they are.
    if (applied && !inPlace()) {
        if (sentTimes < tries) {
            send(sent);
            return;
        }
        applied = false;
    }
    sentTimes = 0;
    owner->answered(applied);
}

void ManagerListener::done(void *data, zwlr_output_manager_v1 *, uint32_t serial)
{
    auto *wire = static_cast<DisplayWire *>(data);
    wire->serial = serial;
    wire->described = true;
    if (wire->waitingForDone)
        wire->send(wire->sent);
    wire->owner->read();
}

// Screens --------------------------------------------------------------------

int Screens::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant Screens::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Screen &screen = m_rows[index.row()];
    switch (role) {
    case NameRole:
        return screen.name;
    case TitleRole:
        return DisplayLogic::title(screen, m_rows);
    case ResolutionRole:
        return text(screen, Setting::Resolution);
    case RefreshRole:
        return text(screen, Setting::Refresh);
    case ScaleRole:
        return text(screen, Setting::Scale);
    case RotationRole:
        return text(screen, Setting::Rotation);
    case ChoicesRole: {
        QVariantList counts;
        for (qsizetype setting = 0; setting < settingNames.size(); ++setting)
            counts << int(DisplayLogic::choices(m_rows, screen, Setting(setting)).size());
        return counts;
    }
    }
    return {};
}

QHash<int, QByteArray> Screens::roleNames() const
{
    return {{NameRole, "name"},   {TitleRole, "title"},       {ResolutionRole, "resolution"}, {RefreshRole, "refresh"},
            {ScaleRole, "scale"}, {RotationRole, "rotation"}, {ChoicesRole, "choices"}};
}

void Screens::update(const QList<Screen> &rows)
{
    const qsizetype before = m_rows.size();
    bool others = false;
    bool changed = false;
    for (qsizetype i = m_rows.size() - 1; i >= 0; --i) {
        if (find(rows, m_rows[i].name) == nullptr) {
            beginRemoveRows({}, int(i), int(i));
            m_rows.removeAt(i);
            endRemoveRows();
            others = true;
        }
    }
    // Both are in the order of the names.
    for (qsizetype i = 0; i < rows.size(); ++i) {
        if (i < m_rows.size() && m_rows[i].name == rows[i].name) {
            if (!(m_rows[i] == rows[i])) {
                m_rows[i] = rows[i];
                Q_EMIT dataChanged(index(int(i)), index(int(i)));
                changed = true;
            }
        } else {
            beginInsertRows({}, int(i), int(i));
            m_rows.insert(i, rows[i]);
            endInsertRows();
            others = true;
        }
    }
    // A title says which one it is when there is another like it, and two
    // that show the same have the choices they share.
    if ((others || changed) && m_rows.size() > 1)
        Q_EMIT dataChanged(index(0), index(int(m_rows.size()) - 1), {TitleRole, ChoicesRole});
    else if (others && !m_rows.isEmpty())
        Q_EMIT dataChanged(index(0), index(0), {TitleRole, ChoicesRole});
    if (m_rows.size() != before)
        Q_EMIT countChanged();
}

// DisplayServer --------------------------------------------------------------

DisplayServer::DisplayServer(const QLoggingCategory &log, QObject *parent)
    : QObject(parent)
    , m_log(log)
    , m_wire(std::make_unique<DisplayWire>(this))
    , m_model(new Screens(this))
{
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &DisplayServer::tick);
    m_noneOn.setSingleShot(true);
    connect(&m_noneOn, &QTimer::timeout, this, &DisplayServer::turnOneOn);
    m_settled.setSingleShot(true);
    m_settled.setInterval(settling);
    connect(&m_settled, &QTimer::timeout, this, &DisplayServer::putBack);
    // The folder, as the file is a new one each time.
    const QString folder = QFileInfo(mainPath()).path();
    QDir().mkpath(folder);
    m_folder.addPath(folder);
    connect(&m_folder, &QFileSystemWatcher::directoryChanged, this, &DisplayServer::readMain);
    readMain();
    if (!m_wire->connect()) {
        m_wire.reset();
        return;
    }
    connect(m_wire->notifier.get(), &QSocketNotifier::activated, this, [this] {
        if (!m_wire->read())
            lost();
    });
}

DisplayServer::~DisplayServer()
{
    // Nobody is left to answer: what was only tried goes back, and the program
    // waits for that, but not for a compositor that does not answer.
    blockSignals(true);
    const QDeadlineTimer deadline(patience);
    const auto idle = [this] { return m_applying == Purpose::None; };
    if (m_wire && m_wire->wait(idle, deadline) && m_asking) {
        goBack();
        m_wire->wait(idle, deadline);
    }
}

bool DisplayServer::waitForScreens(int patience)
{
    if (!m_wire)
        return false;
    return m_wire->wait([this] { return m_available; }, QDeadlineTimer(patience));
}

void DisplayServer::setCaretaker(bool caretaker)
{
    if (caretaker == m_caretaker)
        return;
    m_caretaker = caretaker;
    Q_EMIT caretakerChanged();
}

QString DisplayServer::path()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/mfruitos/displays.conf"_s;
}

QString DisplayServer::mainPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/mfruitos/main-screen"_s;
}

QString DisplayServer::summary() const
{
    const QList<Screen> on = thoseOn(m_screens);
    if (on.isEmpty())
        return {};
    if (arrangement() == u"duplicate"_s)
        return u"Duplicate"_s;
    return on.size() == 1 ? text(on.first(), Setting::Resolution) : u"%1 screens"_s.arg(on.size());
}

QVariantList DisplayServer::choices(const QString &screen, const QString &setting) const
{
    const Screen *found = find(m_screens, screen);
    const std::optional<Setting> which = settingCalled(setting);
    if (found == nullptr || !found->enabled || !which)
        return {};
    QVariantList list;
    for (const DisplayLogic::Choice &choice : DisplayLogic::choices(m_screens, *found, *which)) {
        list << QVariantMap{{u"value"_s, choice.value},
                            {u"text"_s, choice.text},
                            {u"detail"_s, choice.detail},
                            {u"current"_s, choice.current}};
    }
    return list;
}

QVariantList DisplayServer::arrangements() const
{
    QVariantList list;
    for (const DisplayLogic::Arrangement &arrangement : DisplayLogic::arrangements(m_screens)) {
        list << QVariantMap{{u"value"_s, arrangement.value},
                            {u"text"_s, arrangement.text},
                            {u"detail"_s, arrangement.detail},
                            {u"current"_s, arrangement.current},
                            {u"possible"_s, arrangement.possible}};
    }
    return list;
}

QVariantList DisplayServer::layout() const
{
    const QString main = mainScreen();
    QVariantList list;
    for (const Screen &screen : thoseOn(m_screens)) {
        const QSize size = DisplayLogic::size(screen);
        list << QVariantMap{{u"name"_s, screen.name},
                            {u"title"_s, DisplayLogic::title(screen, m_screens)},
                            {u"x"_s, screen.x},
                            {u"y"_s, screen.y},
                            {u"width"_s, size.width()},
                            {u"height"_s, size.height()},
                            {u"main"_s, screen.name == main}};
    }
    return list;
}

QVariantList DisplayServer::shapes() const
{
    if (m_screens.size() < 2)
        return {};
    QVariantList list;
    for (const Screen &screen : DisplayLogic::arranged(m_screens, u"extend"_s, mainScreen(), savedText())) {
        const QSize size = DisplayLogic::size(screen);
        list << QVariantMap{{u"x"_s, screen.x},
                            {u"y"_s, screen.y},
                            {u"width"_s, size.width()},
                            {u"height"_s, size.height()},
                            {u"builtIn"_s, DisplayLogic::isBuiltIn(screen)}};
    }
    return list;
}

bool DisplayServer::ready() const
{
    return m_available && !m_asking && m_applying == Purpose::None;
}

void DisplayServer::choose(const QString &screen, const QString &setting, const QString &value)
{
    const Screen *before = find(m_screens, screen);
    const std::optional<Setting> which = settingCalled(setting);
    if (!ready() || before == nullptr || !before->enabled || !which)
        return;
    const QList<Screen> after = DisplayLogic::change(m_screens, screen, *which, value);
    if (after == m_screens)
        return;
    qCInfo(m_log).noquote() << "display:" << setting << "of" << screen << "to" << value;
    change(after, screen, setting, DisplayLogic::needsAnswer(*before, *find(after, screen)));
}

void DisplayServer::arrange(const QString &arrangement)
{
    if (!ready() || arrangement == this->arrangement())
        return;
    const QList<Screen> after = DisplayLogic::arranged(m_screens, arrangement, mainScreen(), savedText());
    if (after == m_screens)
        return;
    qCInfo(m_log).noquote() << "display: arranging" << arrangement;
    // Whoever sees the question sees the screen that is left.
    change(after, QString(), arrangementName, true);
}

void DisplayServer::place(const QString &screen, int x, int y)
{
    if (!ready() || arrangement() != u"extend"_s)
        return;
    const QList<Screen> after = DisplayLogic::placed(m_screens, screen, {x, y});
    if (after == m_screens)
        return;
    qCInfo(m_log).noquote() << "display: moving" << screen;
    change(after, screen, arrangementName, false);
}

void DisplayServer::placeBeside(const QString &screen, const QString &side)
{
    const qsizetype which = sideNames.indexOf(side);
    if (!ready() || which < 0 || arrangement() != u"extend"_s)
        return;
    const QList<Screen> after = DisplayLogic::beside(m_screens, screen, DisplayLogic::Side(which));
    if (after == m_screens)
        return;
    qCInfo(m_log).noquote() << "display: moving" << screen << side;
    change(after, screen, arrangementName, false);
}

void DisplayServer::setMainScreen(const QString &screen)
{
    const Screen *found = find(m_screens, screen);
    if (found == nullptr || !found->enabled || screen == mainScreen())
        return;
    const QString text = DisplayLogic::mainText(m_screens, screen);
    QSaveFile file(mainPath());
    if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit()) {
        qCWarning(m_log).noquote() << "display: cannot write" << mainPath() << file.errorString();
        Q_EMIT failed(u"The main screen could not be saved."_s);
        return;
    }
    qCInfo(m_log).noquote() << "display: the main screen is" << screen;
    m_main = text;
    Q_EMIT changed();
}

void DisplayServer::readMain()
{
    QFile file(mainPath());
    // A name, not more; whatever else is in there.
    const QString text = file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.read(1000)) : QString();
    if (std::exchange(m_main, text) != text)
        Q_EMIT changed();
}

// Some screens are connected, and still none is on.
void DisplayServer::turnOneOn()
{
    if (m_screens.isEmpty() || !thoseOn(m_screens).isEmpty() || m_applying != Purpose::None)
        return;
    qCInfo(m_log) << "display: no screen is on: turning on what is connected";
    const QString text = savedText();
    apply(DisplayLogic::allOn(m_screens, text), Purpose::TurnOn);
}

// Others came, kanshi gave them the settings that were kept, and labwc moved
// one aside for another.
void DisplayServer::putBack()
{
    if (!ready())
        return;
    const std::optional<QList<Screen>> places = DisplayLogic::savedPlaces(m_screens, savedText());
    if (!places)
        return;
    m_othersCame = false;
    if (*places == m_screens)
        return;
    qCInfo(m_log) << "display: back to their places";
    apply(*places, Purpose::PutBack);
}

void DisplayServer::change(const QList<Screen> &screens, const QString &screen, const QString &about, bool ask)
{
    m_changing = screen;
    m_askingAbout = about;
    m_needsAnswer = ask;
    m_before = m_screens;
    apply(screens, Purpose::Change);
}

void DisplayServer::apply(const QList<Screen> &screens, Purpose purpose)
{
    m_applying = purpose;
    m_wanted = screens;
    m_wire->send(screens);
}

void DisplayServer::answered(bool applied)
{
    const Purpose purpose = std::exchange(m_applying, Purpose::None);
    if (purpose == Purpose::GoBack) {
        qCInfo(m_log) << (applied ? "display: back to how it was" : "display: could not go back");
        if (!applied)
            Q_EMIT failed(u"The screen could not be set back. Log out to get the old setting back."_s);
        return;
    }
    if (purpose == Purpose::TurnOn) {
        if (!applied)
            qCWarning(m_log) << "display: no screen could be turned on";
        return;
    }
    if (purpose == Purpose::PutBack) {
        if (!applied)
            qCWarning(m_log) << "display: the screens did not go to their places";
        return;
    }
    if (!applied) {
        qCWarning(m_log) << "display: the compositor refused";
        // Some of the screens may have changed before one did not.
        if (m_screens != m_before)
            apply(m_before, Purpose::GoBack);
        Q_EMIT failed(m_askingAbout == arrangementName
                          ? u"The screens did not accept that. They stay as they were."_s
                          : u"The screen did not accept that setting. It stays as it was."_s);
    } else if (m_needsAnswer) {
        ask();
    } else {
        save(m_wanted);
    }
}

void DisplayServer::ask()
{
    qCInfo(m_log).noquote() << "display: asking about" << m_askingAbout;
    m_asking = true;
    m_secondsLeft = m_secondsToAnswer;
    m_timer.start();
    Q_EMIT secondsLeftChanged();
    Q_EMIT askingChanged();
}

void DisplayServer::stopAsking()
{
    if (!m_asking)
        return;
    m_timer.stop();
    m_asking = false;
    Q_EMIT askingChanged();
}

void DisplayServer::tick()
{
    --m_secondsLeft;
    Q_EMIT secondsLeftChanged();
    if (m_secondsLeft <= 0)
        goBack();
}

void DisplayServer::keep()
{
    if (!m_asking)
        return;
    qCInfo(m_log) << "display: kept";
    stopAsking();
    save(m_wanted);
}

void DisplayServer::goBack()
{
    if (!m_asking)
        return;
    stopAsking();
    apply(m_before, Purpose::GoBack);
}

void DisplayServer::read()
{
    const QList<Screen> screens = DisplayLogic::thatCount(m_wire->screens());
    if (m_available && screens == m_screens)
        return;
    m_available = true;
    m_othersCame = m_othersCame
        || std::any_of(screens.cbegin(), screens.cend(),
                       [&](const Screen &screen) { return find(m_screens, screen.name) == nullptr; });
    m_screens = screens;
    const QList<Screen> on = thoseOn(screens);
    m_model->update(on);
    for (const Screen &screen : on) {
        qCDebug(m_log).noquote() << "display:" << screen.name << text(screen, Setting::Resolution)
                                      << text(screen, Setting::Refresh) << text(screen, Setting::Scale)
                                      << text(screen, Setting::Rotation);
    }
    // What is asked about has been unplugged: nothing to go back to.
    const bool gone = m_changing.isEmpty()
        ? std::any_of(m_before.cbegin(), m_before.cend(),
                      [&](const Screen &screen) { return find(screens, screen.name) == nullptr; })
        : find(on, m_changing) == nullptr;
    if (m_asking && gone)
        stopAsking();
    // One that was turned off, and is still there, is how the person wants
    // it. One that has gone took the desktop along.
    if (!on.isEmpty())
        m_lastOn = on;
    const bool oneWent = std::any_of(m_lastOn.cbegin(), m_lastOn.cend(),
                                     [&](const Screen &screen) { return find(screens, screen.name) == nullptr; });
    if (m_caretaker && on.isEmpty() && !screens.isEmpty() && oneWent)
        m_noneOn.start(m_patience);
    else
        m_noneOn.stop();
    if (m_caretaker && m_othersCame)
        m_settled.start();
    Q_EMIT changed();
}

void DisplayServer::lost()
{
    qCWarning(m_log) << "display: the compositor has gone";
    m_wire.reset();
    m_available = false;
    m_applying = Purpose::None;
    m_screens.clear();
    m_noneOn.stop();
    m_settled.stop();
    m_model->update({});
    stopAsking();
    Q_EMIT changed();
}

QString DisplayServer::savedText() const
{
    QFile file(path());
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// The boot splash and the login screen come before anyone's own settings:
// mfruitos-system keeps how a built-in panel is turned for them. It is only
// asked to change it when it differs, as that may take a password.
void DisplayServer::tellSystem(const QList<Screen> &screens)
{
    const auto panel = std::find_if(screens.cbegin(), screens.cend(), [](const Screen &screen) {
        return screen.enabled && DisplayLogic::isBuiltIn(screen) && screen.transform < 4;
    });
    if (panel == screens.cend() || DisplayLogic::together(screens) == u"duplicate"_s)
        return;
    const QString rotation = QString::number(panel->transform * 90);
    const auto message = [](const QString &method) {
        QDBusMessage call = QDBusMessage::createMethodCall(u"org.mfruitos.System1"_s, u"/org/mfruitos/System1"_s,
                                                           u"org.mfruitos.System1.Settings"_s, method);
        call << u"panelRotation"_s;
        return call;
    };
    auto *reading = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message(u"Get"_s)), this);
    connect(reading, &QDBusPendingCallWatcher::finished, this, [this, message, rotation](QDBusPendingCallWatcher *reading) {
        reading->deleteLater();
        const QDBusPendingReply<QDBusVariant> now = *reading;
        if (now.isError()) {
            qCDebug(m_log).noquote() << "display: the login screen's rotation is not known:" << now.error().message();
            return;
        }
        if (now.value().variant().toString() == rotation)
            return;
        QDBusMessage set = message(u"Set"_s);
        set << QVariant::fromValue(QDBusVariant(rotation));
        set.setInteractiveAuthorizationAllowed(true);
        // No limit: someone may be typing a password.
        auto *setting = new QDBusPendingCallWatcher(
            QDBusConnection::systemBus().asyncCall(set, std::numeric_limits<int>::max()), this);
        connect(setting, &QDBusPendingCallWatcher::finished, this, [this, rotation](QDBusPendingCallWatcher *setting) {
            setting->deleteLater();
            if (!setting->isError()) {
                qCInfo(m_log).noquote() << "display: the login screen is turned too:" << rotation;
                return;
            }
            qCWarning(m_log).noquote() << "display: the login screen stays as it is:" << setting->error().message();
            // Put away, they know.
            if (setting->error().name() != u"org.mfruitos.System1.Error.Cancelled"_s)
                Q_EMIT failed(u"The login screen could not be turned. This screen stays as you set it."_s);
        });
    });
}

void DisplayServer::save(const QList<Screen> &screens)
{
    const QString name = path();
    const QString before = savedText();
    QDir().mkpath(QFileInfo(name).path());
    QSaveFile file(name);
    if (!file.open(QIODevice::WriteOnly) || file.write(DisplayLogic::withProfile(before, screens, m_before).toUtf8()) < 0
        || !file.commit()) {
        qCWarning(m_log).noquote() << "display: cannot write" << name << file.errorString();
        Q_EMIT failed(u"The setting could not be saved. It lasts until you log out."_s);
        return;
    }
    qCInfo(m_log).noquote() << "display: saved in" << name;
    tellSystem(screens);

    // kanshi reads it again; or starts, with the first setting ever saved.
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                                       u"org.freedesktop.systemd1.Manager"_s,
                                                       u"ReloadOrRestartUnit"_s);
    call << u"mfruitos-displays.service"_s << u"replace"_s;
    call.setAutoStartService(false);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *watcher) {
        watcher->deleteLater();
        // It is saved all the same, and there at the next login.
        if (watcher->isError())
            qCWarning(m_log).noquote() << "display: kanshi was not told:" << watcher->error().message();
    });
}
