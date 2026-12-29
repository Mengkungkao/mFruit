# The output and the microphone in Control Centre

The owner asked for this on 2026-12-29 and approved the design in the chat
the same night.

## What the person sees

```
[ Wi-Fi          ] [ moon ] [ vol ]
[ Bluetooth      ] [ bell ] [     ]
[ Output         ] [ Microphone  ]
[ JBL Flip 5   > ] [ AB13X     > ]
[ Log Out   Restart   Shut Down  ]
```

- A tap on Output or Microphone opens its list right below, over the width of
  both, with a tick on the one in use. The power buttons make room. A tap on
  another device switches; the list stays, to see the tick move.
- The status bar's Sound menu has the same lists, under Mute.
- The names are those of Settings, and devices come and go by themselves.

## Approaches

| | For | Against |
|---|---|---|
| **A list under the tiles** (chosen) | Everything stays in sight; two taps to switch | Control Centre grows while it is open |
| The list in place of the tiles, with a back button | Room for a long list | A step more, and the volume is gone meanwhile |
| A tap goes to the next device | One tap | Blind with more than two, and no names |

## How it works

- One piece of code reads and sets the sound, `SoundServer` in
  `desktop/common`: Settings' `Sound` and the shell's `Volume` are both that.
  The shell had a smaller one of its own, which knew only the volume.
- Nothing is polled: the sound server says when something changes.
- The list opens in a quarter of a second, without a new blur: the tiles'
  material uses the blurred wallpaper that is there already. Reduce Motion
  shows it at once.
- On a small screen the list scrolls.

## Left out

The microphone's volume and mute, which Settings has, and a choice for each
app.
