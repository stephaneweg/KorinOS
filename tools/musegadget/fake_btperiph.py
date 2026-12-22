#!/usr/bin/env python3
"""Un faux btperiph pour essayer ble_server_korin.py et l'installation du SDK hors de Korin (WSL).

Il répond au protocole de btperiph (src/bin/btperiph) comme le ferait btd, et joue un téléphone sans radio :
dès l'annonce, il se connecte, négocie la MTU, s'abonne à TX, écrit la demande get_device_info découpée comme
l'app Muse, rassemble les notifications, puis se déconnecte. Ce qu'il a vu va en JSON dans FAKE_BTPERIPH_OUT.
Usage : tools/musegadget/test_wsl.sh
"""
import json
import os
import sys
import threading
import time

sys.path.insert(0, os.environ["MUSEGADGET_LIB"])
from musegadget.ble_framing import ChunkAssembler, encode_chunks  # noqa: E402

OUT = os.environ["FAKE_BTPERIPH_OUT"]
MTU = int(os.environ.get("FAKE_MTU", "185"))
lock = threading.Lock()
seen = {"commands": [], "notifications": 0, "messages": [], "adv": None, "rsp": None}
handles = {}
next_handle = [10]
assembler = ChunkAssembler()


def emit(line):
    with lock:
        sys.stdout.write(line + "\n")
        sys.stdout.flush()


def save():
    with open(OUT, "w") as f:
        json.dump(seen, f)


def phone():
    time.sleep(0.2)
    emit("ev connect c6:05:04:03:02:01")
    emit(f"ev mtu {MTU}")
    emit(f"ev sub {handles['tx']} 1")
    for packet in encode_chunks(json.dumps({"action": "get_device_info"}).encode(), MTU):
        emit(f"ev write {handles['rx']} 0 {packet.hex()}")
    for _ in range(100):  # jusqu'à 5 s
        if seen["messages"]:
            break
        time.sleep(0.05)
    # une commande sensible en clair (avec réponse) : refusée en clair
    emit(f"ev write {handles['rx']} 1 " + json.dumps({"action": "wifi_scan"}).encode().hex())
    time.sleep(0.5)
    emit("ev disconnect 19")
    save()


def main():
    for line in sys.stdin:
        words = line.split()
        if not words:
            continue
        seen["commands"].append(words[0])
        cmd = words[0]
        if cmd == "status":
            emit("ok ready connected=0 mtu=23 sim=1 addr=11:22:33:44:55:66 manufacturer=2 owner=0")
        elif cmd in ("claim", "release", "adv-off", "disconnect"):
            emit("ok")
        elif cmd == "service":
            emit("ok 6")
        elif cmd == "char":
            h = next_handle[0]
            next_handle[0] += 3
            handles["rx" if "write" in words[2] else "tx"] = h
            emit(f"ok {h}")
        elif cmd == "name":
            seen["name"] = line.split(" ", 1)[1].strip()
            emit("ok")
        elif cmd == "adv":
            seen["adv"], seen["rsp"] = words[1], words[2]
            emit("ok")
        elif cmd == "adv-on":
            emit("ok")
            threading.Thread(target=phone, daemon=True).start()
        elif cmd == "notify":
            value = bytes.fromhex(words[2]) if words[2] != "-" else b""
            if len(value) > MTU - 3:
                emit("err inval -22")
                continue
            seen["notifications"] += 1
            msg = assembler.feed(value)
            if msg is not None:
                seen["messages"].append(msg.decode("utf-8", "replace"))
            emit("ok")
        elif cmd == "quit":
            emit("ok")
            break
        else:
            emit("err inval commande")
    save()


main()
