#!/usr/bin/env python3
"""Schreibt Zugangsdaten fest in die Firmware (firmware/main/secrets.h, nie in Git).

Aufruf: tools/hardcode.py [IP des Knobs] [--nochmal]
--nochmal baut und spielt mit der vorhandenen secrets.h auf, ohne etwas zu fragen.
Mit IP wird danach gebaut und per WLAN aufgespielt. Nichts davon wird angezeigt.
Die Werte stehen dann im Klartext in secrets.h, in firmware/build/ und auf dem Knob.
"""
import getpass
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.environ.get("SECRETS_OUT", os.path.join(ROOT, "firmware", "main", "secrets.h"))
DEFAULTS = os.environ.get("DEFAULTS_FILE", os.path.join(ROOT, "firmware", "main", "defaults.h"))

RULES = {
    "url": r"https://[A-Za-z0-9.:-]{1,100}",
    "token": r"[A-Za-z0-9._-]{20,400}",
    "key": r"[A-Za-z0-9._-]{16,128}",
}


def check(kind, value, name):
    if value and not re.fullmatch(RULES[kind], value):
        sys.exit(f"{name}: ungueltiges Format, nichts geschrieben.")
    return value


def error_lines(log):
    """Die aussagekraeftigen Zeilen eines Baulogs, Zugangsdaten unkenntlich."""
    lines = [l for l in log.splitlines() if re.search(r"error|FAILED|ninja:", l)] or log.splitlines()[-15:]
    return [re.sub(r"(SECRET_[A-Z_]+\s+)\S.*|eyJ[\w.-]+", lambda m: (m.group(1) or "") + "<verborgen>", l)[:200]
            for l in lines[:15]]


def build_and_upload(ip):
    build = 'cd "$1/firmware" && . "$HOME/esp/esp-idf/export.sh" >/dev/null && idf.py reconfigure build 2>&1'
    print("Baue die Firmware, das dauert ein paar Minuten ...", flush=True)
    done = subprocess.run(["bash", "-c", build, "bash", ROOT], stdout=subprocess.PIPE, text=True, errors="replace")
    if done.returncode:
        print("\n".join(error_lines(done.stdout)))
        sys.exit("Bau fehlgeschlagen, nichts aufgespielt.")
    # Gegenprobe ohne Geheimnisse: steht die eingebaute Adresse wirklich im Abbild?
    with open(OUT) as f:
        url = re.search(r'#define SECRET_HA_URL "([^"]*)"', f.read())
    with open(os.path.join(ROOT, "firmware", "build", "gknob.bin"), "rb") as f:
        if url and url.group(1).encode() not in f.read():
            sys.exit("Die Werte sind nicht im Abbild, nichts aufgespielt.")
    subprocess.run([os.path.join(ROOT, "tools", "ota.sh"), ip], check=True)


def touch_defaults():
    # ninja merkt sich keine Header, die beim letzten Bau fehlten: Einbinder neu uebersetzen
    os.utime(DEFAULTS)


def main():
    args = [a for a in sys.argv[1:] if a != "--nochmal"]
    if "--nochmal" in sys.argv:
        if not os.path.exists(OUT):
            sys.exit("Noch keine secrets.h vorhanden, bitte ohne --nochmal starten.")
        touch_defaults()
        if args:
            build_and_upload(args[0])
        return
    url = check("url", input("Home-Assistant-Adresse (https://..., leer = ohne): ").strip().rstrip("/"), "Adresse")
    entities = ""  # leer: der Knob holt sich alle Geraete selbst
    token = check("token", getpass.getpass("Home-Assistant-Token (unsichtbar, leer = ohne): ").strip(), "Token")
    values = {"HA_URL": url, "HA_ENTITIES": entities, "HA_TOKEN": token}
    fd = os.open(OUT, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        os.fchmod(f.fileno(), 0o600)
        f.write("// Von tools/hardcode.py erzeugt. Enthaelt Zugangsdaten: nie in Git.\n#pragma once\n")
        f.writelines(f'#define SECRET_{k} "{v}"\n' for k, v in values.items())
    touch_defaults()
    print("Gespeichert.")
    if args:
        build_and_upload(args[0])


if __name__ == "__main__":
    main()
