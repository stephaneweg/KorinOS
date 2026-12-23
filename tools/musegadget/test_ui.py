#!/usr/bin/env python3
"""Essai de `musegadget ui` (korin_ui.py), le programme d'aide de la fenêtre MuseGadget, contre un faux service (WSL).

  MUSEGADGET_LIB=build/pc/musegadget/root/lib python3 tools/musegadget/test_ui.py

Le faux service écoute par korin_local.serve (le lien local de Korin : un port de 127.0.0.1 et un secret dans
local.json) et répond comme KorinService : korin_status, korin_avatar, un message, subscribe_chat (des événements de
conversation). Vérifie : l'événement info (clé, appairage) ; la clé refusée, puis écrite en 0600 et jamais renvoyée ;
le lien local (port tiré, local.json en 0600, secret faux refusé) ; le service vu relié, son nom ; l'avatar absent ;
un message envoyé ; la réponse de la Muse en morceaux puis finie ; l'activité (agent.status) ; la fin propre quand
l'entrée se ferme.
"""
import asyncio
import json
import os
import stat
import subprocess
import sys
import tempfile
import threading
import time

LIB = os.environ["MUSEGADGET_LIB"]
ROOT = os.path.abspath(os.path.join(LIB, ".."))
LAUNCHER = os.path.join(ROOT, "bin", "musegadget")
work = tempfile.mkdtemp(prefix="mg-ui-")
STATE = os.path.join(work, "state")
os.environ.update(MUSEGADGET_STATE_DIR=STATE, MUSEGADGET_LOCAL_TCP="1", HOME=work)
sys.path.insert(0, LIB)

from musegadget import korin_local  # noqa: E402

fails = 0
TOKEN = "mgst_" + "A" * 42 + "Q"


def check(cond, what):
    global fails
    print(("ok    " if cond else "ÉCHEC ") + what)
    if not cond:
        fails += 1


# ---- le faux service, dans son propre fil -------------------------------------------------------------------------
received = []
chat_go = threading.Event()


async def handler(reader, writer):
    line = await reader.readline()
    request = json.loads(line)
    if request.get("op") == "korin_status":
        writer.write(json.dumps({"ok": True, "connected": True, "muse_name": "Aurore", "vm_id": "vm-1"}).encode() + b"\n")
    elif request.get("op") == "korin_avatar":
        writer.write(json.dumps({"ok": True, "absent": True, "name": "Aurore"}).encode() + b"\n")
    elif request.get("op") == "subscribe_chat":
        writer.write(b'{"type": "ready"}\n')
        await writer.drain()
        while not chat_go.is_set():
            await asyncio.sleep(0.05)
        for name, payload in [
            ("agent.status", {"activity_code": "thinking", "activity_text": "Elle cherche"}),
            ("message.user", {"message_id": "u1", "role": "user", "content": "Salut"}),
            ("delta.text_append", {"message_id": "m1", "text": "Bon"}),
            ("delta.text_append", {"message_id": "m1", "text": "jour \u00e9t\u00e9 \U0001F600"}),
            ("delta.message_done", {"message_id": "m1"}),
        ]:
            event = {"type": "event", "event": name, "payload": payload}
            writer.write(json.dumps({"type": "chat_event", "event": event}).encode() + b"\n")
            await writer.drain()
            await asyncio.sleep(0.05)
        await asyncio.sleep(5)
    elif "message" in request:
        received.append(request["message"])
        writer.write(b'{"ok": true}\n')
    await writer.drain()
    writer.close()


loop = asyncio.new_event_loop()
server_ready = threading.Event()


def serve():
    asyncio.set_event_loop(loop)

    async def main():
        await korin_local.serve(handler, 1 << 20)
        server_ready.set()
        await asyncio.Event().wait()

    loop.run_until_complete(main())


# ---- le programme d'aide, sans service d'abord ----------------------------------------------------------------------
events = []
lines_raw = []


def start_bridge():
    proc = subprocess.Popen([sys.executable, "-I", LAUNCHER, "ui"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, bufsize=1,
                            env=dict(os.environ, MUSEGADGET_LIB=LIB))

    def read():
        for line in proc.stdout:
            lines_raw.append(line)
            try:
                events.append(json.loads(line))
            except ValueError:
                events.append({"raw": line})
    threading.Thread(target=read, daemon=True).start()
    return proc


def send(proc, value):
    proc.stdin.write(json.dumps(value) + "\n")
    proc.stdin.flush()


def wait_for(pred, timeout=15):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        for e in list(events):
            if pred(e):
                return e
        time.sleep(0.05)
    return None


os.makedirs(STATE, mode=0o700, exist_ok=True)
p = start_bridge()
info = wait_for(lambda e: e.get("ev") == "info")
check(info and info["token"] == "none" and info["paired"] is False and info["ble_name"].startswith("MuseGadget"),
      f"info au départ : pas de clé, pas appairé ({info})")
send(p, {"cmd": "token", "token": "mgst_court"})
check(wait_for(lambda e: e.get("ev") == "error" and "token" in e.get("text", "")) is not None, "clé mal formée refusée")
events.clear()
send(p, {"cmd": "token", "token": TOKEN})
info = wait_for(lambda e: e.get("ev") == "info")
path = os.path.join(STATE, "sdk_token")
check(info and info["token"] == "set", "clé enregistrée : info dit set")
check(os.path.exists(path) and stat.S_IMODE(os.stat(path).st_mode) == 0o600, "sdk_token en 0600")
p.stdin.close()
check(p.wait(10) == 0, "fin propre quand l'entrée se ferme")

# ---- le lien local -------------------------------------------------------------------------------------------------
threading.Thread(target=serve, daemon=True).start()
check(server_ready.wait(5), "faux service en écoute")
local = json.load(open(os.path.join(STATE, "local.json")))
check(20000 <= local["port"] < 50000, f"port tiré, pas 0 ({local['port']})")
check(stat.S_IMODE(os.stat(os.path.join(STATE, "local.json")).st_mode) == 0o600, "local.json en 0600")
import socket  # noqa: E402
with socket.create_connection(("127.0.0.1", local["port"]), timeout=5) as s:
    s.sendall(b"auth faux\n" + json.dumps({"op": "korin_status"}).encode() + b"\n")
    check(s.recv(100) == b"", "secret faux : connexion fermée sans réponse")

# ---- le programme d'aide avec le service ---------------------------------------------------------------------------
events.clear()
lines_raw.clear()
p = start_bridge()
svc = wait_for(lambda e: e.get("ev") == "service" and e.get("state") == "connected")
check(svc is not None and svc.get("muse_name") == "Aurore", f"service vu relié, nom de la Muse ({svc})")
check(wait_for(lambda e: e.get("ev") == "avatar" and e.get("absent")) is not None, "avatar absent dit")
send(p, {"cmd": "send", "text": "Bonjour la Muse"})
time.sleep(1)
check(received == ["Bonjour la Muse"], f"message reçu par le service ({received})")
chat_go.set()
check(wait_for(lambda e: e.get("ev") == "status" and e.get("code") == "thinking" and e.get("text") == "Elle cherche")
      is not None, "activité : thinking")
check(wait_for(lambda e: e.get("ev") == "msg" and e.get("role") == "user" and e.get("text") == "Salut") is not None,
      "message de l'utilisateur")
check(wait_for(lambda e: e.get("ev") == "msg" and e.get("role") == "muse" and e.get("text") == "Bon"
               and not e.get("done")) is not None, "réponse en cours : Bon")
done = wait_for(lambda e: e.get("ev") == "msg" and e.get("role") == "muse" and e.get("done"))
check(done is not None and done["text"] == "Bonjour \u00e9t\u00e9 \U0001F600", f"réponse finie, UTF-8 entier ({done})")
check(wait_for(lambda e: e.get("ev") == "status" and e.get("code") == "") is not None, "activité effacée à la fin")
p.stdin.close()
check(p.wait(10) == 0, "fin propre")
check(not any(TOKEN in line for line in lines_raw), "la clé n'apparaît jamais dans la sortie")
check(not any("raw" in e for e in events), "aucune ligne hors JSON")
print("échecs :", fails)
sys.exit(1 if fails else 0)
