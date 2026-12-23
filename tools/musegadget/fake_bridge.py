#!/bin/python3
"""Un faux `musegadget ui` pour essayer la fenêtre MuseGadget sans Muse (QEMU) : il rejoue des événements.

  MUSEGADGET_BRIDGE=/home/mgtest/fake_bridge.py /apps/musegadget.app/main
  FAKE_MODE=setup : pas de clé, pas appairé (le volet Installation) ; sinon une Muse reliée qui répond et parle.

L'avatar d'essai (avatar_test.png, à côté de ce script) est dessiné par make_avatar() : des dégradés, rien d'une
vraie Muse. Le script écrit les commandes reçues dans /tmp/fake_bridge.log.
"""
import json
import math
import os
import struct
import sys
import threading
import time
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
LOG = open("/tmp/fake_bridge.log", "a")


def emit(**ev):
    sys.stdout.write(json.dumps(ev, ensure_ascii=False) + "\n")
    sys.stdout.flush()


def make_avatar(path, n=240):
    """Un PNG de n x n : un fond dégradé et une forme ronde douce (aucun visage réel)."""
    rows = []
    for y in range(n):
        row = bytearray([0])
        for x in range(n):
            u, v = x / n, y / n
            r = 70 + 120 * u
            g = 60 + 90 * (1 - v)
            b = 150 + 90 * v
            d = math.hypot(u - 0.5, v - 0.42)
            k = max(0.0, 1 - d / 0.28)
            r, g, b = r + (250 - r) * k * 0.8, g + (200 - g) * k * 0.8, b + (170 - b) * k * 0.8
            row += bytes((int(r), int(g), int(b)))
        rows.append(bytes(row))
    raw = zlib.compress(b"".join(rows), 9)

    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0)) + chunk(b"IDAT", raw) \
        + chunk(b"IEND", b"")
    open(path, "wb").write(png)


def commands():
    for line in sys.stdin:
        LOG.write(line)
        LOG.flush()
        try:
            c = json.loads(line)
        except ValueError:
            continue
        if c.get("cmd") == "send":
            emit(ev="msg", role="user", id="u-%d" % time.time(), text=c.get("text", ""), done=True)
        elif c.get("cmd") == "pair":
            emit(ev="pair", state="open", text="Setup open")
        elif c.get("cmd") == "token":
            emit(ev="info", version="0.1.0", ble_name="MuseGadget3F2A1C", node_id="gadget-3f2a1c", token="set",
                 paired=False)
    os._exit(0)


threading.Thread(target=commands, daemon=True).start()
if os.environ.get("FAKE_MODE") == "setup":
    emit(ev="info", version="0.1.0", ble_name="MuseGadget3F2A1C", node_id="gadget-3f2a1c", token="none", paired=False)
    emit(ev="service", state="stopped", muse_name=None, detail="")
    emit(ev="log", text="pair: Setup open for 10 minutes. In the Muse app, add a device")
    while True:
        time.sleep(1)

avatar = os.path.join("/tmp", "avatar_test.png")
make_avatar(avatar)
emit(ev="info", version="0.1.0", ble_name="MuseGadget3F2A1C", node_id="gadget-3f2a1c", token="set", paired=True)
emit(ev="service", state="starting", muse_name=None, detail="")
time.sleep(3)
emit(ev="service", state="connecting", muse_name=None, detail="")
time.sleep(4)
emit(ev="service", state="connected", muse_name="Aurore", detail="")
emit(ev="avatar", path=avatar, name="Aurore")
time.sleep(2)
emit(ev="msg", role="user", id="u1", text="Quelle place reste-t-il sur le disque ?", done=True)
emit(ev="status", code="thinking", text="Elle regarde le disque")
time.sleep(5)
emit(ev="status", code="", text="")
reply = ("Il reste 41 Go libres sur / (ext4), sur 128 Go. Le plus gros dossier de votre compte est "
         "Musique (12 Go). Voulez-vous que je liste les fichiers de plus de 1 Go ?")
words = reply.split(" ")
for i in range(1, len(words) + 1, 3):
    emit(ev="msg", role="muse", id="m1", text=" ".join(words[:i]), done=False)
    time.sleep(0.4)
emit(ev="msg", role="muse", id="m1", text=reply, done=True)
time.sleep(3)
emit(ev="voice", state="connecting")
time.sleep(1)
for k in range(40):
    emit(ev="voice", state="listening", level=round(abs(math.sin(k / 3)), 2))
    time.sleep(0.1)
emit(ev="voice", state="speaking")
time.sleep(30)
emit(ev="voice", state="idle")
while True:
    time.sleep(1)
