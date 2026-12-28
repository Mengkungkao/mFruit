// The computer's HDMI ports as sound cards: what the sound server offers on
// each, and whether it can be played to now (ScreenSound). It asks the sound
// server once, over the PulseAudio protocol, and opens only the ports that
// the server offers nothing on, for a moment and without a sound. It waits
// for both: not for the shell's own thread.
#pragma once

#include "screensound.h"

ScreenSound::Ports hdmiPorts();
