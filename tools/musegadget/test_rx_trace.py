#!/usr/bin/env python3
"""Essai du journal des écritures BLE de ble_server_korin.py (_RxTrace), sans le SDK ni btdev.

  python3 tools/musegadget/test_rx_trace.py

Vérifie : la taille et le morceau de chaque écriture, jamais son contenu ; le message complet sans
avertissement ; le message resté incomplet ; le message suivant commencé avant la fin ; le morceau hors d'ordre.
"""
import logging
import os
import sys
import time
import types

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "..", "..", "src", "apps", "musegadget")

# ble_server_korin.py n'a besoin, du SDK, que de deux noms
pkg = types.ModuleType("musegadget")
pkg.__path__ = [SRC]
framing = types.ModuleType("musegadget.ble_framing")
framing.CHUNK_STAGGER_S, framing.MAX_PACKET_BYTES = 0.05, 160
setup = types.ModuleType("musegadget.ble_setup")
setup.BluetoothUnavailable = type("BluetoothUnavailable", (Exception,), {})
sys.modules.update({"musegadget": pkg, "musegadget.ble_framing": framing, "musegadget.ble_setup": setup})

from musegadget import ble_server_korin  # noqa: E402


class Seen(logging.Handler):
    def __init__(self):
        super().__init__()
        self.lines = []

    def emit(self, record):
        self.lines.append((record.levelname, record.getMessage()))


seen = Seen()
ble_server_korin.log.addHandler(seen)
ble_server_korin.log.setLevel(logging.INFO)
fails = 0


def check(cond, what):
    global fails
    print(("ok    " if cond else "ÉCHEC ") + what)
    if not cond:
        fails += 1


def chunk(i, n, body=b"mgst_SECRET"):
    return bytes([0xFE, i, n]) + body


def warnings():
    return [m for lvl, m in seen.lines if lvl == "WARNING"]


t = ble_server_korin._RxTrace(after_s=0.3)
t.write(b'{"action":"get_device_info"}', True)
check(seen.lines[-1] == ("INFO", "BLE : écriture de 28 octets (requête)"), "écriture simple : taille, requête")

seen.lines.clear()
for i in range(3):
    t.write(chunk(i, 3), False)
time.sleep(0.5)
check([m for _, m in seen.lines][1] == "BLE : écriture de 14 octets (commande), morceau 2/3", "morceau 2/3")
check(not warnings(), "message en 3 morceaux complet : aucun avertissement")
check(not any("SECRET" in m or "6d6773" in m for _, m in seen.lines), "le contenu n'est jamais écrit")

seen.lines.clear()
t.write(chunk(0, 3), False)
t.write(chunk(1, 3), False)
time.sleep(0.5)
check(warnings() == ["BLE : message incomplet, 2/3 morceaux reçus (plus rien depuis 0 s)"], "message incomplet signalé")

seen.lines.clear()
t.write(chunk(0, 2), False)
check(warnings() == ["BLE : message précédent incomplet (2/3 morceaux)"], "message suivant avant la fin du précédent")
t.write(chunk(1, 2), False)
time.sleep(0.5)
check(len(warnings()) == 1, "puis complet : pas d'autre avertissement")

seen.lines.clear()
t.write(chunk(0, 3), False)
t.write(chunk(2, 3), False)
check(warnings() == ["BLE : morceau 3/3 hors d'ordre (attendu 2/3)"], "morceau hors d'ordre")
t.reset()
time.sleep(0.5)
check(len(warnings()) == 1, "déconnexion : plus d'avertissement en attente")

print("échecs :", fails)
sys.exit(1 if fails else 0)
