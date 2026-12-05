#!/bin/sh
# Richtet den kleinen Hintergrunddienst ein, der dem Knob den Mikrofon-Stand meldet.
# Aufruf: tools/mikro-einrichten.sh <IP des Knobs>   Rueckgaengig: tools/mikro-einrichten.sh --entfernen
set -eu
dir=$(cd "$(dirname "$0")" && pwd)
target=${MIKRO_TARGET:-$HOME/.local/share/gknob/mikro.py}
units=${UNIT_DIR:-$HOME/.config/systemd/user}
unit=gknob-mikro.service
ip=${1:-}

if [ "${1:-}" = "--entfernen" ]; then
    systemctl --user disable --now "$unit" 2>/dev/null || true
    rm -f "$units/$unit" "$target"
    systemctl --user daemon-reload
    echo "Dienst entfernt."
    exit 0
fi

[ -n "$ip" ] || { echo "Aufruf: $0 <IP des Knobs>" >&2; exit 2; }
mkdir -p "$(dirname "$target")"
install -m 755 "$dir/mikro.py" "$target"
mkdir -p "$units"
cat > "$units/$unit" <<UNIT
[Unit]
Description=G-Knob: Mikrofon-Stand melden
After=pipewire-pulse.service

[Service]
ExecStart=/usr/bin/python3 "$target" $ip
Restart=always
RestartSec=5

[Install]
WantedBy=default.target
UNIT
systemctl --user daemon-reload
systemctl --user enable "$unit"
systemctl --user restart "$unit"
echo "Dienst $unit laeuft: $(systemctl --user is-active "$unit")"
