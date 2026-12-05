# G-Knob Firmware

Unofficial firmware for the **Geeklink G-Knob** wall knob (view board `Geeklink_BLM_Knob_View_V104`,
ESP32-S3-WROOM-1 N16R2, round 240×240 display, rotary ring, four keys). Built with ESP-IDF and LVGL.
Not affiliated with or endorsed by Geeklink. No stock firmware is included.

![Screens, rendered by the PC simulator](docs/ui.png)

> **The on-screen texts and code comments are in German.**

## ⚠️ Read this first

- The power board of this device carries **mains voltage (230 V)**. Do all wiring and flashing with the view
  board **disconnected from the power board**. Never connect a programmer while mains could be attached.
- 3.3 V only.
- The firmware **never drives the relay pins** (GPIO 5 and 10). It does not switch your loads.
- Flashing replaces the stock firmware. **Make and verify a full backup first.** Never burn eFuses.
- **Wi-Fi updates and the web page have no password.** Anyone on your network can replace the firmware and thereby
  read the stored Wi-Fi password and Home Assistant token. See [security](docs/configuration.md#security).

## Features

| Page | Turn | Top right | Bottom left / right |
|---|---|---|---|
| Clock (with HA weather) | volume | play / pause | previous / next track |
| Music (Bluetooth or HA media player) | volume | play / pause | previous / next |
| Microphone | volume | mute mic | previous / next |
| Home (Home Assistant, grouped by room) | choose, adjust | open / toggle | back / favourite |
| Timer | minutes | start / pause | presets / reset |
| Settings | brightness | sleep after 2/5/15 min or never | |
| Light | ring colour | key backlight on/off | previous / next colour |

Top left: short press = next page, long press = page menu. Bottom left held for 5 s forgets the Wi-Fi network.

Also: RGB ring and key backlight, power saving with night dimming, A/B updates over Wi-Fi with automatic rollback,
safe mode after repeated crashes, and an optional Linux service that keeps the PC microphone, the knob and an
Elgato Wave:3 mute button in step.

## Getting started

1. [Hardware and pinout](docs/hardware.md)
2. [Backup and flashing](docs/flashing.md)
3. [Configuration](docs/configuration.md)

## Development

```bash
python3 -m unittest discover -s tools        # tool tests
tools/sim/build.sh /tmp/gknob-sim            # real UI code on the PC: scripted + random input tests, screenshots
```

Run the simulator after one firmware build (it uses the downloaded components). It needs gcc with AddressSanitizer;
`tools/sim/collage.py` additionally needs Pillow. The C unit tests in `tests/` compile with plain gcc, e.g.
`gcc -Wall -Werror -Ifirmware/main tests/test_leds.c -o /tmp/t && /tmp/t`.

## Not supported

Relays, infrared, Bluetooth mesh and the second radio (Telink TLSR8250), light sensor.

## License

[MIT](LICENSE). LVGL, ESP-IDF and the other components keep their own licenses; the UI font is Montserrat
(SIL OFL), taken from the LVGL component at build time.
