# Settings: the Date & Time page

Prompt 06, task 4, sixth page. The owner approved this design on 2026-12-26,
with the clock added to `mfruitos-system` and the date and time to be set by
hand.

## Why

Someone at a mFruit OS desktop can put the clock right from Settings: the
time zone, how the time is written, and what sets it. Until now that needed a
terminal, and the time was always written as the region does.

## What the person sees

```
            Saturday 26 December 2026
                     01:04
Time Zone                    Sydney, GMT+11   >
24-Hour Time                             [ on ]

Set Automatically                        [ on ]
Set from the network.
```

- **Time Zone** opens a list to search by city or country, each place with
  the time there now. A country's own name comes before a state that begins
  like it: "India" finds Kolkata before Knox, Indiana.
- **24-Hour Time** changes the status bar and notifications at once. Until it
  is touched, the time is written as the region does.
- **Set Automatically**: the line under it says whether the clock has been
  set from the network or still waits for it.
- **Date** and **Time** appear when that is off: a sheet with a column for
  each number. The page says when a time set by hand will be lost, because
  the computer has no clock that runs while it is off, as a Raspberry Pi 4.

Nothing waits for a restart.

## How

- **`mfruitos-system` 0.2** gets the setting `networkTime` and the method
  `SetTime`, both through systemd-timedated, as `timedatectl` does, behind
  one polkit action, `org.mfruitos.system1.set-time`: an administrator at the
  screen needs no password, as for the time zone. Settings could ask
  timedated itself, but its polkit actions want a password even then, and
  Settings asks one service for everything of the computer's.
- **`WallClock`** (`desktop/common`), shared by the shell and Settings, is
  the time to the minute. The kernel's timer wakes it at the minute and when
  the clock is set (`timerfd` with `TFD_TIMER_CANCEL_ON_SET`); it watches the
  link `/etc/localtime` for the time zone. The shell's clock waited for the
  next minute before.
- **12 or 24 hours** is GNOME's `clock-format`, which other apps follow. Its
  default is 24 hours everywhere, so only a value someone chose counts;
  without one the region's format stays.
- **Whether the clock was set** is the kernel's word (`adjtimex`), as
  timedated's `NTPSynchronized`. It announces no change, so the page asks
  every second while it is open.
- **The places** are the tz database's `zone.tab`, with UTC.

## Left out

- The time zone from where the computer is: it would need a service on the
  internet that is told where that is.
- The login screen's clock, which stays as the region writes it: it runs
  before anyone has logged in.
- Choosing the time server.

## Tests

`WallClock`, the places and `ClockState` in C++; the page against a stand-in
for `mfruitos-system`; the service against a stand-in for timedated. In the
session test the real `mfruitos-system` and `raspi-config` change the
container's time zone and the status bar follows. Only a Pi can show the
clock itself being set: `tests/device/datetime.sh`.
