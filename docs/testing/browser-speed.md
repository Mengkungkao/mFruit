# mFruit OS's own browser: WebKitGTK beside Chromium

Measured before building a browser on WebKitGTK 6: would it feel slower than
Chromium on a Raspberry Pi 4B? It does not. `tests/device/browser-speed.sh`
opens the same page full screen in both and repeats these numbers.

Raspberry Pi 4 Model B Rev 1.5, 2027-01-02, 17:35: the Whisplay HAT Plus's
screen on its side (640 × 480, 71 pictures a second), kernel 6.18.65, labwc
0.20.2, Mesa 26.2.8, WebKitGTK 2.54.5, GTK 4.18.6, Chromium 156. Two runs of
each, with the other one first in the second.

| | WebKitGTK | Chromium |
|---|---|---|
| From the start of the program to the page | 1.9 to 2.0 s | 3.0 to 3.2 s |
| A long page scrolls, pictures a second | 70.2 to 71.0 | 71.0 |
| A sheet with a blurred background moves, pictures a second | 70.5 to 70.9 | 69.0 to 69.7 |
| Processor in all while it scrolls | 27 to 29 % | 21 to 22 % |
| The page's own code | 2.6 s | 2.7 s |
| 4,000 new rows, laid out ten times | 4.9 to 5.0 s | 4.2 to 4.3 s |
| Memory with the one page | 164 to 229 MB | 382 to 430 MB |
| Video it can play | VP9 | H.264, VP9, AV1 |

## GTK needs help to find the graphics chip

Without it WebKitGTK scrolled at 16 pictures a second, drawn by the processor.
GTK 4.18 asks EGL for a graphics mode and does not say for which OpenGL. EGL
takes that as OpenGL ES 1, and Raspberry Pi OS's Mesa 26.2 offers no mode for
that any more: GTK finds 0 modes, and 20 once OpenGL ES 2 is named. `window.py`
fills that in for its own process, and the browser has to do the same until
GTK or Mesa is corrected. Any other GTK 4 app on this system draws with the
processor too.

## Not measured

- A monitor, which has about seven times as many pixels.
- Scrolling with a finger, and real websites.
- H.264 video, which needs `gstreamer1.0-libav`.
