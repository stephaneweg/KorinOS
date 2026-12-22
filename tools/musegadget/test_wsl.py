#!/usr/bin/env python3
"""Essai de ble_server_korin.py avec le SetupController du SDK, contre tools/musegadget/fake_btperiph.py (WSL).

  MUSEGADGET_LIB=build/pc/musegadget/root/lib python3 tools/musegadget/test_wsl.py

Vérifie : l'annonce (octets), le service GATT, le nom ; la réponse device_info rendue en notifications
découpées à la MTU ; l'erreur d'une commande inconnue ; la déconnexion vue par le SDK ; la fermeture propre.
"""
import json
import os
import sys
import tempfile
import threading
import time

LIB = os.environ["MUSEGADGET_LIB"]
sys.path.insert(0, LIB)
HERE = os.path.dirname(os.path.abspath(__file__))
work = tempfile.mkdtemp(prefix="mg-test-")
os.environ["FAKE_BTPERIPH_OUT"] = os.path.join(work, "seen.json")
os.environ["MUSEGADGET_STATE_DIR"] = os.path.join(work, "state")
wrapper = os.path.join(work, "btperiph")
with open(wrapper, "w") as f:
    f.write(f"#!/bin/sh\nexec {sys.executable} {os.path.join(HERE, 'fake_btperiph.py')}\n")
os.chmod(wrapper, 0o755)
os.environ["MUSEGADGET_BTPERIPH"] = wrapper

from musegadget import identity  # noqa: E402
from musegadget.ble_server_korin import BleServer, advertising  # noqa: E402
from musegadget.ble_setup import SetupController  # noqa: E402
from musegadget.pairing import PairingSession  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    print(("ok    " if cond else "ÉCHEC ") + what)
    if not cond:
        fails += 1


class Offline:
    def is_online(self):
        return False

    def cached_online(self):
        return False

    def current_connection_entry(self):
        return {}


ident = identity.load_or_create()
disconnected = threading.Event()
controller = None
server = BleServer(ident.ble_name, on_write=lambda p: controller.on_write(p),
                   on_disconnect=lambda: (controller.on_disconnect(), disconnected.set()))
pairing = PairingSession(node_id=ident.setup_node_id, device_id=ident.device_id, mac=ident.mac,
                         firmware_version="korin-test", sdk_token=None)
controller = SetupController(pairing=pairing, identity=ident, version="korin-test", transport=server,
                             network=Offline(), provision=lambda c, commit: None, on_complete=lambda: None)
server.open()
controller.start()
threading.Thread(target=lambda: (disconnected.wait(10), time.sleep(0.3), server.stop()), daemon=True).start()
t0 = time.monotonic()
server.run()
controller.stop()
time.sleep(0.5)
seen = json.load(open(os.environ["FAKE_BTPERIPH_OUT"]))

adv, rsp = advertising(ident.ble_name)
check(len(adv) == 26, f"annonce de 26 octets ({len(adv)})")
check(seen["adv"] == adv.hex() and seen["rsp"] == rsp.hex(), "annonce et réponse au scan envoyées telles quelles")
check(adv.hex().startswith("020106" + "1107" + "0c245fcf4e31468bcf46ea381c3ddd7f"), "drapeaux puis UUID du service")
check(adv.hex().endswith("04ffffff00"), "données du fabricant 0xFFFF, drapeau 0")
check(rsp[1] == 0x09 and rsp[2:].decode() == ident.ble_name, f"nom complet {ident.ble_name}")
check(seen.get("name") == ident.ble_name, "nom GAP = nom annoncé")
check(seen["commands"][:2] == ["status", "claim"], "status puis claim")
check(seen["commands"].count("char") == 2 and "adv-on" in seen["commands"], "deux caractéristiques, annonce")
msgs = [m for m in seen["messages"]]
info = next((json.loads(m) for m in msgs if m.startswith("{") and '"device_info"' in m), None)
check(info is not None, "device_info reçu par le téléphone")
if info:
    check(info.get("node_id") == ident.setup_node_id, "node_id du device_info")
    check(info.get("network_ready") is False, "network_ready faux (hors ligne)")
check(seen["notifications"] >= 2, f"réponse découpée en {seen['notifications']} notifications (MTU 185)")
check(any(m == "error_encryption_required" for m in msgs), "wifi_scan en clair : error_encryption_required")
check(disconnected.is_set(), "déconnexion vue par le SDK")
check(seen["commands"][-3:] == ["adv-off", "release", "quit"], f"fermeture : {seen['commands'][-3:]}")
check(time.monotonic() - t0 < 15, "fini à temps")
print(f"{fails} échec(s)")
sys.exit(1 if fails else 0)
