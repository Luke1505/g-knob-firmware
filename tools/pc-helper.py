#!/usr/bin/env python3
"""Zeigt Titel, Lautstaerke und Mikrofonstatus des PCs auf dem Knob und schaltet das Mikrofon stumm.

Aufruf: tools/pc-helper.py <IP des Knobs>     (beenden mit Strg+C)
Braucht wpctl (PipeWire) und playerctl. Titel gehen unverschluesselt durchs eigene WLAN.
"""
import subprocess
import sys
import time
import urllib.parse
import urllib.request

SINK, SOURCE = "@DEFAULT_AUDIO_SINK@", "@DEFAULT_AUDIO_SOURCE@"


def run(*cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=3).stdout
    except (OSError, subprocess.TimeoutExpired):
        return ""


def parse_volume(text):
    parts = text.split()
    if len(parts) < 2 or parts[0] != "Volume:":
        return None, False
    return round(float(parts[1].replace(",", ".")) * 100), "[MUTED]" in parts


def payload(out):
    line = out["playerctl"].strip("\n").split("\t")
    state, artist, title = line if len(line) == 3 else ("", "", "")
    vol, _ = parse_volume(out["sink"])
    _, muted = parse_volume(out["source"])
    return {"state": state, "artist": artist[:60], "title": title[:90],
            "vol": str(-1 if vol is None else vol), "mic": "1" if muted else "0"}


def read():
    return {"playerctl": run("playerctl", "metadata", "--format", "{{status}}\t{{artist}}\t{{title}}"),
            "sink": run("wpctl", "get-volume", SINK), "source": run("wpctl", "get-volume", SOURCE)}


def main():
    if len(sys.argv) != 2:
        sys.exit("Aufruf: pc-helper.py <IP des Knobs>")
    url, online = f"http://{sys.argv[1]}/pc", None
    print("PC-Helfer laeuft, beenden mit Strg+C", flush=True)
    while True:
        try:
            req = urllib.request.Request(url, data=urllib.parse.urlencode(payload(read())).encode(),
                                         headers={"X-Gknob-Update": "1"})
            with urllib.request.urlopen(req, timeout=4) as r:
                answer = r.read(16).decode(errors="replace").strip()
            if answer == "mic":  # Taste am Knob: einzige Aktion, die der Knob am PC ausloesen kann
                run("wpctl", "set-mute", SOURCE, "toggle")
            ok = True
        except OSError:
            ok = False
        if ok != online:
            print("Knob verbunden" if ok else "Knob nicht erreichbar", flush=True)
            online = ok
        time.sleep(1 if ok else 5)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
