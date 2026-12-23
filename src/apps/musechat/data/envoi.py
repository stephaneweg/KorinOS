#!/bin/python3
# envoi.py -- le programme d'aide de Muse Chat (/apps/musechat.app/envoi.py) : envoie un message (lu sur
# l'entree) a la Muse et imprime sa reponse. Codes de sortie : 0 reponse, 1 erreur, 2 message vide, 3 reponse
# partielle ou absente.
#
# Pourquoi ce helper ? Sous Korin OS, il n'y a pas de socket AF_UNIX nomme,
# donc `musegadget send-user-msg` / `musegadget chat` ne peuvent pas joindre
# le service local (voir /lib/musegadget/NOTICE.korin). On ouvre donc notre
# propre session Link, comme le fait `musegadget voice-call`
# (register_device=False : on ne remplace pas l'enregistrement du gadget),
# et on reutilise service.send_and_wait pour attendre la reponse.
# Aucun secret n'est lu ni affiche ici : l'appairage est charge par les
# modules du SDK eux-memes.
import asyncio
import os
import sys
import uuid
from pathlib import Path

sys.path.insert(0, os.environ.get("MUSEGADGET_LIB", "/lib"))
home = os.environ.get("HOME") or str(Path.home())
state = Path(os.environ.setdefault("MUSEGADGET_STATE_DIR", os.path.join(home, ".musegadget")))
os.environ.setdefault("MUSEGADGET_SOCKET", str(state / "musegadget.sock"))

from musegadget import config, identity, korin_trust, muse_api, server_hosts, tls  # noqa: E402
from musegadget.link_client import DeviceDescription, LinkSession  # noqa: E402
from musegadget.service import send_and_wait  # noqa: E402

WAIT_S = 120.0


def chat_session_id() -> str:
    """La conversation a part de Muse Chat (un « side chat » de la Muse, distinct du chat principal).

    MUSECHAT_SESSION la choisit ; sinon elle est lue dans ~/.musegadget/musechat_session, cree au premier
    envoi (uuid4, 0600) : un identifiant que la Muse n'a jamais vu ouvre une nouvelle conversation.
    """
    sid = os.environ.get("MUSECHAT_SESSION", "").strip()
    if sid:
        return sid
    path = state / "musechat_session"
    try:
        sid = path.read_text().strip()
    except OSError:
        sid = ""
    if not sid:
        sid = str(uuid.uuid4())
        state.mkdir(parents=True, exist_ok=True)
        fd = os.open(str(path), os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        with os.fdopen(fd, "w") as f:
            f.write(sid + "\n")
    return sid


korin_trust.prepare(state)


async def amain(message: str) -> int:
    tls.client_context()
    pairing = config.load_json(config.PAIRING_FILE)
    if not pairing or not pairing.get("access_token"):
        print("Pas appaire : lance `musegadget pair` d'abord.", file=sys.stderr)
        return 1
    ident = identity.load_or_create()
    node_id = ident.paired_node_id(pairing)
    if node_id is None:
        print(config.NO_NODE_ID, file=sys.stderr)
        return 1
    vms, status = [], None
    for _ in range(3):  # le handshake TLS est parfois capricieux sous Korin
        vms, status = await asyncio.wait_for(
            asyncio.to_thread(muse_api.fetch_vms_with_status, pairing["access_token"],
                              muse_api.api_root(pairing.get("api_url_v2", ""))),
            muse_api.FETCH_TIMEOUT_S)
        if status == 200 and vms:
            break
        await asyncio.sleep(1)
    if status != 200 or not vms:
        print(f"Recherche de la VM Muse impossible (statut {status}).", file=sys.stderr)
        return 1
    vm = vms[0]
    owner = config.pairing_owner(pairing)
    session = LinkSession(
        noise_host=server_hosts.noise_host(pairing.get("noise_host")),
        vm_id=muse_api.vm_session_id(vm), vm_auth_token=vm["vm_auth_token"],
        app_id="hatch-web", register_device=False,
        device=DeviceDescription(node_id, "Muse Chat", "0.1", {}),
        run_command=lambda *unused: {"ok": False, "error": "unsupported command"},
        owner_guard=lambda: config.pairing_is(owner),
    )
    session_id = chat_session_id()
    stop = asyncio.Event()
    connection = asyncio.create_task(session.run(stop))
    try:
        await session.wait_transport_ready(30)
        reply = await send_and_wait(
            session, lambda: session.send_chat(message, session_id), session_id, WAIT_S)
    finally:
        stop.set()
        try:
            await asyncio.wait_for(connection, 5)
        except Exception:
            connection.cancel()
    if not reply.get("ok"):
        print(f"Non livre : {reply.get('error') or reply}", file=sys.stderr)
        return 1
    text = reply.get("reply")
    if not isinstance(text, str):
        print(f"Envoye, mais pas de reponse : {reply.get('detail') or ''}", file=sys.stderr)
        return 3
    if text:
        print(text)
    else:
        print("Muse a termine sans reponse texte.", file=sys.stderr)
    return 3 if reply.get("partial") else 0


if __name__ == "__main__":
    msg = sys.stdin.read().strip()
    if not msg:
        print("message vide", file=sys.stderr)
        sys.exit(2)
    try:
        sys.exit(asyncio.run(amain(msg)))
    except Exception as exc:  # erreur lisible pour l'UI
        print(f"Erreur d'envoi : {type(exc).__name__}: {exc}", file=sys.stderr)
        sys.exit(1)
