#include "bench.h"
#include "logging.h"

#include <QClipboard>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QGuiApplication>
#include <QJsonArray>
#include <QTimer>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace {
// A helper that crashes more often than this in a minute is not started again.
constexpr int crashesAMinute = 3;
} // namespace

Bench::Bench(Helper *helper, QObject *parent)
    : QObject(parent)
    , m_helper(helper)
    , m_i2c(helper)
{
    m_helper->setParent(this);
    m_clock.start();
    connect(&m_board, &Board::answered, this, &Bench::boardAnswered);
    connect(m_helper, &Helper::said, this, &Bench::hear);
    connect(m_helper, &Helper::ended, this, &Bench::helperEnded);
    connect(&m_look, &DesktopLook::changed, this, &Bench::lookChanged);
    connect(&m_pins, &PinList::pinChanged, this, [this](int number) {
        if (number == m_selected)
            Q_EMIT pinChanged();
    });
    m_board.ask();
    connect(&m_pins, &PinList::pinChanged, this, &Bench::findFreePins);
}

Bench::~Bench()
{
    m_helper->disconnect(this);
    m_helper->stop();
}

void Bench::boardAnswered()
{
    if (!m_started) {
        if (!m_board.problem().isEmpty()) {
            setState(Failed, m_board.problem());
            return;
        }
        if (m_board.header().isEmpty()) {
            setState(NoBoard);
            return;
        }
        m_started = true;
        m_pins.setHeader(m_board.header());
        m_helper->start();
        setState(Starting);
    }
    if (m_board.problem().isEmpty()) {
        const int sda = m_pins.withFunction(u"SDA"_s);
        const int scl = m_pins.withFunction(u"SCL"_s);
        m_i2c.setBus(m_board.i2cBus(),
                     sda > 0 && scl > 0 ? u"SDA to pin %1, SCL to pin %2"_s.arg(sda).arg(scl) : QString());
    }
}

void Bench::helperEnded(const QString &why)
{
    if (m_state == Failed)
        return;
    const QList<int> mine = m_pins.mine();
    m_leftOn += mine;
    for (const int gpio : mine)
        m_pins.setMine(gpio, {});
    m_pwmSent.clear();
    m_pwmNext.clear();
    m_opening = -1;

    const qint64 now = m_clock.elapsed();
    m_crashes.removeIf([now](qint64 then) { return now - then > 60000; });
    m_crashes.append(now);
    if (m_crashes.size() > crashesAMinute) {
        setState(Failed, why);
        return;
    }
    setState(Starting);
    QTimer::singleShot(0, this, [this] {
        if (m_state == Starting)
            m_helper->start();
    });
}

void Bench::helperReady()
{
    // The kernel leaves a pin as it was when its program is killed. As an
    // input, and then let go of, it is off.
    for (const int gpio : std::as_const(m_leftOn)) {
        m_helper->tell({{u"do"_s, u"input"_s}, {u"gpio"_s, gpio}, {u"pull"_s, u"none"_s}});
        m_helper->tell({{u"do"_s, u"release"_s}, {u"gpio"_s, gpio}});
    }
    if (!m_leftOn.isEmpty())
        setNotice(u"Something went wrong, and the pins were switched off."_s);
    setState(Ready);
    if (m_watching)
        watch();
    m_i2c.resume();
}

void Bench::hear(const QJsonObject &event)
{
    if (m_i2c.hear(event))
        return;
    const QString what = event.value(u"event").toString();
    const int gpio = event.value(u"gpio").toInt(-1);
    if (what == u"pins") {
        m_pins.look(event.value(u"pins").toObject());
    } else if (what == u"pin") {
        // Not the person's doing: see helperReady().
        if (m_leftOn.contains(gpio))
            return;
        QVariantMap mine = event.toVariantMap();
        for (const QString &name : {u"event"_s, u"gpio"_s, u"file"_s, u"program"_s})
            mine.remove(name);
        m_pins.setProgram(gpio, event.value(u"file").toString(), event.value(u"program").toString());
        m_pins.setMine(gpio, mine);
        setNotice({});
        m_pwmSent.remove(gpio);
        if (m_pwmNext.contains(gpio))
            pwm(gpio, m_pwmNext.take(gpio));
    } else if (what == u"released") {
        m_leftOn.removeAll(gpio);
        m_pins.setMine(gpio, {});
        if (gpio == m_opening) {
            m_opening = -1;
            const QVariantMap pin = m_pins.pinOfGpio(gpio);
            open(pin.value(u"file"_s).toString(), pin.value(u"program"_s).toString());
        }
    } else if (what == u"refused") {
        // Somebody else has it by now, and it is theirs to switch off.
        if (m_leftOn.contains(gpio))
            return;
        m_pwmSent.remove(gpio);
        m_pwmNext.remove(gpio);
        m_pins.setMine(gpio, {});
        setNotice(event.value(u"why").toString() == u"busy"
                      ? u"Another program uses GPIO%1."_s.arg(gpio)
                      : u"GPIO%1 could not be used: %2"_s.arg(QString::number(gpio),
                                                              event.value(u"detail").toString()));
        Q_EMIT refused(gpio);
    } else if (what == u"ready") {
        helperReady();
    } else if (what == u"failed") {
        setState(Failed, event.value(u"detail").toString());
    } else {
        qCWarning(lcGpio) << "the helper says" << event;
    }
}

void Bench::setState(State state, const QString &problem)
{
    if (state == m_state && problem == m_problem)
        return;
    if (state == Failed)
        qCWarning(lcGpio).noquote() << "it does not work:" << problem;
    m_state = state;
    m_problem = problem;
    Q_EMIT stateChanged();
}

void Bench::setNotice(const QString &notice)
{
    if (notice == m_notice)
        return;
    m_notice = notice;
    Q_EMIT noticeChanged();
}

void Bench::findFreePins()
{
    QVariantList free;
    for (const int gpio : m_pins.gpios()) {
        const QVariantMap pin = m_pins.pinOfGpio(gpio);
        if (pin.value(u"state"_s) == u"free"_s)
            free.append(QVariantMap{{u"gpio"_s, gpio}, {u"name"_s, pin.value(u"name"_s)},
                                    {u"number"_s, pin.value(u"number"_s)}});
    }
    if (free == m_freePins)
        return;
    m_freePins = free;
    Q_EMIT freePinsChanged();
}

void Bench::setSelected(int number)
{
    if (number == m_selected)
        return;
    m_selected = number;
    setNotice({});
    Q_EMIT selectedChanged();
    Q_EMIT pinChanged();
}

void Bench::setWatching(bool watching)
{
    if (watching == m_watching)
        return;
    m_watching = watching;
    if (m_state == Ready)
        watch();
    Q_EMIT watchingChanged();
}

void Bench::watch()
{
    QJsonArray gpios;
    if (m_watching) {
        for (const int gpio : m_pins.gpios())
            gpios.append(gpio);
    }
    m_helper->tell({{u"do"_s, u"watch"_s}, {u"gpios"_s, gpios}});
}

// Tells the helper what to do with a pin. What a slider still had to say
// about it is of no use any more.
void Bench::order(int gpio, const QJsonObject &line)
{
    m_pwmNext.remove(gpio);
    QJsonObject whole = line;
    whole.insert(u"gpio"_s, gpio);
    m_helper->tell(whole);
}

void Bench::output(int gpio, bool on)
{
    order(gpio, {{u"do"_s, u"output"_s}, {u"on"_s, on}});
}

void Bench::blink(int gpio, double onTime, double offTime)
{
    order(gpio, {{u"do"_s, u"blink"_s}, {u"on_time"_s, onTime}, {u"off_time"_s, offTime}});
}

void Bench::pwm(int gpio, double value)
{
    if (m_pwmSent.contains(gpio)) {
        m_pwmNext.insert(gpio, value);
        return;
    }
    order(gpio, {{u"do"_s, u"pwm"_s}, {u"value"_s, value}});
    m_pwmSent.insert(gpio);
}

void Bench::input(int gpio, const QString &pull)
{
    order(gpio, {{u"do"_s, u"input"_s}, {u"pull"_s, pull}});
}

void Bench::release(int gpio)
{
    order(gpio, {{u"do"_s, u"release"_s}});
}

void Bench::openPinProgram(int gpio)
{
    const QVariantMap pin = m_pins.pinOfGpio(gpio);
    if (pin.value(u"program"_s).toString().isEmpty())
        return;
    if (m_pins.mine().contains(gpio)) {
        // Two programs cannot have one pin.
        m_opening = gpio;
        release(gpio);
    } else {
        open(pin.value(u"file"_s).toString(), pin.value(u"program"_s).toString());
    }
}

void Bench::openI2cProgram()
{
    if (m_i2c.program().isEmpty())
        return;
    // Two programs that ask one sensor get in each other's way.
    // As it is before: without the pin, the program is another one.
    const QString file = m_i2c.file();
    const QString program = m_i2c.program();
    m_i2c.lend();
    open(file, program);
}

void Bench::open(const QString &file, const QString &program)
{
    setNotice({});
    QString error;
    const QString path = Programs::save(file, program, error);
    if (path.isEmpty()) {
        qCWarning(lcGpio).noquote() << "cannot save" << file << error;
        setNotice(u"The program could not be saved: %1"_s.arg(error));
        return;
    }
    launch(u"org.thonny.Thonny.desktop"_s, {QUrl::fromLocalFile(path).toString(QUrl::FullyEncoded)}, u"Thonny"_s);
}

void Bench::openSettings()
{
    setNotice({});
    launch(u"org.mfruitos.Settings.desktop"_s, {}, u"Settings"_s);
}

// Starts an app through mfruitos-core.
void Bench::launch(const QString &id, const QStringList &uris, const QString &name)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.mfruitos.Core1"_s, u"/org/mfruitos/Core1"_s,
                                                          u"org.mfruitos.Core1.Apps"_s, u"LaunchUris"_s);
    message << id << uris << QVariantMap();
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, id, name] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (!reply.isError()) {
            // One that is open already takes the file, but cannot come forward
            // by itself on Wayland: the shell brings it. A new one has no
            // window yet, and needs nobody.
            QDBusMessage show = QDBusMessage::createMethodCall(u"org.mfruitos.Shell"_s, u"/org/mfruitos/Shell"_s,
                                                               u"org.mfruitos.Shell"_s, u"ShowApp"_s);
            show.setAutoStartService(false);
            show << id;
            QDBusConnection::sessionBus().send(show);
            return;
        }
        qCWarning(lcGpio).noquote() << "cannot open" << name << reply.error().name() << reply.error().message();
        setNotice(reply.error().name() == u"org.mfruitos.Core1.Error.NoSuchApp"_s
                      ? u"%1 is not installed. You can get it from mFruit Store."_s.arg(name)
                      : u"%1 could not be opened."_s.arg(name));
    });
}

void Bench::copy(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void Bench::refresh()
{
    m_board.ask();
}
