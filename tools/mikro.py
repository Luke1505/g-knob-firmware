#!/usr/bin/env python3
"""Meldet dem Knob den Mikrofon-Stand und uebernimmt die Stummtaste des Elgato Wave:3.

Die Taste schaltet nur im Mikrofon stumm und meldet Linux nichts. Erkennbar ist sie daran, dass das
Wave:3 dann exakt Nullen liefert. Vom Ton wird nur das ausgewertet, nichts gespeichert oder gesendet.
Wird am PC oder Knob wieder laut geschaltet, hebt der Dienst auch die Tastenstummschaltung auf
(Stummschalter des Wave:3 kurz aus und wieder ein). Stumm schaltet der PC das Wave:3 nie, sonst
waere die Taste danach nicht mehr zu erkennen.

Aufruf: mikro.py [IP des Knobs]
"""
import os
import subprocess
import sys
import threading
import time
import urllib.request

BLOCK = 24000          # 0,25 s bei 48 kHz, 16 Bit, mono
NULL_BLOCKS = 2        # so viele reine Nullbloecke gelten als "Taste stumm"
ENV = dict(os.environ, LC_ALL="C")


def decide(prev, main, wave_soft, level):
    """Reine Logik. prev = (main, hw); level: True = digital null, False = Signal, None = unbekannt.

    Rueckgabe: (Soll fuer das Standardmikrofon, Wave:3-Softwarestumm aufheben?, Tastenstumm aufheben?,
    neuer prev, Stand fuer den Knob)
    """
    prev_main, prev_hw = prev
    hw = prev_hw if wave_soft else level  # bei Softwarestumm sagt das Signal nichts ueber die Taste
    want = main
    if hw is True and prev_hw is not True:
        want = True       # Taste: stumm
    elif hw is False and prev_hw is True:
        want = False      # Taste: wieder laut
    unmuted_here = prev_main is True and not want  # gerade am PC oder Knob (oder per Taste) laut geschaltet
    release = wave_soft and unmuted_here
    kick = hw is True and unmuted_here and not wave_soft
    if kick:
        hw = None  # neu messen; bleibt es null, gilt wieder "stumm"
    shown = want or hw is True or (wave_soft and not release)
    return want, release, kick, (want, hw), shown


def pactl(*args):
    return subprocess.run(["pactl", *args], capture_output=True, text=True, env=ENV, timeout=5).stdout


def is_muted(source):
    out = pactl("get-source-mute", source)
    return True if "yes" in out else False if "no" in out else None


def wave_source():
    for line in pactl("list", "sources", "short").splitlines():
        name = line.split("\t")[1] if "\t" in line else ""
        if name.startswith("alsa_input.") and "Elgato" in name and "Wave_3" in name:
            return name
    return None


class Level(threading.Thread):
    def __init__(self, wake):
        super().__init__(daemon=True)
        self.wake, self.value, self.name_ = wake, None, None

    def set(self, value):
        if value != self.value:
            self.value = value
            self.wake.set()

    def run(self):
        while True:
            name = wave_source()
            if name:
                self.name_ = name
                p = subprocess.Popen(["parec", "-d", name, "--raw", "--format=s16le", "--rate=48000",
                                      "--channels=1", "--latency-msec=50", "--client-name=G-Knob Mikrofontaste",
                                      "--property=node.dont-move=true"], stdout=subprocess.PIPE)
                p.stdout.read(BLOCK * 4)  # Anlauf kann Nullen enthalten
                nulls = 0
                while True:
                    data = p.stdout.read(BLOCK)
                    if len(data) < BLOCK:
                        break
                    nulls = 0 if data.count(0) < len(data) else nulls + 1
                    if nulls == 0:
                        self.set(False)
                    elif nulls >= NULL_BLOCKS:
                        self.set(True)
                p.kill()
                p.wait()
            self.name_ = None
            self.set(None)  # Mikrofon weg: nichts annehmen
            time.sleep(3)


def watch_events(wake):
    p = subprocess.Popen(["pactl", "subscribe"], stdout=subprocess.PIPE, text=True, env=ENV)
    for line in p.stdout:
        if " on source #" in line or " on server" in line:
            wake.set()
    os._exit(1)  # pactl beendet: der Dienst startet neu


def main():
    if len(sys.argv) != 2:
        sys.exit("Aufruf: mikro.py <IP des Knobs>")
    ip = sys.argv[1]
    wake = threading.Event()
    level = Level(wake)
    level.start()
    threading.Thread(target=watch_events, args=(wake,), daemon=True).start()
    prev, sent, sent_at = (None, None), None, 0.0
    while True:
        wake.wait(5)
        wake.clear()
        name, value = level.name_, level.value
        state = is_muted("@DEFAULT_SOURCE@")
        if state is None:
            continue
        soft = name is not None and is_muted(name) is True
        want, release, kick, prev, shown = decide(prev, state, soft, value)
        if want != state:
            pactl("set-source-mute", "@DEFAULT_SOURCE@", "1" if want else "0")
        if release:
            pactl("set-source-mute", name, "0")
            wake.set()
        if kick and name:
            pactl("set-source-mute", name, "1")
            time.sleep(0.3)
            pactl("set-source-mute", name, "0")
            time.sleep(1.5)  # dem Pegel Zeit geben
            wake.set()
        if shown != sent or time.monotonic() - sent_at >= 15:
            request = urllib.request.Request(f"http://{ip}/mic", data=b"mic=1" if shown else b"mic=0",
                                             headers={"X-Gknob-Update": "1"})
            try:
                urllib.request.urlopen(request, timeout=2).close()
            except OSError:
                pass  # Knob gerade nicht erreichbar
            sent, sent_at = shown, time.monotonic()


if __name__ == "__main__":
    main()
