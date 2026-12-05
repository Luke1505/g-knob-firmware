#!/usr/bin/env python3
"""Richtet Home Assistant am Knob ein. Das Token wird verdeckt abgefragt, nie gespeichert oder angezeigt.

Aufruf: tools/ha-setup.py <IP des Knobs>
Uebertragung per HTTP im eigenen WLAN; der Knob speichert das Token unverschluesselt.
"""
import getpass
import sys
import urllib.error
import urllib.parse
import urllib.request


def main():
    if len(sys.argv) != 2:
        sys.exit("Aufruf: ha-setup.py <IP des Knobs>")
    url = input("Adresse von Home Assistant (https://...): ").strip()
    entities = input("Geraete-IDs (Enter = alle automatisch): ").strip()
    token = getpass.getpass("Token (Eingabe bleibt unsichtbar): ").strip()
    body = urllib.parse.urlencode({"url": url, "entities": entities, "token": token}).encode()
    req = urllib.request.Request(f"http://{sys.argv[1]}/ha", data=body, headers={"X-Gknob-Update": "1"})
    try:
        with urllib.request.urlopen(req, timeout=20) as r:
            print(r.read().decode(errors="replace"))
    except urllib.error.HTTPError as e:
        sys.exit(f"Abgelehnt ({e.code}): {e.read().decode(errors='replace')}")
    except OSError as e:
        sys.exit(f"Knob nicht erreichbar: {e}")


if __name__ == "__main__":
    main()
