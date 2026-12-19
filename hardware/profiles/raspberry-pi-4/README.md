# Raspberry Pi 4 Model B profile

Facts about this board that code needs: chips, GPIO lines, device paths,
screen sizes. This folder, and the other folders under `hardware/profiles/`,
are the only places such values may be written down.

- `interfaces.env`: the device nodes that appear when raspi-config turns on
  I2C, SPI and the serial port, as shell variables. `tests/device/pi-tools.sh`
  reads it.

On this board the full UART (PL011) serves Bluetooth, and the serial port on
the header is the mini UART. raspi-config's serial setting leaves it so.
`dtoverlay=disable-bt` in `config.txt` gives the full UART to the header and
turns Bluetooth off; `dtoverlay=miniuart-bt` moves Bluetooth to the mini UART.
