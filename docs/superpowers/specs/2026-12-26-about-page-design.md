# Settings: the About page

Prompt 06, task 4, ninth and last page. On 2026-12-26 the owner asked for the
rest of Prompt 06 to be finished without waiting for a word on each page, so
the choices below are the builder's, to be corrected by the owner.

## Why

What someone is asked for when they look for help (which Pi, how much memory,
which version), and the two things that make a Pi slow or unreliable without
saying so: a weak power supply and heat.

## What the person sees

```
  Name                                         kitchen  >
  Model                   Raspberry Pi 4 Model B Rev 1.5
  Memory                                          4 GB

  mFruit OS Version                      0.1 (Acerola)
  Kernel                         6.18.65+rpt-rpi-v8

  Temperature                                    48 °C
  Throttling                                   Earlier
  The power supply was too weak for this computer at least once since it
  started. Use the one made for this Raspberry Pi.
```

- **Name** opens a sheet. It says while typing what a name cannot have. A new
  name waits for a restart, so the bar with **Restart Now** comes up.
- **Memory** is what is on the board, as it is sold.
- **Temperature** and **Throttling** are looked at every three seconds while
  the page is open. Throttling is None, Now or Earlier (since the start), and
  under it is why and what helps, in plain words.
- What this computer does not say is "Not Available".

## How

| Throttling from | For | Against |
|---|---|---|
| **`vcgencmd get_throttled`, by `mfruitos-system`** (chosen) | Raspberry Pi's own tool, which the check at startup uses too; works for everyone, also who is not in the group `video` | A new method, `GetThrottled`, and a process every three seconds while the page is open |
| The kernel's `get_throttled` file | No process, no service | Gone: Raspberry Pi's kernels had it up to 6.6 |
| The kernel's voltage alarm (`rpi_volt`) | No process, no service | Only the voltage, not the heat |
| Settings asking the firmware itself | No service | A device's path and Raspberry Pi's mailbox protocol in the app |

- `GetThrottled` gives the firmware's flags as they are. It changes nothing, so
  polkit is not asked.
- The rest comes from files that every Linux computer has: the device tree,
  `/proc/meminfo`, `os-release` and the thermal zones (the processor's by its
  type). There is no list of boards.
- The memory is rounded up to the next size that is made, because the kernel
  counts less than there is.
- A low voltage slows the processor too, so with one the page blames the power
  supply, and heat only when the firmware says that as well.

## Left out

- Storage, the serial number, network addresses: not in Prompt 06.
- A warning on the desktop when the power supply is too weak. Raspberry Pi OS
  has one; the check at startup only writes it to the log.
