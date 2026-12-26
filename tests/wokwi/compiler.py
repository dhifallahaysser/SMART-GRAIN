"""Compile les deux programmes ESP32 pour l'émulateur Wokwi.

    python tests/wokwi/compiler.py [capteurs|actionneurs]

Le code d'origine n'est pas modifié : une copie temporaire reçoit seulement le Wi-Fi virtuel
de Wokwi, l'adresse du PC et un délai MQTT plus long. À relancer après chaque modification d'un fichier .ino.
"""
import os, re, shutil, subprocess, sys, tempfile
from pathlib import Path

ICI = Path(__file__).resolve().parent
RACINE = ICI.parents[1]
CLI = shutil.which('arduino-cli') or r'C:\Program Files\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
REGLAGES = {'WIFI_SSID': 'Wokwi-GUEST', 'WIFI_PASSWORD': '', 'MQTT_SERVER': 'host.wokwi.internal'}

if not os.path.exists(CLI):
    raise SystemExit('arduino-cli introuvable : installez Arduino IDE 2.')
for nom in sys.argv[1:] or ['capteurs', 'actionneurs']:
    sketch = f'esp32_{nom}'
    code = (RACINE / sketch / f'{sketch}.ino').read_text(encoding='utf-8')
    for cle, valeur in REGLAGES.items():
        code, n = re.subn(rf'(const char\*\s+{cle}\s*=\s*)"[^"]*"', lambda m: f'{m[1]}"{valeur}"', code)
        if n != 1:
            raise SystemExit(f'{sketch}.ino : réglage {cle} introuvable')
    # L'émulateur est plus lent que le temps réel : sans cela, Mosquitto croit la carte déconnectée
    code, n = re.subn(r'(\n\s*)(mqtt\.setServer\()', r'\1mqtt.setKeepAlive(300);\1\2', code)
    if n != 1:
        raise SystemExit(f'{sketch}.ino : mqtt.setServer introuvable')
    travail = Path(tempfile.gettempdir()) / 'silo_wokwi' / sketch
    travail.mkdir(parents=True, exist_ok=True)
    (travail / f'{sketch}.ino').write_text(code, encoding='utf-8')
    for h in (RACINE / sketch).glob('*.h'):
        shutil.copy(h, travail)
    sortie = travail.parent / f'build_{nom}'
    print(f'Compilation de {sketch} (plusieurs minutes la première fois)...', flush=True)
    r = subprocess.run([CLI, 'compile', '--fqbn', 'esp32:esp32:esp32', '--jobs', '4', '--build-path', str(sortie), str(travail)])
    if r.returncode:
        raise SystemExit(r.returncode)
    shutil.copy(sortie / f'{sketch}.ino.merged.bin', ICI / nom / 'firmware.bin')
    shutil.copy(sortie / f'{sketch}.ino.elf', ICI / nom / 'firmware.elf')
    print(f'{nom} : OK', flush=True)
