# Backup and flashing

> Disconnect the view board from the power board first. 3.3 V only.

## What you need

- A 3.3 V USB-UART adapter, or a Raspberry Pi Pico (W) running
  [debugprobe](https://github.com/raspberrypi/debugprobe)
- A way to contact header P1 without soldering (pogo clip) or a soldered pin header
- [ESP-IDF](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/) (developed with v6.1)

## Wiring

| Adapter | P1 |
|---|---|
| TX | RX |
| RX | TX |
| GND | GND |
| 3V3 | 3V3 (connect last) |
| GND | GPIO0 (only for download mode) |
| briefly to GND | EN (reset) |

Never connect 5 V. Power the board with GPIO0 held at GND to enter download mode. If the chip does not answer,
briefly ground EN. A weak 3V3 supply shows up as brownouts or random connection loss.

Set your port once (all commands use `--before no-reset --after no-reset`, because there are no reset lines):

```bash
P=/dev/ttyUSB0
```

## 1. Check the chip (read only)

```bash
esptool --chip esp32s3 --port "$P" --before no-reset --after no-reset flash-id
```

```bash
espefuse --chip esp32s3 --port "$P" --before no-reset summary
```

**Stop** if secure boot or flash encryption is enabled. Only ever use `summary` with espefuse.

## 2. Back up the whole flash twice

```bash
esptool --chip esp32s3 --port "$P" -b 460800 --before no-reset --after no-reset read-flash 0 0x1000000 flash-1.bin
```

```bash
esptool --chip esp32s3 --port "$P" -b 460800 --before no-reset --after no-reset read-flash 0 0x1000000 flash-2.bin
```

```bash
sha256sum flash-1.bin flash-2.bin
```

Both sums must match. Reset (EN) between runs if the second one cannot connect, or lower the baud rate.
The dump contains your device's data and possibly credentials: keep it private.

## 3. Build

```bash
cd firmware && . ~/esp/esp-idf/export.sh && idf.py build
```

## 4. First flash

```bash
cd build && python -m esptool --chip esp32s3 --port "$P" -b 460800 --before no-reset --after no-reset write-flash "@flash_args"
```

Remove the GPIO0 jumper and power-cycle. The display shows the name and password of a setup Wi-Fi.

## Later updates over Wi-Fi

```bash
tools/ota.sh <knob-ip>
```

Or open `http://<knob-ip>/` and upload `firmware/build/gknob.bin`. An update that does not come back on the network
within a few minutes is rolled back (this path has not been exercised with a deliberately broken image).

## Restoring the stock firmware

```bash
esptool --chip esp32s3 --port "$P" -b 460800 --before no-reset --after no-reset write-flash 0x0 flash-1.bin
```

This overwrites everything. It has not been tested by the author.
