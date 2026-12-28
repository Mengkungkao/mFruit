#include "soundserver.h"

#include <QMetaObject>
#include <QTimer>
#include <algorithm>
#include <utility>

#include <pulse/pulseaudio.h>

using namespace Qt::StringLiterals;
using SoundLogic::Choice;
using SoundLogic::Info;

namespace {

// How long to wait before looking for a server that went away or refused.
constexpr int reconnectDelay = 2000;

void done(pa_operation *operation)
{
    if (operation)
        pa_operation_unref(operation);
}

QString property(const pa_proplist *properties, const char *name)
{
    return QString::fromUtf8(pa_proplist_gets(properties, name));
}

// The parts of an output (pa_sink_info) and an input (pa_source_info) that
// have the same names.
template<typename Device>
Info infoOf(const Device *device, const SoundState &state)
{
    Info info;
    info.id = QString::fromUtf8(device->name);
    info.description = QString::fromUtf8(device->description);
    info.device = property(device->proplist, PA_PROP_DEVICE_DESCRIPTION);
    info.card = property(device->proplist, "alsa.card_name");
    info.api = property(device->proplist, PA_PROP_DEVICE_API);
    info.bus = property(device->proplist, PA_PROP_DEVICE_BUS);
    if (device->active_port) {
        info.port = QString::fromUtf8(device->active_port->name);
        info.portText = QString::fromUtf8(device->active_port->description);
        info.plugged = device->active_port->available != PA_PORT_AVAILABLE_NO;
        info.product = state.products.value({device->card, info.port});
    }
    info.volume = double(pa_cvolume_avg(&device->volume)) / PA_VOLUME_NORM;
    info.muted = device->mute != 0;
    info.channels = device->volume.channels;
    return info;
}

// The server answers what it is asked in order: about itself, the cards, the
// outputs, and the inputs last.
void onServer(pa_context *, const pa_server_info *info, void *self)
{
    if (!info)
        return;
    SoundState &state = static_cast<SoundServer *>(self)->next;
    state.output = QString::fromUtf8(info->default_sink_name);
    state.input = QString::fromUtf8(info->default_source_name);
}

void onCard(pa_context *, const pa_card_info *card, int eol, void *self)
{
    if (eol != 0 || !card)
        return;
    SoundState &state = static_cast<SoundServer *>(self)->next;
    for (uint32_t i = 0; i < card->n_ports; ++i) {
        const pa_card_port_info *port = card->ports[i];
        const QString product = property(port->proplist, PA_PROP_DEVICE_PRODUCT_NAME);
        if (!product.isEmpty())
            state.products.insert({card->index, QString::fromUtf8(port->name)}, product);
    }
}

void onSink(pa_context *, const pa_sink_info *sink, int eol, void *self)
{
    SoundState &state = static_cast<SoundServer *>(self)->next;
    if (eol == 0 && sink)
        state.outputs << infoOf(sink, state);
}

void onSource(pa_context *, const pa_source_info *source, int eol, void *self)
{
    auto *sound = static_cast<SoundServer *>(self);
    if (eol != 0) {
        sound->readDone();
        return;
    }
    // Not the ones that record what an output plays.
    if (source && source->monitor_of_sink == PA_INVALID_INDEX)
        sound->next.inputs << infoOf(source, sound->next);
}

void onContextState(pa_context *, void *self)
{
    static_cast<SoundServer *>(self)->contextChanged();
}

void onEvent(pa_context *, pa_subscription_event_type_t, uint32_t, void *self)
{
    static_cast<SoundServer *>(self)->read();
}

void onChosen(pa_context *, int success, void *self)
{
    if (success)
        return;
    auto *sound = static_cast<SoundServer *>(self);
    QMetaObject::invokeMethod(sound, [sound] {
        Q_EMIT sound->failed(u"The sound could not be switched. The device may have been unplugged."_s);
    }, Qt::QueuedConnection);
}

void onChanged(pa_context *, int, void *self)
{
    static_cast<SoundServer *>(self)->changeDone();
}

pa_cvolume levels(int channels, double volume)
{
    pa_cvolume levels;
    pa_cvolume_set(&levels, unsigned(qBound(1, channels, int(PA_CHANNELS_MAX))),
                   pa_volume_t(qRound(volume * PA_VOLUME_NORM)));
    return levels;
}

// The one in use, unless it is the one the server makes up.
Info inUse(const QList<Info> &devices, const QString &id)
{
    for (const Info &info : devices) {
        if (info.id == id && id != u"auto_null"_s)
            return info;
    }
    return {};
}

} // namespace

// SoundDevices --------------------------------------------------------------------

int SoundDevices::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_rows.size());
}

QVariant SoundDevices::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Choice &row = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return row.name;
    case IdRole:
        return row.id;
    case DetailRole:
        return row.detail;
    case CurrentRole:
        return row.current;
    default:
        return {};
    }
}

QHash<int, QByteArray> SoundDevices::roleNames() const
{
    // Not "id", which means something else in QML.
    return {{IdRole, "device"}, {NameRole, "name"}, {DetailRole, "detail"}, {CurrentRole, "current"}};
}

void SoundDevices::update(const QList<Choice> &rows)
{
    const qsizetype before = m_rows.size();
    // The rows that went, or whose new name puts them elsewhere.
    for (qsizetype i = m_rows.size() - 1; i >= 0; --i) {
        const bool stays = std::any_of(rows.cbegin(), rows.cend(), [&](const Choice &row) {
            return row.id == m_rows[i].id && row.name == m_rows[i].name;
        });
        if (!stays) {
            beginRemoveRows({}, int(i), int(i));
            m_rows.removeAt(i);
            endRemoveRows();
        }
    }
    // What is left is in the new order: change it, and put in the new ones.
    for (qsizetype i = 0; i < rows.size(); ++i) {
        if (i < m_rows.size() && m_rows[i].id == rows[i].id) {
            if (!(m_rows[i] == rows[i])) {
                m_rows[i] = rows[i];
                Q_EMIT dataChanged(index(int(i)), index(int(i)));
            }
        } else {
            beginInsertRows({}, int(i), int(i));
            m_rows.insert(i, rows[i]);
            endInsertRows();
        }
    }
    if (m_rows.size() != before)
        Q_EMIT countChanged();
}

QString SoundDevices::current() const
{
    for (const Choice &row : m_rows) {
        if (row.current)
            return row.name;
    }
    return {};
}

// SoundServer -----------------------------------------------------------------------

SoundServer::SoundServer(const char *name, const char *id, const QLoggingCategory &log, QObject *parent)
    : QObject(parent)
    , m_name(name)
    , m_id(id)
    , m_log(log)
    , m_outputs(new SoundDevices(this))
    , m_inputs(new SoundDevices(this))
{
    m_loop = pa_threaded_mainloop_new();
    if (!m_loop)
        return;
    pa_threaded_mainloop_set_name(m_loop, "mfruit-sound");
    connectToServer();
    pa_threaded_mainloop_start(m_loop);
}

SoundServer::~SoundServer()
{
    if (!m_loop)
        return;
    // After this nothing of libpulse's calls back.
    pa_threaded_mainloop_stop(m_loop);
    if (m_context) {
        pa_context_set_state_callback(m_context, nullptr, nullptr);
        pa_context_set_subscribe_callback(m_context, nullptr, nullptr);
        pa_context_disconnect(m_context);
        pa_context_unref(m_context);
    }
    pa_threaded_mainloop_free(m_loop);
}

void SoundServer::connectToServer()
{
    m_reading = false;
    m_again = false;
    m_changing = 0;
    pa_proplist *properties = pa_proplist_new();
    pa_proplist_sets(properties, PA_PROP_APPLICATION_NAME, m_name.constData());
    pa_proplist_sets(properties, PA_PROP_APPLICATION_ID, m_id.constData());
    m_context = pa_context_new_with_proplist(pa_threaded_mainloop_get_api(m_loop), m_name.constData(),
                                             properties);
    pa_proplist_free(properties);
    if (!m_context)
        return;
    pa_context_set_state_callback(m_context, onContextState, this);
    pa_context_set_subscribe_callback(m_context, onEvent, this);
    // Wait for a server that is not there yet, and never start one: the
    // session starts it (pipewire-pulse.socket).
    pa_context_connect(m_context, nullptr, pa_context_flags_t(PA_CONTEXT_NOFAIL | PA_CONTEXT_NOAUTOSPAWN), nullptr);
}

void SoundServer::contextChanged()
{
    switch (pa_context_get_state(m_context)) {
    case PA_CONTEXT_READY:
        done(pa_context_subscribe(m_context,
                                  pa_subscription_mask_t(PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SOURCE
                                                         | PA_SUBSCRIPTION_MASK_SERVER | PA_SUBSCRIPTION_MASK_CARD),
                                  nullptr, nullptr));
        read();
        break;
    case PA_CONTEXT_FAILED:
    case PA_CONTEXT_TERMINATED:
        // The server went away, or is not there: look for it again, but not
        // at once, or this would go round and round.
        QMetaObject::invokeMethod(this, [this] {
            set({});
            QTimer::singleShot(reconnectDelay, this, &SoundServer::reconnect);
        }, Qt::QueuedConnection);
        break;
    default:
        break;
    }
}

void SoundServer::reconnect()
{
    pa_threaded_mainloop_lock(m_loop);
    if (m_context)
        pa_context_unref(m_context);
    m_context = nullptr;
    connectToServer();
    pa_threaded_mainloop_unlock(m_loop);
}

void SoundServer::read()
{
    // One at a time: what changes meanwhile is read once more after it.
    if (m_reading) {
        m_again = true;
        return;
    }
    m_reading = true;
    next = {};
    next.available = true;
    next.changes = m_changing > 0 ? -1 : m_changes;
    done(pa_context_get_server_info(m_context, onServer, this));
    done(pa_context_get_card_info_list(m_context, onCard, this));
    done(pa_context_get_sink_info_list(m_context, onSink, this));
    pa_operation *last = pa_context_get_source_info_list(m_context, onSource, this);
    if (!last)
        m_reading = false;
    done(last);
}

void SoundServer::readDone()
{
    m_reading = false;
    QMetaObject::invokeMethod(this, [this, state = next] { set(state); }, Qt::QueuedConnection);
    if (std::exchange(m_again, false))
        read();
}

void SoundServer::changeDone()
{
    if (--m_changing == 0)
        read();
}

void SoundServer::set(const SoundState &state)
{
    // Read before the last volume or mute was set: changeDone has it read
    // again.
    if (state.available && state.changes != m_changes)
        return;
    m_available = state.available;
    m_output = inUse(state.outputs, state.output);
    m_input = inUse(state.inputs, state.input);
    m_outputs->update(SoundLogic::choices(state.outputs, m_output.id, false));
    m_inputs->update(SoundLogic::choices(state.inputs, m_input.id, true));

    const auto device = [](const SoundDevices *devices, const Info &info) {
        const QString count = u" ("_s + QString::number(devices->rowCount()) + u')';
        if (info.id.isEmpty())
            return u"none"_s + count;
        return devices->current() + u' ' + QString::number(SoundLogic::percent(info.volume)) + u'%'
            + (info.muted ? u" muted"_s : QString()) + count;
    };
    const QString line = m_available
        ? u"output "_s + device(m_outputs, m_output) + u", input "_s + device(m_inputs, m_input)
        : u"no sound server"_s;
    if (line != std::exchange(m_logged, line))
        qCDebug(m_log).noquote() << "sound:" << line;
    Q_EMIT changed();
}

template<typename What>
void SoundServer::ask(What what)
{
    if (!m_loop || !m_available)
        return;
    pa_threaded_mainloop_lock(m_loop);
    if (m_context && pa_context_get_state(m_context) == PA_CONTEXT_READY)
        done(what(m_context));
    pa_threaded_mainloop_unlock(m_loop);
}

void SoundServer::chooseOutput(const QString &id)
{
    qCDebug(m_log).noquote() << "sound: choosing output" << id;
    ask([&](pa_context *context) {
        return pa_context_set_default_sink(context, id.toUtf8().constData(), onChosen, this);
    });
}

void SoundServer::chooseInput(const QString &id)
{
    qCDebug(m_log).noquote() << "sound: choosing input" << id;
    ask([&](pa_context *context) {
        return pa_context_set_default_source(context, id.toUtf8().constData(), onChosen, this);
    });
}

template<typename What>
void SoundServer::change(What what)
{
    ask([&](pa_context *context) {
        pa_operation *operation = what(context);
        if (operation) {
            ++m_changing;
            ++m_changes;
        }
        return operation;
    });
    Q_EMIT changed();
}

void SoundServer::setVolume(double volume)
{
    if (!hasOutput())
        return;
    m_output.volume = qBound(0.0, volume, 1.0);
    const pa_cvolume wanted = levels(m_output.channels, m_output.volume);
    change([&](pa_context *context) {
        return pa_context_set_sink_volume_by_name(context, m_output.id.toUtf8().constData(), &wanted, onChanged, this);
    });
}

void SoundServer::setMuted(bool muted)
{
    if (!hasOutput())
        return;
    m_output.muted = muted;
    change([&](pa_context *context) {
        return pa_context_set_sink_mute_by_name(context, m_output.id.toUtf8().constData(), muted, onChanged, this);
    });
}

void SoundServer::setInputVolume(double volume)
{
    if (!hasInput())
        return;
    m_input.volume = qBound(0.0, volume, 1.0);
    const pa_cvolume wanted = levels(m_input.channels, m_input.volume);
    change([&](pa_context *context) {
        return pa_context_set_source_volume_by_name(context, m_input.id.toUtf8().constData(), &wanted, onChanged, this);
    });
}

void SoundServer::setInputMuted(bool muted)
{
    if (!hasInput())
        return;
    m_input.muted = muted;
    change([&](pa_context *context) {
        return pa_context_set_source_mute_by_name(context, m_input.id.toUtf8().constData(), muted, onChanged, this);
    });
}
