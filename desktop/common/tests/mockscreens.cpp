#include "mockscreens.h"
#include "listening.h"

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <cstring>
#include <limits>
#include <memory>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <utility>
#include <vector>

#include "wlr-output-management-unstable-v1-server-protocol.h"
#include <wayland-server-core.h>

using namespace Qt::StringLiterals;

namespace {

struct MockMode {
    int width = 0;
    int height = 0;
    int refresh = 0;
    bool preferred = false;
};

struct MockState {
    bool enabled = true;
    MockMode *mode = nullptr;
    int x = 0;
    int y = 0;
    int transform = 0;
    wl_fixed_t scale = wl_fixed_from_int(1);
};

struct MockHead {
    QString name;
    QStringList identity;
    std::vector<std::unique_ptr<MockMode>> modes;
    MockState state;
    // The compositor chose its place, and may choose another.
    bool automatic = true;
    // One for each client.
    QList<wl_resource *> resources;
    QHash<wl_resource *, MockMode *> modeResources;
};

struct MockConfig {
    ScreensServer *server = nullptr;
    uint32_t serial = 0;
    QHash<MockHead *, MockState> heads;
    // The last one sent is the first, as in wlroots.
    QList<MockHead *> order;
};

struct MockConfigHead {
    MockConfig *config = nullptr;
    MockHead *head = nullptr;
};

} // namespace

// Lives in the thread of its own.
class ScreensServer : public QObject
{
public:
    bool start(const QString &socket, QString *why);
    ~ScreensServer() override;

    MockHead *head(const QString &name) const;
    void introduce(wl_resource *manager, MockHead *head);
    void remove(MockHead *head);
    // Everything about it to every client.
    void sendState(MockHead *head, const MockState &before);
    void sendState(MockHead *head, wl_resource *resource);
    void done();
    void apply(wl_resource *resource);
    // As wlroots does whenever anything changes: those with an automatic
    // place stand side by side, to the right of the others.
    void placeAutomatic();
    void flush()
    {
        if (display != nullptr)
            wl_display_flush_clients(display);
    }

    wl_display *display = nullptr;
    QList<wl_resource *> managers;
    std::vector<std::unique_ptr<MockHead>> heads;
    uint32_t serial = 1;
    int refuse = 0;
    int outdate = 0;
    int applied = 0;
    int pushAside = 0;
    QStringList mistakes;
};

namespace {

template<typename T>
T *data(wl_resource *resource)
{
    return static_cast<T *>(wl_resource_get_user_data(resource));
}

void destroyRequest(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

const struct zwlr_output_mode_v1_interface modeImplementation = {.release = destroyRequest};
const struct zwlr_output_head_v1_interface headImplementation = {.release = destroyRequest};

void configHeadDestroyed(wl_resource *resource)
{
    delete data<MockConfigHead>(resource);
}

MockState *stateOf(wl_resource *resource)
{
    auto *configHead = data<MockConfigHead>(resource);
    return configHead->head == nullptr ? nullptr : &configHead->config->heads[configHead->head];
}

void setMode(wl_client *, wl_resource *resource, wl_resource *mode)
{
    if (MockState *state = stateOf(resource)) {
        MockHead *head = data<MockConfigHead>(resource)->head;
        if (!head->modeResources.contains(mode)) {
            data<MockConfigHead>(resource)->config->server->mistakes << u"mode of another screen"_s;
            wl_resource_post_error(resource, ZWLR_OUTPUT_CONFIGURATION_HEAD_V1_ERROR_INVALID_MODE, "not its mode");
            return;
        }
        state->mode = head->modeResources.value(mode);
    }
}

void setCustomMode(wl_client *, wl_resource *resource, int32_t, int32_t, int32_t)
{
    data<MockConfigHead>(resource)->config->server->mistakes << u"custom mode"_s;
}

void setPosition(wl_client *, wl_resource *resource, int32_t x, int32_t y)
{
    if (MockState *state = stateOf(resource)) {
        state->x = x;
        state->y = y;
    }
}

void setTransform(wl_client *, wl_resource *resource, int32_t transform)
{
    if (MockState *state = stateOf(resource))
        state->transform = transform;
}

void setScale(wl_client *, wl_resource *resource, wl_fixed_t scale)
{
    if (MockState *state = stateOf(resource))
        state->scale = scale;
}

void setAdaptiveSync(wl_client *, wl_resource *, uint32_t)
{
}

const struct zwlr_output_configuration_head_v1_interface configHeadImplementation = {
    .set_mode = setMode,
    .set_custom_mode = setCustomMode,
    .set_position = setPosition,
    .set_transform = setTransform,
    .set_scale = setScale,
    .set_adaptive_sync = setAdaptiveSync,
};

void configDestroyed(wl_resource *resource)
{
    delete data<MockConfig>(resource);
}

void enableHead(wl_client *client, wl_resource *resource, uint32_t id, wl_resource *headResource)
{
    auto *config = data<MockConfig>(resource);
    auto *head = data<MockHead>(headResource);
    if (head != nullptr) {
        if (config->heads.contains(head)) {
            config->server->mistakes << u"screen configured twice"_s;
            wl_resource_post_error(resource, ZWLR_OUTPUT_CONFIGURATION_V1_ERROR_ALREADY_CONFIGURED_HEAD, "twice");
            return;
        }
        config->heads[head] = head->state;
        config->heads[head].enabled = true;
        config->order.prepend(head);
    }
    wl_resource *made = wl_resource_create(client, &zwlr_output_configuration_head_v1_interface,
                                           wl_resource_get_version(resource), id);
    wl_resource_set_implementation(made, &configHeadImplementation, new MockConfigHead{config, head},
                                   configHeadDestroyed);
}

void disableHead(wl_client *, wl_resource *resource, wl_resource *headResource)
{
    if (auto *head = data<MockHead>(headResource)) {
        MockState state = head->state;
        state.enabled = false;
        data<MockConfig>(resource)->heads[head] = state;
        data<MockConfig>(resource)->order.prepend(head);
    }
}

void applyConfig(wl_client *, wl_resource *resource)
{
    data<MockConfig>(resource)->server->apply(resource);
}

void testConfig(wl_client *, wl_resource *resource)
{
    zwlr_output_configuration_v1_send_succeeded(resource);
}

const struct zwlr_output_configuration_v1_interface configImplementation = {
    .enable_head = enableHead,
    .disable_head = disableHead,
    .apply = applyConfig,
    .test = testConfig,
    .destroy = destroyRequest,
};

void createConfiguration(wl_client *client, wl_resource *manager, uint32_t id, uint32_t serial)
{
    auto *config = new MockConfig{data<ScreensServer>(manager), serial, {}, {}};
    wl_resource *made = wl_resource_create(client, &zwlr_output_configuration_v1_interface,
                                           wl_resource_get_version(manager), id);
    wl_resource_set_implementation(made, &configImplementation, config, configDestroyed);
}

void stopRequest(wl_client *, wl_resource *manager)
{
    zwlr_output_manager_v1_send_finished(manager);
    wl_resource_destroy(manager);
}

const struct zwlr_output_manager_v1_interface managerImplementation = {
    .create_configuration = createConfiguration,
    .stop = stopRequest,
};

void bindManager(wl_client *client, void *server, uint32_t version, uint32_t id)
{
    auto *self = static_cast<ScreensServer *>(server);
    wl_resource *manager = wl_resource_create(client, &zwlr_output_manager_v1_interface, int(version), id);
    wl_resource_set_implementation(manager, &managerImplementation, self, [](wl_resource *resource) {
        data<ScreensServer>(resource)->managers.removeAll(resource);
    });
    self->managers << manager;
    // The newest first, as wlroots has them.
    for (auto head = self->heads.crbegin(); head != self->heads.crend(); ++head)
        self->introduce(manager, head->get());
    zwlr_output_manager_v1_send_done(manager, self->serial);
}

} // namespace

bool ScreensServer::start(const QString &socket, QString *why)
{
    const QByteArray path = QFile::encodeName(socket);
    sockaddr_un address = {};
    address.sun_family = AF_UNIX;
    if (path.size() >= qsizetype(sizeof(address.sun_path))) {
        *why = u"the socket's path is too long: "_s + socket;
        return false;
    }
    std::strcpy(address.sun_path, path.constData());
    unlink(path.constData());
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0 || bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0 || listen(fd, 8) != 0) {
        *why = QString::fromLocal8Bit(std::strerror(errno));
        return false;
    }
    display = wl_display_create();
    wl_display_add_socket_fd(display, fd);
    wl_global_create(display, &zwlr_output_manager_v1_interface, 4, this, bindManager);
    wl_event_loop *loop = wl_display_get_event_loop(display);
    auto *notifier = new QSocketNotifier(wl_event_loop_get_fd(loop), QSocketNotifier::Read, this);
    connect(notifier, &QSocketNotifier::activated, this, [this, loop] {
        wl_event_loop_dispatch(loop, 0);
        flush();
    });
    return true;
}

ScreensServer::~ScreensServer()
{
    qDeleteAll(findChildren<QSocketNotifier *>());
    if (display != nullptr) {
        wl_display_destroy_clients(display);
        wl_display_destroy(display);
    }
}

MockHead *ScreensServer::head(const QString &name) const
{
    for (const auto &head : heads) {
        if (head->name == name)
            return head.get();
    }
    return nullptr;
}

void ScreensServer::introduce(wl_resource *manager, MockHead *head)
{
    wl_client *client = wl_resource_get_client(manager);
    const int version = wl_resource_get_version(manager);
    wl_resource *resource = wl_resource_create(client, &zwlr_output_head_v1_interface, version, 0);
    wl_resource_set_implementation(resource, &headImplementation, head, [](wl_resource *resource) {
        if (auto *head = data<MockHead>(resource))
            head->resources.removeAll(resource);
    });
    head->resources << resource;
    zwlr_output_manager_v1_send_head(manager, resource);
    zwlr_output_head_v1_send_name(resource, head->name.toUtf8().constData());
    // A virtual one is described as wlroots does.
    const QString description = head->name.startsWith(u"Virtual"_s) ? u"Headless output 1"_s : head->name;
    zwlr_output_head_v1_send_description(resource, description.toUtf8().constData());
    if (head->identity.size() == 3) {
        zwlr_output_head_v1_send_make(resource, head->identity[0].toUtf8().constData());
        zwlr_output_head_v1_send_model(resource, head->identity[1].toUtf8().constData());
        if (!head->identity[2].isEmpty())
            zwlr_output_head_v1_send_serial_number(resource, head->identity[2].toUtf8().constData());
    }
    for (const auto &mode : head->modes) {
        wl_resource *made = wl_resource_create(client, &zwlr_output_mode_v1_interface, version, 0);
        wl_resource_set_implementation(made, &modeImplementation, head, [](wl_resource *resource) {
            if (auto *head = data<MockHead>(resource))
                head->modeResources.remove(resource);
        });
        head->modeResources[made] = mode.get();
        zwlr_output_head_v1_send_mode(resource, made);
        zwlr_output_mode_v1_send_size(made, mode->width, mode->height);
        if (mode->refresh > 0)
            zwlr_output_mode_v1_send_refresh(made, mode->refresh);
        if (mode->preferred)
            zwlr_output_mode_v1_send_preferred(made);
    }
    sendState(head, resource);
}

void ScreensServer::sendState(MockHead *head, wl_resource *resource)
{
    zwlr_output_head_v1_send_enabled(resource, head->state.enabled);
    if (!head->state.enabled)
        return;
    for (auto mode = head->modeResources.cbegin(); mode != head->modeResources.cend(); ++mode) {
        if (mode.value() == head->state.mode && wl_resource_get_client(mode.key()) == wl_resource_get_client(resource))
            zwlr_output_head_v1_send_current_mode(resource, mode.key());
    }
    zwlr_output_head_v1_send_position(resource, head->state.x, head->state.y);
    zwlr_output_head_v1_send_transform(resource, head->state.transform);
    zwlr_output_head_v1_send_scale(resource, head->state.scale);
}

void ScreensServer::remove(MockHead *head)
{
    for (auto mode = head->modeResources.cbegin(); mode != head->modeResources.cend(); ++mode) {
        zwlr_output_mode_v1_send_finished(mode.key());
        wl_resource_set_user_data(mode.key(), nullptr);
    }
    for (wl_resource *resource : std::as_const(head->resources)) {
        zwlr_output_head_v1_send_finished(resource);
        wl_resource_set_user_data(resource, nullptr);
    }
    std::erase_if(heads, [&](const auto &h) { return h.get() == head; });
}

void ScreensServer::done()
{
    ++serial;
    for (wl_resource *manager : std::as_const(managers))
        zwlr_output_manager_v1_send_done(manager, serial);
}

void ScreensServer::apply(wl_resource *resource)
{
    auto *config = data<MockConfig>(resource);
    if (outdate > 0) {
        --outdate;
        done();
    }
    if (config->serial != serial) {
        zwlr_output_configuration_v1_send_cancelled(resource);
        return;
    }
    if (config->heads.size() != qsizetype(heads.size())) {
        mistakes << u"screen left out"_s;
        wl_resource_post_error(resource, ZWLR_OUTPUT_CONFIGURATION_V1_ERROR_UNCONFIGURED_HEAD, "screen left out");
        return;
    }
    if (refuse > 0) {
        --refuse;
        zwlr_output_configuration_v1_send_failed(resource);
        return;
    }
    ++applied;
    // As labwc does, one after the other. One that is where it was asked to
    // be keeps an automatic place, if it had one, and then has to make room
    // for the next.
    for (MockHead *head : std::as_const(config->order)) {
        const MockState asked = config->heads.value(head);
        const MockState before = std::exchange(head->state, asked);
        head->state.x = before.x;
        head->state.y = before.y;
        if (!asked.enabled || !before.enabled)
            head->automatic = true;
        placeAutomatic();
        if (asked.enabled && (head->state.x != asked.x || head->state.y != asked.y)) {
            head->state.x = asked.x;
            head->state.y = asked.y;
            head->automatic = false;
            placeAutomatic();
        }
    }
    if (pushAside > 0) {
        --pushAside;
        heads.front()->automatic = true;
        placeAutomatic();
    }
    for (const auto &head : heads) {
        for (wl_resource *headResource : std::as_const(head->resources))
            sendState(head.get(), headResource);
    }
    done();
    zwlr_output_configuration_v1_send_succeeded(resource);
}

void ScreensServer::placeAutomatic()
{
    const auto width = [](const MockHead &head) {
        const int across = head.state.transform % 2 == 0 ? head.state.mode->width : head.state.mode->height;
        return int(across / wl_fixed_to_double(head.state.scale));
    };
    int right = std::numeric_limits<int>::min();
    int top = 0;
    for (const auto &head : heads) {
        if (head->state.enabled && !head->automatic && head->state.x + width(*head) > right) {
            right = head->state.x + width(*head);
            top = head->state.y;
        }
    }
    if (right == std::numeric_limits<int>::min())
        right = 0;
    for (const auto &head : heads) {
        if (!head->state.enabled || !head->automatic)
            continue;
        head->state.x = right;
        head->state.y = top;
        right += width(*head);
    }
}

// MockScreens ----------------------------------------------------------------

MockScreens::MockScreens(QObject *parent)
    : QObject(parent)
{
    m_thread.start();
}

MockScreens::~MockScreens()
{
    stop();
    m_thread.quit();
    m_thread.wait();
}

void MockScreens::isolate()
{
    static QTemporaryDir config;
    qputenv("WAYLAND_DISPLAY", "/nonexistent/mfruit-tests");
    qunsetenv("WAYLAND_SOCKET");
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-tests");
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(config.path()));
}

// In the server's thread, and its answers sent.
template<typename What>
void MockScreens::run(What what) const
{
    if (m_server == nullptr)
        return;
    QMetaObject::invokeMethod(
        m_server,
        [&] {
            what();
            m_server->flush();
        },
        Qt::BlockingQueuedConnection);
}

bool MockScreens::start()
{
    if (m_server != nullptr)
        return true;
    m_server = new ScreensServer;
    m_server->moveToThread(&m_thread);
    bool started = false;
    run([&] { started = m_server->start(display(), &m_why); });
    if (started)
        qputenv("WAYLAND_DISPLAY", QFile::encodeName(display()));
    return started;
}

void MockScreens::stop()
{
    if (m_server == nullptr)
        return;
    QMetaObject::invokeMethod(m_server, [this] { delete m_server; }, Qt::BlockingQueuedConnection);
    m_server = nullptr;
}

QString MockScreens::display() const
{
    return m_dir.filePath(u"w"_s);
}

void MockScreens::reset()
{
    start();
    run([this] {
        while (!m_server->heads.empty())
            m_server->remove(m_server->heads.back().get());
        m_server->refuse = m_server->outdate = m_server->applied = m_server->pushAside = 0;
        m_server->mistakes.clear();
        m_server->done();
    });
    QFile::remove(savedPath());
    QFile::remove(QFileInfo(savedPath()).path() + u"/main-screen"_s);
}

void MockScreens::plug(const QString &name, const QString &identity, const QStringList &modes)
{
    run([&] {
        auto head = std::make_unique<MockHead>();
        head->name = name;
        head->identity = identity.split(u'|');
        for (const QString &text : modes) {
            auto mode = std::make_unique<MockMode>();
            mode->width = text.section(u'x', 0, 0).toInt();
            mode->height = text.section(u'x', 1).section(u'@', 0, 0).toInt();
            mode->refresh = text.section(u'@', 1).remove(u'!').toInt();
            mode->preferred = text.endsWith(u'!');
            head->modes.push_back(std::move(mode));
        }
        head->state.mode = head->modes.front().get();
        MockHead *made = head.get();
        m_server->heads.push_back(std::move(head));
        m_server->placeAutomatic();
        for (const auto &other : m_server->heads) {
            for (wl_resource *resource : std::as_const(other->resources))
                m_server->sendState(other.get(), resource);
        }
        for (wl_resource *manager : std::as_const(m_server->managers))
            m_server->introduce(manager, made);
        m_server->done();
    });
}

void MockScreens::unplug(const QString &name)
{
    run([&] {
        if (MockHead *head = m_server->head(name))
            m_server->remove(head);
        m_server->placeAutomatic();
        for (const auto &head : m_server->heads) {
            for (wl_resource *resource : std::as_const(head->resources))
                m_server->sendState(head.get(), resource);
        }
        m_server->done();
    });
}

QString MockScreens::state(const QString &name) const
{
    QString text;
    run([&] {
        const MockHead *head = m_server->head(name);
        if (head == nullptr || !head->state.enabled) {
            text = head == nullptr ? QString() : u"off"_s;
            return;
        }
        const MockState &state = head->state;
        text = u"%1x%2@%3 at %4,%5 scale %6 transform %7"_s.arg(state.mode->width)
                   .arg(state.mode->height)
                   .arg(state.mode->refresh)
                   .arg(state.x)
                   .arg(state.y)
                   .arg(wl_fixed_to_double(state.scale))
                   .arg(state.transform);
    });
    return text;
}

void MockScreens::set(const QString &name, const QString &what, double value)
{
    run([&] {
        MockHead *head = m_server->head(name);
        if (head == nullptr)
            return;
        if (what == u"scale"_s)
            head->state.scale = wl_fixed_from_double(value);
        else if (what == u"x"_s)
            head->state.x = int(value);
        else if (what == u"transform"_s)
            head->state.transform = int(value);
        else if (what == u"off"_s)
            head->state.enabled = value == 0;
        head->automatic = head->automatic && what != u"x"_s;
        m_server->placeAutomatic();
        for (const auto &other : m_server->heads) {
            for (wl_resource *resource : std::as_const(other->resources))
                m_server->sendState(other.get(), resource);
        }
        m_server->done();
    });
}

void MockScreens::refuse(int count)
{
    run([&] { m_server->refuse = count; });
}

void MockScreens::outdate(int count)
{
    run([&] { m_server->outdate = count; });
}

void MockScreens::pushAside(int count)
{
    run([&] { m_server->pushAside = count; });
}

int MockScreens::applied() const
{
    int count = 0;
    run([&] { count = m_server->applied; });
    return count;
}

QString MockScreens::mistakes() const
{
    QString text;
    run([&] { text = m_server->mistakes.join(u", "_s); });
    return text;
}

QString MockScreens::savedPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/mfruitos/displays.conf"_s;
}

QString MockScreens::saved() const
{
    QFile file(savedPath());
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

// MockSystemd ----------------------------------------------------------------

MockSystemd::~MockSystemd()
{
    QDBusConnection::disconnectFromBus(u"mocksystemd"_s);
    m_bus.terminate();
    if (!m_bus.waitForFinished(3000))
        m_bus.kill();
    m_bus.waitForFinished(1000);
}

bool MockSystemd::available()
{
    return !QStandardPaths::findExecutable(u"dbus-daemon"_s).isEmpty();
}

bool MockSystemd::start()
{
    const QString address = u"unix:path="_s + m_dir.filePath(u"bus"_s);
    m_bus.setStandardErrorFile(m_dir.filePath(u"log"_s));
    m_bus.start(u"dbus-daemon"_s, {u"--session"_s, u"--nofork"_s, u"--nopidfile"_s, u"--address="_s + address});
    if (!waitForListening(m_dir.filePath(u"bus"_s)))
        return false;
    qputenv("DBUS_SESSION_BUS_ADDRESS", address.toUtf8());
    QDBusConnection bus = QDBusConnection::connectToBus(address, u"mocksystemd"_s);
    return bus.isConnected() && bus.registerService(u"org.freedesktop.systemd1"_s)
        && bus.registerObject(u"/org/freedesktop/systemd1"_s, this, QDBusConnection::ExportAllSlots);
}

QString MockSystemd::ReloadOrRestartUnit(const QString &unit, const QString &mode)
{
    asked << unit + u' ' + mode;
    return u"/org/freedesktop/systemd1/job/1"_s;
}
