# Settings: the Bluetooth page

Prompt 06, task 4, second page. Approved by the owner on 2026-12-25.

## Why

Someone at a mFruit OS desktop can pair a keyboard, a mouse, headphones or a
phone from Settings, with no terminal. The phase check of Prompt 06 pairs a
Bluetooth keyboard this way.

## What the person sees

```
Bluetooth                          [ on ]

My Devices
  Keyboard K380     Connected · 80%   (i)
  JBL Speaker       Not Connected     (i)

Nearby Devices                      ◌
  Galaxy S23
  MX Master 3
```

- **Switch:** Bluetooth on and off. An adapter that rfkill blocks, as a Pi's
  first boot can leave it, is unblocked first, as Control Centre does.
- **My Devices:** the paired ones. A tap connects one that is not connected,
  and opens the details of one that is. **(i)** opens the details: connected
  or not, the battery level if the device reports it, Connect or Disconnect,
  and Forget This Device, which asks first.
- **Nearby Devices:** found while the page shows, and only then. Devices with
  no name are left out. A tap pairs, trusts (so it reconnects by itself) and
  connects.
- **Pairing codes:** a code to type on a keyboard; a code to compare with a
  phone's; a PIN to type for an old device.
- **Failures** say what to do in plain words.
- **The list of pages** shows Off, Not Connected, the connected device's name,
  or how many are connected.

## Constraints

- BlueZ's D-Bus API on the system bus (`org.bluez`), from C++ (QtDBus). No
  program is started, nothing runs as root, nothing is polled.
- No adapter name in the code: the first adapter that is on, else the first.
- Settings is BlueZ's pairing agent only while it pairs a device, and answers
  only for that device.
- Leaving the page cancels a pairing under way.

## Not in it

Sending files. Letting other devices find the Pi to pair with it.

## Approaches

1. **Settings talks to BlueZ itself** (chosen): as the Wi-Fi page does with
   NetworkManager. One look, no new service.
2. A ready-made tool such as Blueman: a separate GTK app that does not match
   Settings, and one more thing to keep running.
3. Through `mfruitos-system`: BlueZ already lets the person at the desktop do
   all of this, so a privileged service in between adds nothing.

## Sound

Headphones pair but play nothing without PipeWire's Bluetooth plugin, which
nothing installs: PipeWire only suggests it and the image takes no
recommendations. `mfruitos-desktop` depends on `libspa-0.2-bluetooth`.

## The builder's calls

- The Bluetooth radio's unblocking is a copy of the shell's `rfkill.*`; a test
  keeps the two the same.
- The search stops while a device pairs or connects, and starts again after.
- The tests use a stand-in for BlueZ written in C++ (`tests/mockbluez.*`),
  because python-dbusmock's cannot hold a pairing open and ask for a code.
