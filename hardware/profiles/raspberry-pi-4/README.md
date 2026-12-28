# Raspberry Pi 4 Model B profile

Facts about this board that code needs: chips, GPIO lines, device paths,
screen sizes. This folder, and the other folders under `hardware/profiles/`,
are the only places such values may be written down.

- `board.conf`: the board's names, the pins of its 40-pin header and the
  device nodes of the header's buses. `mfruitos-hardware`
  (`platform/hardware`) reads it, for apps.
- `interfaces.env`: the device nodes that appear when raspi-config turns on
  I2C, SPI and the serial port, as shell variables. `tests/device/pi-tools.sh`
  reads it.
- `imager.json`: the board as Raspberry Pi Imager lists it, with its Imager
  tag `pi4-64bit`. `build/imager/os-list.py` puts it in the Imager list, so
  the list offers mFruit OS for this board.

On this board the full UART (PL011) serves Bluetooth, and the serial port on
the header is the mini UART. raspi-config's serial setting leaves it so.
`dtoverlay=disable-bt` in `config.txt` gives the full UART to the header and
turns Bluetooth off; `dtoverlay=miniuart-bt` moves Bluetooth to the mini UART.
