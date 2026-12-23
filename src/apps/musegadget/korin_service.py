# Korin OS: the musegadget service with its local link over 127.0.0.1 (korin_local.py), and what the MuseGadget
# window asks of it besides the SDK's own requests (message, subscribe_chat, muse_name):
#
#   {"op": "korin_status"}         -> {"ok": true, "connected": bool, "muse_name": str|null, "vm_id": str|null}
#   {"op": "korin_avatar", "size": N}
#                                  -> {"ok": true, "absent": true} (the Muse has no avatar yet), or
#                                     {"ok": true, "path": ".../avatar.jpg", "name": str} : the Muse's avatar, the
#                                     still the ESP32 firmware shows (GET /api/gadget/identity, then its JPEG copy of
#                                     at least N pixels), written to the state directory (mode 0600)
#
# cli.py's `run` builds this service on Korin OS (korin.patch).
from __future__ import annotations

import asyncio
import json
import logging
import os
from urllib.parse import parse_qs, urlparse

from musegadget import config, korin_local
from musegadget.link_client import _Request
from musegadget.service import MAX_LOCAL_REQUEST, Service

log = logging.getLogger(__name__)

IDENTITY_PATH = "/api/gadget/identity"
AVATAR_PREFIX = "/api/gadget/identity/avatar?"
AVATAR_FILE = "avatar.jpg"
REQUEST_TIMEOUT_S = 30
MAX_AVATAR_BYTES = 1024 * 1024


def _vm_id(session) -> str | None:
    try:
        return parse_qs(urlparse(session._url).query).get("vm_id", [None])[0]
    except (AttributeError, ValueError):
        return None


async def get_raw(session, path: str, *, service: str = "gadget", headers=()) -> tuple[int, bytes]:
    """One GET on the session's link, its body as bytes (LinkSession.request decodes it as JSON or text)."""
    request = _Request(asyncio.get_running_loop().create_future())
    stream_id = None

    def encrypt():
        nonlocal stream_id
        encrypted = session._transport.encrypt_http_request(
            "GET", path, b"", service=service, headers=session._http_headers(list(headers)))
        stream_id = encrypted.stream_id
        session._requests[stream_id] = request
        return encrypted

    try:
        await session._send_encrypted(encrypt)
        status, body = await asyncio.wait_for(request.done, REQUEST_TIMEOUT_S)
    finally:
        if stream_id is not None:
            session._requests.pop(stream_id, None)
        if not request.done.done():
            request.done.cancel()
    return status, bytes(body or b"")


def avatar_url(identity: dict, size: int) -> tuple[str | None, bool]:
    """(the avatar's URL on the Gadget API, absent): as the firmware's face_identity_parse/face_identity_url:
    the dark picture, else the light one; its JPEG copy of the smallest listed size of at least `size`."""
    result = identity.get("result") if identity.get("ok") is True else None
    if not isinstance(result, dict):
        raise ValueError("the Muse's identity was refused or malformed")
    avatar = result.get("avatar")
    image = avatar.get("image") if isinstance(avatar, dict) else None
    if not isinstance(image, dict):
        return None, True
    url = None
    for key in ("dark", "light"):
        value = image.get(key)
        if (isinstance(value, str) and value.startswith(AVATAR_PREFIX) and len(value) < 1024
                and all(" " < c < "\x7f" and c not in '"\\#' for c in value)):
            url = value
            break
    if url is None:
        return None, False
    renditions = avatar.get("still_renditions") if isinstance(avatar, dict) else None
    renditions = renditions if isinstance(renditions, dict) else {}
    formats = renditions.get("formats") if isinstance(renditions.get("formats"), list) else []
    sizes = [v for v in (renditions.get("sizes") if isinstance(renditions.get("sizes"), list) else [])
             if isinstance(v, int) and not isinstance(v, bool) and 1 <= v <= 4096]
    if "jpeg" in formats and sizes:
        above = [v for v in sizes if v >= size]
        url += f"&size={min(above) if above else max(sizes)}&format=jpeg"
    return url, False


class KorinService(Service):
    async def serve_local(self, path):
        server = await korin_local.serve(self._handle_korin, MAX_LOCAL_REQUEST)
        log.info("accepting local requests on 127.0.0.1 (%s)", config.state_dir() / korin_local.LOCAL_FILE)
        return server

    async def _handle_korin(self, reader, writer) -> None:
        try:
            line = await asyncio.wait_for(reader.readline(), 10)
            request = json.loads(line)
        except (asyncio.TimeoutError, ValueError, OSError):
            writer.close()
            return
        op = request.get("op") if isinstance(request, dict) else None
        if op in ("korin_status", "korin_avatar"):
            try:
                reply = self._korin_status() if op == "korin_status" else await self._korin_avatar(request)
            except Exception as exc:
                reply = {"ok": False, "error": f"{type(exc).__name__}: {exc}"}
            writer.write(json.dumps(reply).encode() + b"\n")
            try:
                await writer.drain()
            finally:
                writer.close()
            return
        # the SDK's requests: its handler reads the same line again, then whatever follows on the connection
        inner = asyncio.StreamReader(limit=MAX_LOCAL_REQUEST)
        inner.feed_data(line)

        async def pump():
            try:
                while data := await reader.read(65536):
                    inner.feed_data(data)
            except OSError:
                pass
            inner.feed_eof()

        task = asyncio.create_task(pump())
        try:
            await self._handle_local(inner, writer)
        finally:
            task.cancel()

    def _korin_status(self) -> dict:
        session = self._routable()
        return {"ok": True, "connected": session is not None,
                "muse_name": session.muse_name if session is not None else None,
                "vm_id": _vm_id(session) if session is not None else None}

    async def _korin_avatar(self, request: dict) -> dict:
        session = self._routable()
        if session is None:
            return {"ok": False, "error": "not connected to the Muse"}
        size = request.get("size")
        size = size if isinstance(size, int) and not isinstance(size, bool) and 16 <= size <= 2048 else 466
        status, body = await get_raw(session, IDENTITY_PATH)
        if status != 200:
            return {"ok": False, "error": f"identity: HTTP {status}"}
        identity = json.loads(body)
        url, absent = avatar_url(identity if isinstance(identity, dict) else {}, size)
        name = (identity.get("result") or {}).get("name") if isinstance(identity, dict) else None
        name = name if isinstance(name, str) else None
        if absent:
            return {"ok": True, "absent": True, "name": name}
        if url is None:
            return {"ok": False, "error": "the identity has no usable avatar URL"}
        status, image = await get_raw(session, url)
        if status != 200:
            return {"ok": False, "error": f"avatar: HTTP {status}"}
        if not image or len(image) > MAX_AVATAR_BYTES:
            return {"ok": False, "error": f"avatar: {len(image)} bytes"}
        kind = "jpeg" if image[:3] == b"\xff\xd8\xff" else "png" if image[:8] == b"\x89PNG\r\n\x1a\n" else \
            "webp" if image[:4] == b"RIFF" and image[8:12] == b"WEBP" else "unknown"
        if kind not in ("jpeg", "png"):
            return {"ok": False, "error": f"avatar: a {kind} picture (JPEG or PNG expected)"}
        path = config.state_dir() / AVATAR_FILE
        tmp = path.with_name(".avatar.tmp")
        fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
        try:
            os.write(fd, image)
        finally:
            os.close(fd)
        os.replace(tmp, path)
        log.info("the Muse's avatar: %d bytes (%s)", len(image), kind)
        return {"ok": True, "path": str(path), "name": name, "format": kind}

    def stop(self) -> None:
        korin_local.forget()
        super().stop()
