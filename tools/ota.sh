#!/bin/sh
# Spielt firmware/build/gknob.bin per WLAN auf. Aufruf: tools/ota.sh <IP des Knobs>
set -eu
[ $# -eq 1 ] || { echo "Aufruf: $0 <IP>" >&2; exit 2; }
bin="$(dirname "$0")/../firmware/build/gknob.bin"
exec curl -sS --fail-with-body -m 120 -H "X-Gknob-Update: 1" -H "Expect:" --data-binary @"$bin" -w '\n' "http://$1/update"
