#!/bin/sh
# Koppelt den G-Knob neu, damit der PC alle Meldungen (auch die Mikrofontaste) abonniert.
set -u
ip=${1:?Aufruf: neu-koppeln.sh <IP des Knobs>}
mac=$(bluetoothctl devices | awk '$3 == "G-Knob" {print $2; exit}')
[ -n "$mac" ] && bluetoothctl remove "$mac" >/dev/null && echo "Alte Kopplung entfernt."
echo "Suche den Knob (bis 20 s) ..."
bluetoothctl --timeout 20 scan on >/dev/null 2>&1
mac=$(bluetoothctl devices | awk '$3 == "G-Knob" {print $2; exit}')
[ -n "$mac" ] || { echo "Nicht gefunden. In den Bluetooth-Einstellungen 'G-Knob' koppeln."; exit 1; }
bluetoothctl --timeout 25 pair "$mac"
bluetoothctl trust "$mac" >/dev/null
bluetoothctl --timeout 15 connect "$mac" >/dev/null 2>&1
sleep 5
bluetoothctl info "$mac" | grep -E 'Paired|Connected'
echo "Abonnierte Meldungen laut Knob: $(curl -s -m 4 "http://$ip/status" | grep -o '"ble_abos":\[[0-9,]*\]')"
