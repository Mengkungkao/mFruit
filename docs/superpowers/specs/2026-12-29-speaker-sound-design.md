# The sound of a Bluetooth speaker

The owner approved this design on 2026-12-29, in the chat, after a trial on
the Pi. The last part, about searching, fixes what they reported later that
night.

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

## Looking for devices disturbs the sound

The owner found on 2026-12-29 that opening Settings' Bluetooth page disturbs
the speaker. The Pi's log had the cause: the page starts BlueZ's search as
soon as it shows, three times in half a minute there, with the speaker
playing. A search makes the radio go through every channel, and it leaves the
speaker for that.

While a device's sound goes over Bluetooth (BlueZ has a media transport), the
page no longer searches by itself. A row, Search for Devices, does it for 20
seconds, and the page says that the sound may stutter meanwhile. With no
speaker connected the page searches as before.

| Other ways | Why not |
|---|---|
| Search only while nothing plays | It would start and stop with every pause between songs |
| Always wait for the tap | One more step for everyone, also without a speaker |
| Search for low-energy devices only | Speakers and many keyboards would not be found |

### It asks first

Measured on the Pi 4B on 2026-12-29 with music on the JBL Flip 5, by counting
the packets that the radio sends: during two searches from the page there were
about 72% fewer. Not all of that is lost music: PipeWire also lowers the
quality on a busy link, which takes fewer packets. Ten Wi-Fi scans cost nothing. "May stutter" was too mild, and
the 20 seconds were more than one of BlueZ's rounds: ten seconds of searching,
five of rest, and five more. (A few short losses came without a search. Their
cause is not known, and this does not mend them.)

So Search for Devices asks: "Search for devices?", "The sound on JBL Flip 5
will break up for about 10 seconds.", Cancel or Search. The search is one
round of BlueZ's. It ends in the rest after it, 12 seconds after the tap, which
leaves a moment for the names. While it goes on, another tap does nothing. If
the speaker goes while the question shows, the question goes too and the page
searches by itself. With no speaker connected nothing changes.

| Other ways | Why not |
|---|---|
| No search while something plays | An app that records the sound (RustDesk does) keeps the speaker busy all the time, and nothing could be paired |
| Pause the music for the search | Not every app can be paused from outside |
