# Korin OS: `musegadget ui`, the MuseGadget window's helper (src/apps/musegadget/main.c).
#
# The window (C, UIKit) starts this program and talks to it in JSON lines: its commands on stdin, events on stdout.
# It holds what the window shows of the gadget: the SDK token (never echoed), the pairing (`musegadget pair`), the
# service that keeps the gadget connected to the Muse (`musegadget run`, started here unless one already runs), the
# chat (the service's local link, korin_local.py), the Muse's avatar (korin_service.py) and voice (korin_voice.py).
# It ends when stdin closes (the window went away), and stops the service and the pairing it started.
#
# Commands (window -> here), {"cmd": ...}:
#   token {"token"}          write the SDK token (mgst_...) to the state directory (0600); "" removes it
#   pair {"force"}           open Bluetooth setup (musegadget pair); cancel_pair
#   start, stop              the service
#   send {"text"}            a message to the Muse (its reply comes as msg events)
#   avatar                   ask for the Muse's avatar again
#   talk_start, talk_stop    voice: speak to the Muse (half duplex), stop
#   unpair                   forget the pairing (the service stops first)
# Events (here -> window), {"ev": ...}:
#   info {"version", "ble_name", "node_id", "token": none|set|invalid, "paired"}
#   service {"state": stopped|starting|connecting|connected|error, "muse_name", "detail"}
#   pair {"state": open|done|failed|cancelled, "text"}
#   msg {"role": user|muse, "id", "text", "done"}
#   status {"code", "text"}  what the Muse is doing (agent.status: thinking, responding...), "" when idle
#   avatar {"path", "name"} | {"absent": true, "name"} | {"error"}
#   voice {"state": idle|connecting|listening|thinking|speaking|error, "detail"}
#   log {"text"}             a line from the service, the pairing or voice (for the window's journal)
#   error {"text"}
from __future__ import annotations

import asyncio
import json
import os
import signal
import subprocess
import sys
import threading
import time

from musegadget import __version__, config, identity, korin_local
from musegadget.muse_turn import Reply, _bare_message_id, _strip_controls, _update_reply

LAUNCHER = os.environ.get("MUSEGADGET_LAUNCHER", "/bin/musegadget")
STATUS_POLL_S = 2.0
AVATAR_SIZE = 480
MAX_LOG = 400

_out_lock = threading.Lock()


def emit(event: dict) -> None:
    line = json.dumps(event, ensure_ascii=False)
    with _out_lock:
        sys.stdout.write(line + "\n")
        sys.stdout.flush()


def _clip(text: str, n: int = MAX_LOG) -> str:
    text = _strip_controls(text).replace("\n", " ").strip()
    return text if len(text) <= n else text[:n] + "…"


def _redact(text: str) -> str:
    """Never let a token reach the window's journal."""
    import re
    return re.sub(r"mgst_[A-Za-z0-9_-]+", "mgst_…", text)


def _token_state() -> str:
    try:
        return "set" if config.sdk_token() else "none"
    except ValueError:
        return "invalid"


def _info() -> dict:
    try:
        ident = identity.load_or_create()
        ble, node = ident.ble_name, ident.node_id
    except Exception as exc:  # an unreadable state directory: said, not fatal
        ble = node = None
        emit({"ev": "error", "text": f"identity: {type(exc).__name__}: {exc}"})
    pairing = config.load_json(config.PAIRING_FILE)
    return {"ev": "info", "version": __version__, "ble_name": ble, "node_id": node, "token": _token_state(),
            "paired": bool(pairing and pairing.get("access_token"))}


def _write_token(token: str) -> None:
    path = config.state_dir() / config.SDK_TOKEN_FILE
    config.state_dir().mkdir(mode=0o700, parents=True, exist_ok=True)
    token = token.strip()
    if not token:
        try:
            path.unlink()
        except FileNotFoundError:
            pass
        return
    if not config._SDK_TOKEN.fullmatch(token):
        raise ValueError("the SDK token is not valid; copy it again from gadgets.muse.ai")
    tmp = path.with_name(".sdk_token.tmp")
    fd = os.open(tmp, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    try:
        os.write(fd, (token + "\n").encode())
    finally:
        os.close(fd)
    os.replace(tmp, path)


class Child:
    """A musegadget subcommand whose output lines become events."""

    def __init__(self, name: str, args: list[str], on_line, on_exit) -> None:
        self.name = name
        self.proc = subprocess.Popen([sys.executable, "-I", LAUNCHER, *args], stdin=subprocess.DEVNULL,
                                     stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
                                     errors="replace")
        self._on_line, self._on_exit = on_line, on_exit
        threading.Thread(target=self._read, name=f"read-{name}", daemon=True).start()

    def _read(self) -> None:
        for line in self.proc.stdout:
            self._on_line(line.rstrip("\n"))
        self._on_exit(self.proc.wait())

    def running(self) -> bool:
        return self.proc.poll() is None

    def stop(self, wait: float = 5.0) -> None:
        if self.proc.poll() is not None:
            return
        try:
            self.proc.send_signal(signal.SIGTERM)
            self.proc.wait(wait)
        except (OSError, subprocess.TimeoutExpired):
            try:
                self.proc.kill()
            except OSError:
                pass


async def local_request(request: dict, timeout: float = 15.0) -> dict:
    reader, writer = await asyncio.wait_for(korin_local.open_connection(4 * 1024 * 1024), timeout)
    try:
        writer.write(json.dumps(request).encode() + b"\n")
        await writer.drain()
        line = await asyncio.wait_for(reader.readline(), timeout)
    finally:
        writer.close()
    value = json.loads(line) if line else None
    if not isinstance(value, dict):
        raise ConnectionError("no answer from the musegadget service")
    return value


class Chat:
    """chat_event records -> msg events: the user's messages and the Muse's replies as they stream."""

    def __init__(self) -> None:
        self.replies: dict[str, Reply] = {}
        self.users: set[str] = set()

    def feed(self, event: dict) -> None:
        if not isinstance(event, dict) or event.get("type") != "event":
            return
        payload, name = event.get("payload"), event.get("event")
        if not isinstance(payload, dict):
            return
        if name == "agent.status":
            code, text = payload.get("activity_code"), payload.get("activity_text")
            code = code if isinstance(code, str) and code not in ("online", "idle") else ""
            emit({"ev": "status", "code": code[:32], "text": _clip(text, 120) if code and isinstance(text, str) else ""})
            return
        ident = payload.get("message_id") or event.get("message_id") or payload.get("id")
        if not isinstance(ident, str) or not ident or len(ident) > 512:
            return
        if name == "message.user" and payload.get("role") in (None, "user"):
            if ident in self.users or payload.get("display_text_ready") is False:
                return
            text = next((payload.get(k) for k in ("display_text", "content", "text")
                         if isinstance(payload.get(k), str)), None)
            if text:
                self.users.add(ident)
                emit({"ev": "msg", "role": "user", "id": ident, "text": _strip_controls(text), "done": True})
            return
        if name not in ("delta.message_start", "delta.text_append", "delta.message_done", "message.assistant"):
            return
        if payload.get("role") not in (None, "assistant"):
            return
        bare = _bare_message_id(ident)
        if bare is None:
            return
        previous = self.replies.get(bare, Reply(bare))
        reply = _update_reply(previous, name, payload)
        self.replies[bare] = reply
        if len(self.replies) > 64:
            self.replies.pop(next(iter(self.replies)))
        if reply != previous and (reply.text or reply.done):
            emit({"ev": "msg", "role": "muse", "id": bare, "text": reply.text, "done": reply.done})
            if reply.done:
                emit({"ev": "status", "code": "", "text": ""})


class Bridge:
    def __init__(self) -> None:
        self.loop = asyncio.get_running_loop()
        self.commands: asyncio.Queue = asyncio.Queue()
        self.service: Child | None = None
        self.pairing: Child | None = None
        self.voice = None
        self.state = "stopped"
        self.muse_name = None
        self.vm_id = None
        self.subscription: asyncio.Task | None = None
        self.avatar_asked = False
        self.closing = False

    # -- events ---------------------------------------------------------------
    def set_state(self, state: str, detail: str = "") -> None:
        if state != self.state or detail:
            self.state = state
            emit({"ev": "service", "state": state, "muse_name": self.muse_name, "detail": detail})

    def log(self, source: str, line: str) -> None:
        if line.strip():
            emit({"ev": "log", "text": _clip(_redact(f"{source}: {line}"))})

    # -- stdin ----------------------------------------------------------------
    def read_stdin(self) -> None:
        for line in sys.stdin:
            try:
                value = json.loads(line)
            except ValueError:
                continue
            if isinstance(value, dict):
                self.loop.call_soon_threadsafe(self.commands.put_nowait, value)
        self.loop.call_soon_threadsafe(self.commands.put_nowait, None)

    # -- service --------------------------------------------------------------
    def start_service(self) -> None:
        if self.service and self.service.running():
            return
        self.set_state("starting")

        def ended(code: int) -> None:
            self.loop.call_soon_threadsafe(self._service_ended, code)

        self.service = Child("service", ["run"], lambda l: self.log("service", l), ended)

    def _service_ended(self, code: int) -> None:
        if not self.closing:
            self.set_state("stopped" if code in (0, -signal.SIGTERM) else "error",
                           "" if code in (0, -signal.SIGTERM) else f"the service ended (code {code})")

    async def poll(self) -> None:
        while not self.closing:
            try:
                status = await local_request({"op": "korin_status"}, 5)
                connected = bool(status.get("connected"))
                self.muse_name = status.get("muse_name") or self.muse_name
                self.vm_id = status.get("vm_id") or self.vm_id
                self.set_state("connected" if connected else "connecting")
                if connected and (self.subscription is None or self.subscription.done()):
                    self.subscription = asyncio.create_task(self.subscribe())
                if connected and not self.avatar_asked:
                    self.avatar_asked = True
                    asyncio.create_task(self.avatar())
            except (OSError, ConnectionError, ValueError, asyncio.TimeoutError):
                if self.service and self.service.running():
                    self.set_state("starting")
                elif self.state not in ("error",):
                    self.set_state("stopped")
            await asyncio.sleep(STATUS_POLL_S)

    async def subscribe(self) -> None:
        chat = Chat()
        try:
            reader, writer = await korin_local.open_connection(4 * 1024 * 1024)
            writer.write(json.dumps({"op": "subscribe_chat"}).encode() + b"\n")
            await writer.drain()
            while line := await reader.readline():
                record = json.loads(line)
                if record.get("type") == "chat_event":
                    chat.feed(record.get("event"))
                elif record.get("type") == "error":
                    self.log("chat", str(record.get("error")))
                    break
            writer.close()
        except (OSError, ConnectionError, ValueError) as exc:
            self.log("chat", f"{type(exc).__name__}: {exc}")

    async def avatar(self) -> None:
        try:
            reply = await local_request({"op": "korin_avatar", "size": AVATAR_SIZE}, 60)
        except (OSError, ConnectionError, ValueError, asyncio.TimeoutError) as exc:
            emit({"ev": "avatar", "error": f"{type(exc).__name__}: {exc}"})
            return
        if not reply.get("ok"):
            emit({"ev": "avatar", "error": str(reply.get("error"))})
        elif reply.get("absent"):
            emit({"ev": "avatar", "absent": True, "name": reply.get("name")})
        else:
            emit({"ev": "avatar", "path": reply.get("path"), "name": reply.get("name")})

    async def send(self, text: str) -> None:
        try:
            reply = await local_request({"message": text}, 90)
        except (OSError, ConnectionError, ValueError, asyncio.TimeoutError) as exc:
            emit({"ev": "error", "text": f"not sent: {type(exc).__name__}: {exc}"})
            return
        if not reply.get("ok"):
            emit({"ev": "error", "text": f"not sent: {reply.get('error')}"})

    # -- pairing --------------------------------------------------------------
    def pair(self, force: bool) -> None:
        if self.pairing and self.pairing.running():
            return

        def line(text: str) -> None:
            self.log("pair", text)
            if "Setup open" in text:
                emit({"ev": "pair", "state": "open", "text": _clip(text)})

        def ended(code: int) -> None:
            state = "done" if code == 0 else "cancelled" if code in (-signal.SIGTERM, 130) else "failed"
            emit({"ev": "pair", "state": state, "text": ""})
            emit(_info())

        self.pairing = Child("pair", ["pair"] + (["--force"] if force else []), line, ended)

    # -- the loop -------------------------------------------------------------
    async def run(self) -> int:
        threading.Thread(target=self.read_stdin, name="stdin", daemon=True).start()
        emit(_info())
        try:
            await local_request({"op": "korin_status"}, 3)   # a service already running: used as it is
        except (OSError, ConnectionError, ValueError, asyncio.TimeoutError):
            if (config.load_json(config.PAIRING_FILE) or {}).get("access_token"):
                self.start_service()
        poller = asyncio.create_task(self.poll())
        while (command := await self.commands.get()) is not None:
            try:
                await self.handle(command)
            except Exception as exc:
                emit({"ev": "error", "text": f"{command.get('cmd')}: {type(exc).__name__}: {exc}"})
        self.closing = True
        poller.cancel()
        await self.stop_voice()
        for child in (self.pairing, self.service):
            if child:
                await asyncio.to_thread(child.stop)
        return 0

    async def handle(self, command: dict) -> None:
        cmd = command.get("cmd")
        if cmd == "token":
            token = command.get("token")
            _write_token(token if isinstance(token, str) else "")
            emit(_info())
        elif cmd == "pair":
            self.pair(bool(command.get("force")))
        elif cmd == "cancel_pair" and self.pairing:
            await asyncio.to_thread(self.pairing.stop)
        elif cmd == "start":
            self.start_service()
        elif cmd == "stop" and self.service:
            await asyncio.to_thread(self.service.stop)
        elif cmd == "send" and isinstance(command.get("text"), str) and command["text"].strip():
            asyncio.create_task(self.send(command["text"]))
        elif cmd == "avatar":
            asyncio.create_task(self.avatar())
        elif cmd == "talk_start":
            await self.start_voice()
        elif cmd == "talk_stop":
            await self.stop_voice()
        elif cmd == "unpair":
            if self.service:
                await asyncio.to_thread(self.service.stop)
            code = await asyncio.to_thread(subprocess.call, [sys.executable, "-I", LAUNCHER, "unpair"],
                                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            self.log("unpair", f"code {code}")
            emit(_info())
        elif cmd == "info":
            emit(_info())

    # -- voice ----------------------------------------------------------------
    async def start_voice(self) -> None:
        if self.voice is not None:
            return
        if self.state != "connected" or not self.vm_id:
            emit({"ev": "voice", "state": "error", "detail": "not connected to the Muse"})
            return
        from musegadget.korin_voice import VoiceChild
        self.voice = VoiceChild(self.vm_id, self.log, self._voice_ended)

    def _voice_ended(self) -> None:
        def clear():
            self.voice = None
        self.loop.call_soon_threadsafe(clear)

    async def stop_voice(self) -> None:
        voice, self.voice = self.voice, None
        if voice is not None:
            await asyncio.to_thread(voice.stop)


async def _run() -> int:
    return await Bridge().run()   # (Bridge takes the running loop: built inside it)


def main() -> int:
    try:
        return asyncio.run(_run())
    except KeyboardInterrupt:
        return 0
