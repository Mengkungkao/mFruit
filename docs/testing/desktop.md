# The desktop: mFruit OS 0.2 on a Raspberry Pi 4 Model B

The phase check of milestone 0.2 and its numbers, on real hardware.

## Phase check

1. Start from a fresh image, installed as [docs/install.md](../install.md)
   says. The released image has no desktop yet: on it, log in to the text
   login, run `sudo apt update && sudo apt full-upgrade`,
   `sudo apt install mfruitos-desktop` and `sudo reboot`.
2. Log in on the login screen.
3. From the computer, run `tests/device/desktop-phase.sh <user>@<host>.local`
   and do what it says: start five apps, switch between them and close them;
   then leave the Pi alone for 5 minutes. In between it kills the shell twice.
4. Copy its numbers into the results below.

It passes when the five apps start, switch and close without a terminal, the
idle desktop takes under 5% of the CPU (all four cores together), and the
shell is back within 3 seconds each time with every app still running.

`tests/device/session.sh` goes through the desktop part by part (the login
screen, the status bar's menus, the dock, search, Control Centre,
notifications, Dark Mode, the screen pulled out, shutting down). Run it after
an upgrade; the phase check is only what the milestone promises.

## Results

Not measured yet.

| | |
|---|---|
| Date | |
| Image, and what was installed on it | |
| Board | Raspberry Pi 4 Model B, RAM: |
| Power supply | |
| Five apps | |
| Idle CPU over 5 minutes | |
| What took it | |
| Memory, idle | |
| Shell back after SIGTERM, SIGKILL | |
| get_throttled | |
