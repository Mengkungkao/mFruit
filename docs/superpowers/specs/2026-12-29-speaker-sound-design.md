# The sound of a Bluetooth speaker that connects by itself

The owner approved this design on 2026-12-29, in the chat, after a trial on
the Pi.

## Why

After a restart of the owner's Raspberry Pi 4, their JBL Flip 5 was connected
again, but was not among the outputs in Settings' Sound page, and the sound
did not go back to it. BlueZ said `Connected: yes` for the speaker, and had no
media transport for it: the link was there without the sound (A2DP).

Asked once to connect the sound (`ConnectProfile` with the A2DP sink), BlueZ
did, and the speaker was an output about five seconds later.

## Approaches

| | For | Against |
|---|---|---|
| **The shell asks BlueZ** (chosen) | It follows BlueZ's messages already, so nothing new runs and nothing is polled; it sees every link | Only while someone is logged in to the desktop |
| WirePlumber's `bluez5.auto-connect` | Only a line of settings | PipeWire 1.4.2 tries it once, two seconds after it finds the device, at the login. A speaker that links later without its sound gets nothing: its source says so. It also reaches out to speakers that are not linked |
| Settings connects the sound when the person taps the speaker | Simple | The person has to find out; Settings says "Connected" already |

## What it does

- A speaker is a device that is paired, trusted, not blocked, and takes sound
  but does not give it. Phones and computers give it.
- When one has been linked without its sound for 5 seconds, the shell asks
  BlueZ for it. If that did not help, it asks once more, 10 seconds later, and
  then leaves it until the next link.
- When the sound goes and the link stays, the same: WirePlumber started again
  does that, and the shell starts it again for the sound of a screen on HDMI.
  Sound that goes within 30 seconds counts as an attempt that did not help, so
  there is no tug of war with a phone.
- It never makes a link. A speaker that the person disconnected stays so.

## Left out

- LE Audio, and headsets that only do calls.
- The login screen: it plays nothing.
