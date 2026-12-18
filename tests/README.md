# tests

Repository tests. Run them in the build container with `make test`, or on any
machine with Python 3 and pytest with `python3 -m pytest tests`.

`hardware-guard.sh` fails if code outside `hardware/` names a gpiochip number or
an SPI device node. `make lint` runs it.
