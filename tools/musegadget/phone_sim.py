#!/bin/python3
"""Un téléphone simulé, sur Korin, contre « btd sim » : ce que fait l'app Muse au début de l'installation.

À lancer sur Korin (essai sous QEMU, tools/musegadget/qemu_test.sh) pendant que « musegadget pair » annonce :
lit l'annonce, se connecte, négocie la MTU, découvre le service GATT par ATT, s'abonne à TX, écrit
get_device_info (découpé, écritures avec réponse) et rassemble la réponse notifiée, lit le nom GAP, puis se
déconnecte et vérifie que l'annonce reprend. Tout passe par btdev (ops sim-* du service bt), btd, l'hôte
BLE et le contrôleur simulé : seule la radio manque.
"""
import json
import subprocess
import sys
import time

sys.path.insert(0, "/lib")
from musegadget.ble_framing import ChunkAssembler, encode_chunks  # noqa: E402

SVC = bytes.fromhex("7fdd3d1c38ea46cf8b46314ecf5f240c")[::-1]
RX = bytes.fromhex("4d59302928a24a6ea1f03c2d5e8f9b01")[::-1]
TX = bytes.fromhex("d75dc4ca7b2b4e9c8f0a1d2e3f4a5b6c")[::-1]
MTU = 185
fails = 0


def check(cond, what):
    global fails
    print(("ok    " if cond else "ÉCHEC ") + what, flush=True)
    if not cond:
        fails += 1
    return cond


p = subprocess.Popen(["/bin/btdev"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)


def call(c):
    p.stdin.write(c + "\n")
    p.stdin.flush()
    return p.stdout.readline().strip()


notes = []


def recv(timeout=3.0):
    """La prochaine PDU ATT qui n'est pas une notification (les notifications vont dans notes)."""
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        r = call("sim-recv")
        if r.startswith("ok "):
            _, cid, h = r.split(" ")
            pdu = b"" if h == "-" else bytes.fromhex(h)
            if int(cid) == 4 and pdu[:1] == b"\x1b":
                notes.append(pdu)
                continue
            return int(cid), pdu
        time.sleep(0.02)
    return None, b""


def att(pdu):
    r = call(f"sim-send 4 {pdu.hex()}")
    if r != "ok":
        return b""
    cid, rsp = recv()
    return rsp if cid == 4 else b""


def u16(v):
    return v.to_bytes(2, "little")


# l'annonce
adv = rsp = ""
for _ in range(120):
    r = call("sim-adv").split()
    if len(r) == 4 and r[1] == "1":
        adv, rsp = r[2], r[3]
        break
    time.sleep(0.5)
check(bool(adv), "annonce en cours")
a = bytes.fromhex(adv) if adv not in ("", "-") else b""
s = bytes.fromhex(rsp) if rsp not in ("", "-") else b""
check(SVC in a, "UUID du service d'installation dans l'annonce")
check(a.endswith(bytes([4, 0xFF, 0xFF, 0xFF, 0])), "données du fabricant 0xFFFF")
name = s[2:].decode() if len(s) > 2 and s[1] == 0x09 else ""
check(name.startswith("MuseGadget") and len(name) == 16, f"nom annoncé {name!r}")

check(call("sim-connect") == "ok", "connexion")
time.sleep(0.3)
r = att(b"\x02" + u16(MTU))
check(r[:1] == b"\x03", f"MTU échangée (serveur {int.from_bytes(r[1:3], 'little') if len(r) >= 3 else '?'})")

# services primaires
start = end = 0
h = 1
while h < 0xFFFF:
    r = att(b"\x10" + u16(h) + u16(0xFFFF) + u16(0x2800))
    if r[:1] != b"\x11":
        break
    each = r[1]
    last = h
    for i in range(2, len(r) - each + 1, each):
        s0, e0, uuid = int.from_bytes(r[i:i + 2], "little"), int.from_bytes(r[i + 2:i + 4], "little"), r[i + 4:i + each]
        if uuid == SVC:
            start, end = s0, e0
        last = e0
    h = last + 1
check(start > 0, f"service d'installation trouvé ({start}..{end})")

# caractéristiques
rx = tx = 0
h = start
while start and h <= end:
    r = att(b"\x08" + u16(h) + u16(end) + u16(0x2803))
    if r[:1] != b"\x09":
        break
    each = r[1]
    last = h
    for i in range(2, len(r) - each + 1, each):
        decl = int.from_bytes(r[i:i + 2], "little")
        props, value, uuid = r[i + 2], int.from_bytes(r[i + 3:i + 5], "little"), r[i + 5:i + each]
        if uuid == RX:
            rx = value
            check(props & 0x0C == 0x0C, "RX : écriture avec et sans réponse")
        if uuid == TX:
            tx = value
            check(props & 0x12 == 0x12, "TX : lecture et notification")
        last = decl
    h = last + 1
check(rx and tx, f"RX {rx}, TX {tx}")

# abonnement : le CCCD suit la valeur de TX
r = att(b"\x12" + u16(tx + 1) + u16(1))
check(r == b"\x13", "abonnement à TX")

# get_device_info, découpé comme l'app (écritures avec réponse)
asm = ChunkAssembler()
ok_writes = True
for packet in encode_chunks(json.dumps({"action": "get_device_info"}).encode(), MTU):
    ok_writes &= att(b"\x12" + u16(rx) + packet) == b"\x13"
check(ok_writes, "écritures acceptées")
info = None
t0 = time.monotonic()
while time.monotonic() - t0 < 5 and info is None:
    recv(0.2)
    while notes:
        n = notes.pop(0)
        if int.from_bytes(n[1:3], "little") != tx:
            continue
        m = asm.feed(n[3:])
        if m and m.startswith(b"{"):
            info = json.loads(m)
check(info is not None and info.get("type") == "device_info", "device_info reçu")
if info:
    print("      device_info :", json.dumps(info)[:300], flush=True)
    check(time.monotonic() - t0 < 3, f"en {time.monotonic() - t0:.2f} s (l'app abandonne vers 3 s)")

# une commande de 1 400 octets en morceaux de 512 octets, comme l'app Muse les écrit à sa MTU (jusqu'à 512 : plus
# que les 464 d'un message du service « bt », btd les passe en deux, BT_EV_MORE) ; ici par écritures longues
# (Prepare Write par 180 octets, puis Execute), la MTU de l'essai étant 185
big = json.dumps({"action": "get_device_info", "pad": "x" * 1360}).encode()
frags = [big[i:i + 509] for i in range(0, len(big), 509)]
ok_long = True
for i, f in enumerate(frags):
    packet = bytes([0xFE, i, len(frags)]) + f
    for off in range(0, len(packet), 180):
        r = att(b"\x16" + u16(rx) + u16(off) + packet[off:off + 180])
        ok_long &= r[:1] == b"\x17"
    ok_long &= att(b"\x18\x01") == b"\x19"
check(ok_long, f"écritures longues acceptées ({len(frags)} morceaux de {len(frags[0]) + 3} octets au plus)")
info = None
t0 = time.monotonic()
while time.monotonic() - t0 < 5 and info is None:
    recv(0.2)
    while notes:
        n = notes.pop(0)
        if int.from_bytes(n[1:3], "little") != tx:
            continue
        m = asm.feed(n[3:])
        if m and m.startswith(b"{"):
            info = json.loads(m)
check(info is not None and info.get("type") == "device_info",
      f"commande de {len(big)} octets en morceaux de 512 : {(info or {}).get('type') or (info or {}).get('status')}")

# le nom GAP
r = att(b"\x08" + u16(1) + u16(0xFFFF) + u16(0x2A00))
check(r[:1] == b"\x09" and r[4:].decode(errors="replace") == name, "nom GAP = nom annoncé")

# appairage refusé au niveau du lien (l'appairage Muse est applicatif)
call("sim-send 6 01030001100707")
cid, r = recv()
check(cid == 6 and r == b"\x05\x05", "SMP : Pairing Not Supported")

# déconnexion : l'annonce reprend
check(call("sim-disconnect 19") == "ok", "déconnexion par le téléphone")
again = False
for _ in range(20):
    r = call("sim-adv").split()
    if len(r) >= 2 and r[1] == "1":
        again = True
        break
    time.sleep(0.25)
check(again, "l'annonce reprend après la déconnexion")
call("quit")
print(f"phone_sim : {fails} échec(s)", flush=True)
sys.exit(1 if fails else 0)
