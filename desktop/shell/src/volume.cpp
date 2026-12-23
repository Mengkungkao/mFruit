#include "volume.h"
#include "logging.h"

#include <QMetaObject>

#include <pulse/pulseaudio.h>

using namespace Qt::StringLiterals;

namespace {

void onContextState(pa_context *, void *self)
{
    static_cast<Volume *>(self)->contextChanged();
}

void onEvent(pa_context *, pa_subscription_event_type_t type, uint32_t, void *self)
{
    const auto facility = type & PA_SUBSCRIPTION_EVENT_FACILITY_MASK;
    // A sink changed (its volume, say), or the server did (the default sink).
    if (facility == PA_SUBSCRIPTION_EVENT_SINK || facility == PA_SUBSCRIPTION_EVENT_SERVER)
        static_cast<Volume *>(self)->readDefaultSink();
}

void onSink(pa_context *, const pa_sink_info *sink, int eol, void *self)
{
    auto *volume = static_cast<Volume *>(self);
    if (eol < 0) {
        volume->post(false, 0, false, 0);
        return;
    }
    if (eol > 0 || !sink)
        return;
    volume->post(true, double(pa_cvolume_avg(&sink->volume)) / PA_VOLUME_NORM, sink->mute != 0,
                 sink->volume.channels);
}

void onServer(pa_context *context, const pa_server_info *info, void *self)
{
    if (!info || !info->default_sink_name || !*info->default_sink_name) {
        static_cast<Volume *>(self)->post(false, 0, false, 0);
        return;
    }
    if (pa_operation *op = pa_context_get_sink_info_by_name(context, info->default_sink_name, onSink, self))
        pa_operation_unref(op);
}

} // namespace

Volume::Volume(QObject *parent)
    : QObject(parent)
{
    m_loop = pa_threaded_mainloop_new();
    if (!m_loop)
        return;
    pa_threaded_mainloop_set_name(m_loop, "mfruit-volume");
    connectToServer();
    pa_threaded_mainloop_start(m_loop);
}

Volume::~Volume()
{
    if (!m_loop)
        return;
    pa_threaded_mainloop_stop(m_loop);
    if (m_context) {
        pa_context_disconnect(m_context);
        pa_context_unref(m_context);
    }
    pa_threaded_mainloop_free(m_loop);
}

void Volume::connectToServer()
{
    pa_proplist *props = pa_proplist_new();
    pa_proplist_sets(props, PA_PROP_APPLICATION_NAME, "mFruit OS shell");
    pa_proplist_sets(props, PA_PROP_APPLICATION_ID, "mfruit-shell");
    m_context = pa_context_new_with_proplist(pa_threaded_mainloop_get_api(m_loop), "mFruit OS shell", props);
    pa_proplist_free(props);
    if (!m_context)
        return;
    pa_context_set_state_callback(m_context, onContextState, this);
    pa_context_set_subscribe_callback(m_context, onEvent, this);
    // Wait for a server that is not there yet, and never start one: the
    // session starts it (pipewire-pulse.socket).
    pa_context_connect(m_context, nullptr, pa_context_flags_t(PA_CONTEXT_NOFAIL | PA_CONTEXT_NOAUTOSPAWN), nullptr);
}

void Volume::contextChanged()
{
    switch (pa_context_get_state(m_context)) {
    case PA_CONTEXT_READY:
        if (pa_operation *op = pa_context_subscribe(
                m_context, pa_subscription_mask_t(PA_SUBSCRIPTION_MASK_SINK | PA_SUBSCRIPTION_MASK_SERVER), nullptr,
                nullptr))
            pa_operation_unref(op);
        readDefaultSink();
        break;
    case PA_CONTEXT_FAILED:
    case PA_CONTEXT_TERMINATED:
        // The server went away: a new connection waits for it to come back.
        post(false, 0, false, 0);
        pa_mainloop_api_once(pa_threaded_mainloop_get_api(m_loop), [](pa_mainloop_api *, void *self) {
            auto *volume = static_cast<Volume *>(self);
            pa_context_unref(volume->m_context);
            volume->m_context = nullptr;
            volume->connectToServer();
        }, this);
        break;
    default:
        break;
    }
}

void Volume::readDefaultSink()
{
    if (pa_operation *op = pa_context_get_server_info(m_context, onServer, this))
        pa_operation_unref(op);
}

void Volume::post(bool available, double volume, bool muted, int channels)
{
    if (channels > 0)
        m_channels = channels;
    QMetaObject::invokeMethod(this, [this, available, volume, muted] { set(available, volume, muted); },
                              Qt::QueuedConnection);
}

void Volume::set(bool available, double volume, bool muted)
{
    if (available == m_available && qFuzzyCompare(1 + volume, 1 + m_volume) && muted == m_muted)
        return;
    m_available = available;
    m_volume = volume;
    m_muted = muted;
    qCDebug(lcStatus).noquote() << "volume:"
                                << (available ? QString::number(qRound(volume * 100)) + u'%' : u"unavailable"_s)
                                << (muted ? "muted" : "not muted");
    Q_EMIT changed();
}

void Volume::setVolume(double volume)
{
    if (!m_loop || !m_available)
        return;
    pa_threaded_mainloop_lock(m_loop);
    if (m_context && pa_context_get_state(m_context) == PA_CONTEXT_READY) {
        pa_cvolume levels;
        pa_cvolume_set(&levels, unsigned(qBound(1, m_channels, int(PA_CHANNELS_MAX))),
                       pa_volume_t(qRound(qBound(0.0, volume, 1.0) * PA_VOLUME_NORM)));
        if (pa_operation *op = pa_context_set_sink_volume_by_name(m_context, "@DEFAULT_SINK@", &levels, nullptr,
                                                                  nullptr))
            pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(m_loop);
}

void Volume::setMuted(bool muted)
{
    if (!m_loop || !m_available)
        return;
    qCDebug(lcControl) << "control centre: sound" << (muted ? "muted" : "on");
    pa_threaded_mainloop_lock(m_loop);
    if (m_context && pa_context_get_state(m_context) == PA_CONTEXT_READY) {
        if (pa_operation *op = pa_context_set_sink_mute_by_name(m_context, "@DEFAULT_SINK@", muted, nullptr, nullptr))
            pa_operation_unref(op);
    }
    pa_threaded_mainloop_unlock(m_loop);
}
