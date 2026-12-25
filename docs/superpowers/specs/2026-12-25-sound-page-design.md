# Settings: the Sound page

Prompt 06, task 4, third page. Built on 2026-12-25 while the owner was away,
at their request to go on with the next tasks: the choices below are the
builder's, for the owner to change.

## Why

Someone at a mFruit OS desktop can choose where sound plays (the headphone
jack, a screen on HDMI, a USB sound card, a Bluetooth speaker) and how loud,
from Settings. The phase check of Prompt 06 changes the audio output this way.

## What the person sees

```
Output
  ARZOPA                HDMI
  Headphones            Built-in      ✓
  JBL Flip 5            Bluetooth

Volume
  🔈 ————————●—————— 🔊
  Mute                          [ off ]

Input
  USB Microphone        USB           ✓
  🔈 ————————●—————— 🔊
  Mute                          [ off ]
```

- **Output:** what sound can play on now. A tap chooses one; what is playing
  moves to it, and the choice is kept over a restart (by WirePlumber). An
  output that nothing is plugged in to is left out.
- **Volume:** of the output chosen, from 0 to 100%. Moving it while muted
  brings the sound back, as in Control Centre.
- **Input:** the same for microphones. Without one it says so: a Pi has none.
- **Names** a person knows: the screen's own name for HDMI, "Headphones" for
  the jack, the device's name for USB and Bluetooth; not "Built-in Audio
  Digital Stereo". Two of the same name are numbered.
- **The list of pages** shows the output chosen beside Sound.

## Constraints

- Through libpulse (PipeWire serves it with `pipewire-pulse`), as the shell's
  `Volume`, in a thread of libpulse's own. No program is started, nothing runs
  as root, nothing is polled.
- No sound card's name in the code beyond words such as "headphone" and
  "hdmi" in what the sound server says.
- The tests never reach the computer's own sound server.

## Not in it

Volumes of single apps, balance, sample rates, a card's profiles, choosing a
headset's microphone over its better sound, a test sound, alert sounds.

## Approaches

1. **libpulse** (chosen): the shell uses it already; events, and one small
   library.
2. libpipewire: native, but choosing an output and its volume means doing by
   hand (routes, metadata) what `pipewire-pulse` does.
3. Running `wpctl`: Settings starts no programs, and its output is for people.
