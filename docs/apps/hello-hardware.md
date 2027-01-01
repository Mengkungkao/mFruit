# Hello Hardware: an LED and a button

A sample app that uses the Raspberry Pi's pins with
[GPIO Zero](https://gpiozero.readthedocs.io/). Its files are in
[platform/sdk/hello-hardware](../../platform/sdk/hello-hardware), and on mFruit OS in
`/usr/share/mfruitos/sdk/hello-hardware`.

## Wire it

Shut the Pi down and unplug it first.

| Part | From | To |
|---|---|---|
| LED, long leg | GPIO16 (pin 36), through a resistor of 330 Ω | |
| LED, short leg | | ground (pin 34) |
| Button, one side | GPIO26 (pin 37) | |
| Button, other side | | ground (pin 39) |

**Do not leave the resistor out:** without it the LED draws more than a pin can give,
which can break the Pi. Connect nothing of 5 volts to a GPIO pin.

A HAT uses pins of its own. These two are free beside the Whisplay HAT Plus. Before you
choose others, look up what your HAT uses: a pin that is an output in your app and
connected to something else on the HAT can be damaged.

## Start it

    cp -r /usr/share/mfruitos/sdk/hello-hardware ~/hello-hardware
    mfruit-app try ~/hello-hardware

Switch the LED on, dim it, let it blink, and press the button. If it says that a pin
cannot be used, another program has it: close that one and start this again.

## How it works

- **`gpiozero.PWMLED(16)`** is the LED. Its `value` from 0 to 1 is its brightness;
  `blink()` goes on by itself. **`gpiozero.Button(26)`** is the button.
- **A button calls from another thread.** A window may only be changed from the main
  one, so the sample sends a Qt signal, `_heard`, and changes the window in what that
  calls.
- **Taking a pin can fail**, when another program has it or there are no pins. The
  sample says which pin, and the rest of it works.
- **It lets go of the pins** when its window is closed, on Ctrl+C and when it is asked
  to stop (`close`), so the LED does not stay on.
- **`manifest.json` names `gpio`** in its permissions.

To make an app of your own from it, give it an `id` and a `name` of yours in
`manifest.json`, and go on with [step 3 of the guide](README.md#3-say-what-it-is).
