# Korin OS: the musegadget service's local link over 127.0.0.1 instead of a Unix socket.
#
# Korin OS has no named AF_UNIX sockets (docs/POSIX.md), so `musegadget run` listens on a TCP port of the loopback
# interface instead. A random port and a random secret go to <state dir>/local.json (mode 0600, the same owner as the
# pairing): a client reads them, connects, and sends "auth <secret>" as its first line; then the SDK's own local
# protocol follows unchanged (one JSON request line, see Service.serve_local). A connection without the right
# secret is closed at once: only the account that can read the state directory reaches the service.
#
# MUSEGADGET_LOCAL_TCP=1 chooses this link elsewhere (tests on Linux).
from __future__ import annotations

import asyncio
import hmac
import json
import os
import secrets
import socket
from pathlib import Path

from musegadget import config

LOCAL_FILE = "local.json"
AUTH_TIMEOUT_S = 10
MAX_AUTH_LINE = 200


def wanted() -> bool:
    """Whether the local link goes over TCP: on Korin OS (no named Unix sockets), or when a test asks."""
    return os.environ.get("MUSEGADGET_LOCAL_TCP") == "1" or os.path.exists("/sys/svc/hwmanager")


def _path() -> Path:
    return config.state_dir() / LOCAL_FILE


def _write_private(path: Path, data: str) -> None:
    tmp = path.with_name("." + path.name + ".tmp")
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    try:
        os.write(fd, data.encode())
    finally:
        os.close(fd)
    os.chmod(tmp, 0o600)
    os.replace(tmp, path)


def _read() -> tuple[int, str]:
    try:
        value = json.loads(_path().read_text(encoding="utf-8"))
        port, secret = int(value["port"]), str(value["secret"])
    except (OSError, ValueError, KeyError, TypeError) as exc:
        raise ConnectionError("the musegadget service is not running (no local link)") from exc
    if not 0 < port < 65536 or not secret:
        raise ConnectionError("the musegadget service's local link is not valid")
    return port, secret


async def serve(handler, limit: int):
    """Listen on 127.0.0.1 (a free port) for handler(reader, writer), after the secret; note port and secret."""
    secret = secrets.token_urlsafe(32)

    async def checked(reader, writer):
        try:
            line = await asyncio.wait_for(reader.readline(), AUTH_TIMEOUT_S)
        except (asyncio.TimeoutError, ValueError, OSError):
            line = b""
        given = line.decode("ascii", "replace").strip()
        if not (len(line) <= MAX_AUTH_LINE and given.startswith("auth ")
                and hmac.compare_digest(given[5:].encode(), secret.encode())):
            writer.close()
            return
        await handler(reader, writer)

    # The port is drawn here: Korin's getsockname() answers port 0 for a socket bound to port 0.
    for _ in range(40):
        port = 20000 + secrets.randbelow(30000)
        try:
            server = await asyncio.start_server(checked, "127.0.0.1", port, limit=limit)
            break
        except OSError:
            continue
    else:
        raise OSError("no free port on 127.0.0.1 for the local link")
    config.state_dir().mkdir(mode=0o700, parents=True, exist_ok=True)
    _write_private(_path(), json.dumps({"port": port, "secret": secret, "pid": os.getpid()}))
    return server


def forget() -> None:
    """The service stopped: its local link is gone."""
    try:
        value = json.loads(_path().read_text(encoding="utf-8"))
        if value.get("pid") == os.getpid():
            _path().unlink()
    except (OSError, ValueError, AttributeError):
        pass


async def open_connection(limit: int):
    """(reader, writer) to the running service, past the secret."""
    port, secret = _read()
    reader, writer = await asyncio.open_connection("127.0.0.1", port, limit=limit)
    writer.write(f"auth {secret}\n".encode())
    await writer.drain()
    return reader, writer


def connect(timeout: float) -> socket.socket:
    """A blocking socket to the running service, past the secret."""
    port, secret = _read()
    sock = socket.create_connection(("127.0.0.1", port), timeout=timeout)
    sock.sendall(f"auth {secret}\n".encode())
    return sock
