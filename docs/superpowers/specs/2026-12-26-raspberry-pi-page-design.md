# Settings: the Raspberry Pi page

Prompt 06, task 4, seventh page. On 2026-12-26 the owner asked for the rest
of Prompt 06 to be finished without waiting for a word on each page, so the
choices below are the builder's, to be corrected by the owner.

## Why

Someone at a mFruit OS desktop can turn on what a project needs (I2C for a
sensor, the camera, SSH) and choose how the Pi starts, without a terminal and
without knowing raspi-config.

## What the person sees

```
Interfaces
  I2C            Sensors and small displays on the GPIO header     [ off ]
  SPI            Displays, radios and converters on the GPIO header [ off ]
  Serial Port                                                 Off    >
  Camera         Look for a Raspberry Pi camera at startup         [ on ]
Remote Access
  SSH            ssh meng@raspberrypi.local                        [ on ]
  VNC            This screen, from another computer               [ off ]
At Startup
  Start To                                                 Desktop   >
  Log In Automatically                                            [ off ]
-------------------------------------------------------------------------
  Restart Now    I2C and the camera change when the computer restarts.
```

- The bar at the bottom comes up when a change waits for a restart and says
  which do. **Restart Now** asks first, as open apps are closed. A setting
  put back as it was no longer waits.
- **Serial Port** is Off, On or a Login Console, as raspi-config has it in
  two questions.
- **SSH** and **VNC** work at once. Once on, each says how to reach this
  computer.
- **Start To** is the desktop or a text console. The page says how to come
  back from the console, as Settings is not there then.
- **Log In Automatically** logs in the person using Settings, on the desktop
  and on the console, and warns that no password is asked for.

## How

- **raspi-config** changes all of it but one, through `mfruitos-system` 0.3,
  as before.
- **`bootTo`** is systemd's default target, asked of systemd itself:
  raspi-config's desktop options know only LightDM and fail without it.
- **`autologin`** is raspi-config's `do_autologin`, which writes a drop-in
  for the text login on tty1. The login screen reads the same file:
  `mfruitos-greeter` 0.6 starts greetd through `start-greetd`, which adds
  greetd's own `initial_session` to its configuration, in /run, when that
  file names someone who can log in. One file, so Settings, raspi-config,
  the console and the desktop cannot disagree. greetd logs them in once per
  boot: logging out shows the login screen.
- **VNC** is wayvnc, Raspberry Pi's own. raspi-config turns it on under labwc
  but does not install it, and its package turns itself on when it is
  installed. So it is not part of the desktop: `mfruitos-system` installs it
  with apt when someone turns VNC on, as raspi-config does for RealVNC.
- **`RestartBar`** belongs to `DetailPage`, for any page whose settings wait
  for a restart (About, with the computer's name, is next).

## Left out

- What else raspi-config has: the fan, 1-Wire, overclocking, the boot order,
  the memory for the graphics chip. raspi-config stays for these.
- Logging in someone else automatically, which the service can do; the page
  offers the person using it.

## Tests

The service against stand-ins for raspi-config, systemd and apt; the page
against a stand-in for the service; `start-greetd` with a stand-in for greetd.
In CI the real raspi-config writes `config.txt` and the automatic login, from
the page. Only a Pi can show an I2C bus, a restart and an automatic login:
`tests/device/raspberry-pi.sh`.
