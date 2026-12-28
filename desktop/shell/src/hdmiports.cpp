#include "hdmiports.h"

#include <QElapsedTimer>
#include <QHash>

#include <alsa/asoundlib.h>
#include <pulse/pulseaudio.h>

namespace {

// The kernel's driver for the Raspberry Pi's HDMI ports.
constexpr auto hdmiDriver = "vc4-hdmi";
// How long the sound server may take to answer.
constexpr int answerMs = 3000;

// alsa-lib says on the standard error output that a card cannot be opened,
// which is what is asked here. Nothing else in the shell uses it.
void quiet(const char *, int, const char *, int, const char *, ...)
{
}

QList<int> hdmiCards()
{
    QList<int> cards;
    int card = -1;
    snd_ctl_card_info_t *info = nullptr;
    snd_ctl_card_info_alloca(&info);
    while (snd_card_next(&card) >= 0 && card >= 0) {
        snd_ctl_t *control = nullptr;
        if (snd_ctl_open(&control, qPrintable(QStringLiteral("hw:%1").arg(card)), 0) < 0)
            continue;
        if (snd_ctl_card_info(control, info) >= 0 && qstrcmp(snd_ctl_card_info_get_driver(info), hdmiDriver) == 0)
            cards.append(card);
        snd_ctl_close(control);
    }
    return cards;
}

// Whether the port on this card can be opened to play: with no screen that
// takes sound, the driver refuses. Another program may have it open, which
// says that it can.
bool playable(int card)
{
    snd_pcm_t *pcm = nullptr;
    const int error = snd_pcm_open(&pcm, qPrintable(QStringLiteral("hw:%1").arg(card)), SND_PCM_STREAM_PLAYBACK,
                                   SND_PCM_NONBLOCK);
    if (error >= 0)
        snd_pcm_close(pcm);
    return error >= 0 || error == -EBUSY;
}

// The profiles of the sound server's cards that can be chosen now, by ALSA's
// number.
struct Cards {
    QHash<int, QStringList> profiles;
    bool done = false;
};

void onCard(pa_context *, const pa_card_info *info, int eol, void *data)
{
    auto *cards = static_cast<Cards *>(data);
    if (eol != 0 || !info) {
        cards->done = true;
        return;
    }
    const char *number = pa_proplist_gets(info->proplist, "alsa.card");
    if (!number)
        return;
    QStringList profiles;
    for (uint32_t i = 0; i < info->n_profiles; ++i) {
        // Not one that the server takes to be unplugged.
        if (info->profiles2[i]->available)
            profiles.append(QString::fromUtf8(info->profiles2[i]->name));
    }
    cards->profiles.insert(QByteArray(number).toInt(), profiles);
}

QHash<int, QStringList> serverCards()
{
    Cards cards;
    pa_mainloop *loop = pa_mainloop_new();
    pa_context *context = pa_context_new(pa_mainloop_get_api(loop), "mFruit OS shell");
    pa_operation *asking = nullptr;
    // PipeWire is the session's own service: it is not started from here.
    if (pa_context_connect(context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) >= 0) {
        QElapsedTimer since;
        since.start();
        while (!cards.done && since.elapsed() < answerMs) {
            const pa_context_state_t state = pa_context_get_state(context);
            if (!PA_CONTEXT_IS_GOOD(state))
                break;
            if (state == PA_CONTEXT_READY && !asking
                && !(asking = pa_context_get_card_info_list(context, onCard, &cards)))
                break;
            if (pa_mainloop_prepare(loop, int(answerMs - since.elapsed()) * 1000) < 0 || pa_mainloop_poll(loop) < 0
                || pa_mainloop_dispatch(loop) < 0)
                break;
        }
    }
    if (asking) {
        pa_operation_cancel(asking);
        pa_operation_unref(asking);
    }
    pa_context_disconnect(context);
    pa_context_unref(context);
    pa_mainloop_free(loop);
    return cards.profiles;
}

} // namespace

ScreenSound::Ports hdmiPorts()
{
    ScreenSound::Ports ports;
    snd_lib_error_set_handler(quiet);
    const QList<int> numbers = hdmiCards();
    if (!numbers.isEmpty()) {
        const QHash<int, QStringList> cards = serverCards();
        for (const int card : numbers) {
            ScreenSound::Port port;
            port.card = card;
            port.listed = cards.contains(card);
            port.offered = ScreenSound::offers(cards.value(card));
            port.playable = port.listed && !port.offered && playable(card);
            ports.append(port);
        }
    }
    snd_config_update_free_global();
    snd_lib_error_set_handler(nullptr);
    return ports;
}
