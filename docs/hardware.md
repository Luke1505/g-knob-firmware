# Hardware: G-Knob view board V104

| Part | Detail |
|---|---|
| MCU | ESP32-S3 rev v0.1, 16 MB quad flash, 2 MB PSRAM |
| Display | GC9A01 round 240×240, SPI, BGR, inverted, mirrored X |
| Input | rotary ring (2 quadrature counts per detent, not pushable), 4 keys |
| Second radio | Telink TLSR8250 (UART TX 41 / RX 40), protocol unknown |
| Security (stock unit) | secure boot and flash encryption **off**; check your own unit |

## Programming header P1 (starting at the square pad)

`3V3 · GND · TX · RX · EN · GPIO0`

## Pinout

| GPIO | Function |
|---|---|
| 21 / 13 | display SCLK / MOSI |
| 14 / 12 | display DC / reset (no chip select needed) |
| 11 | backlight (PWM) |
| 7 / 6 | rotary ring A / B |
| 17 / 18 / 15 / 0 | keys top left / top right / bottom left / bottom right (active low; 0 is the boot strap) |
| 48, 38, 39, 45, 46 | ring segments, clockwise from the top (high = on) |
| 1 / 2 / 3 | ring colour red (high = on) / green (low = on) / blue (low = on) |
| 20 | key symbols on (low) |
| 4, 19, 42, 9 | key symbol colour, top left / top right / bottom left / bottom right (low = white, floating = yellow) |
| 5, 10 | **relays in the stock firmware. Never driven by this firmware.** |
| 8 | ADC, possibly the light sensor (unconfirmed) |

The firmware only ever pulls GPIO 4, 19, 42, 9 low or leaves them floating: whether they also reach the
power-board connector is unconfirmed. GPIO 19/20 are the S3's USB pins, so native USB is not available.

Pins were taken from the behaviour of the stock firmware and then checked on one device. Other board revisions
may differ.
