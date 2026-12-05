# Configuration

## Wi-Fi

On first start the knob opens its own network `G-Knob-XXXX` with a random password shown on the display.
Join it, open `http://192.168.4.1`, enter your Wi-Fi. Hold the bottom left key for 5 s to forget it.

## Home Assistant

Needs an `https://` address and a long-lived access token (profile → Security). Use a dedicated, non-admin user.

- Web page: scan the QR code on the Home page, or open `http://<knob-ip>/`.
- From the PC: `tools/ha-setup.py <knob-ip>` (token is typed hidden).
- Built in at compile time: `tools/hardcode.py <knob-ip>` writes `firmware/main/secrets.h` (ignored by git),
  builds and uploads. `tools/hardcode.py <knob-ip> --nochmal` rebuilds with the existing values.

Without an entity list the knob discovers lights, covers, climate, media players, fans, scenes and switches
itself, grouped by area. A weather entity shows on the clock.

## Bluetooth

Pair `G-Knob` in your OS. It sends media keys and a microphone mute key. After firmware changes that add Bluetooth
functions, re-pair: `tools/neu-koppeln.sh <knob-ip>` (Linux, BlueZ).

## Microphone state (Linux, PipeWire)

The knob cannot ask the PC whether the mic is muted. An optional user service reports it:

```bash
tools/mikro-einrichten.sh <knob-ip>
```

Remove it with `tools/mikro-einrichten.sh --entfernen`. With an **Elgato Wave:3** plugged in, its mute button also
mutes the default source: the button is invisible to Linux, so the service listens to the mic and treats exact
digital silence as "muted" (nothing is stored or sent). Unmuting on the PC or knob releases the button mute;
muting there leaves the Wave:3 light white.

## Optional PC helper

`tools/pc-helper.py <knob-ip>` shows title and volume of the PC on the music page (needs `playerctl`, `wpctl`).

## Other settings

Time zone: `TIMEZONE` in `firmware/main/main.c` (default Europe/Berlin).

## Status

`http://<knob-ip>/status` returns version, uptime, memory and connection state as JSON.

## Security

- Updates (`/update`), settings and status pages are **unauthenticated plain HTTP**. Requests from foreign web
  pages are rejected, but anyone on your LAN can upload firmware, and with it read your Wi-Fi password and token.
  Run the knob only in a network you trust, or add authentication.
- Bluetooth pairs without a code ("just works").
- Credentials are stored unencrypted in flash.
