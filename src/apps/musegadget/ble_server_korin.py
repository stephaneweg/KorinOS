# Korin OS : le serveur BLE de l'installation Muse Link, sur la pile Bluetooth de Korin (btd, btdev)
# au lieu de BlueZ et D-Bus. Même interface que musegadget/ble_server.py du SDK (open, run, stop, mtu,
# send_packets, disconnect) ; même service GATT, mêmes annonces.
#
# Fichier ajouté par Korin OS au paquet musegadget du Muse Gadget SDK (Apache 2.0, Meta Platforms) ;
# voir docs/MUSEGADGET.md. Licence : Apache 2.0, comme le reste du paquet.

from __future__ import annotations

import logging
import os
import queue
import shutil
import subprocess
import threading
import time
from typing import Callable

from musegadget.ble_framing import CHUNK_STAGGER_S, MAX_PACKET_BYTES
from musegadget.ble_setup import BluetoothUnavailable

log = logging.getLogger(__name__)

SERVICE_UUID = "7fdd3d1c-38ea-46cf-8b46-314ecf5f240c"
RX_UUID = "4d593029-28a2-4a6e-a1f0-3c2d5e8f9b01"
TX_UUID = "d75dc4ca-7b2b-4e9c-8f0a-1d2e3f4a5b6c"
PAIRED_FLAG_COMPANY_ID = 0xFFFF

# Comme ble_server.py : tant que le téléphone n'a pas négocié sa MTU, on suppose qu'elle tient des paquets
# de 160 octets (l'app Muse en négocie au moins autant).
_ASSUMED_MTU = MAX_PACKET_BYTES + 3
ADV_INTERVAL_MS = 100
BTDEV = os.environ.get("MUSEGADGET_BTDEV", "/bin/btdev")


INCOMPLETE_AFTER_S = 3.0


class _RxTrace:
    """Le journal des écritures du téléphone : leur taille et leur morceau (0xFE, rang, total), jamais leur
    contenu, qui porte des jetons. Il dit aussi quand un message en morceaux reste incomplet, ce que
    ChunkAssembler du SDK tait."""

    def __init__(self, after_s: float = INCOMPLETE_AFTER_S) -> None:
        self._after_s = after_s
        self._lock = threading.Lock()
        self._got = 0      # morceaux reçus du message en cours
        self._total = 0    # 0 : pas de message en morceaux en cours
        self._timer: threading.Timer | None = None

    def write(self, value: bytes, with_rsp: bool) -> None:
        how = "requête" if with_rsp else "commande"
        if len(value) < 3 or value[0] != 0xFE:
            log.info("BLE : écriture de %d octets (%s)", len(value), how)
            return
        index, total = value[1], value[2]
        log.info("BLE : écriture de %d octets (%s), morceau %d/%d", len(value), how, index + 1, total)
        with self._lock:
            if self._total and index == 0:
                log.warning("BLE : message précédent incomplet (%d/%d morceaux)", self._got, self._total)
            elif self._total and (total != self._total or index != self._got):
                log.warning("BLE : morceau %d/%d hors d'ordre (attendu %d/%d)", index + 1, total, self._got + 1,
                            self._total)
            if index == 0 or total != self._total:
                self._got, self._total = 0, total
            self._got = index + 1
            self._cancel()
            if self._got >= self._total:
                self._got = self._total = 0
                return
            self._timer = threading.Timer(self._after_s, self._late)
            self._timer.daemon = True
            self._timer.start()

    def reset(self) -> None:
        with self._lock:
            self._cancel()
            self._got = self._total = 0

    def _cancel(self) -> None:
        if self._timer is not None:
            self._timer.cancel()
            self._timer = None

    def _late(self) -> None:
        with self._lock:
            if self._total:
                log.warning("BLE : message incomplet, %d/%d morceaux reçus (plus rien depuis %.0f s)",
                            self._got, self._total, self._after_s)


def _uuid_le(uuid: str) -> bytes:
    return bytes.fromhex(uuid.replace("-", ""))[::-1]


def advertising(local_name: str, paired_flag: int = 0) -> tuple[bytes, bytes]:
    """L'annonce et la réponse au scan, comme celles de BlueZ pour ble_server.py.

    Annonce : drapeaux (LE seulement, découvrable), le service d'installation (UUID de 128 bits),
    les données du fabricant 0xFFFF (un octet : le drapeau d'appairage). Réponse au scan : le nom.
    """
    adv = bytes([2, 0x01, 0x06])
    adv += bytes([17, 0x07]) + _uuid_le(SERVICE_UUID)
    adv += bytes([4, 0xFF, PAIRED_FLAG_COMPANY_ID & 0xFF, PAIRED_FLAG_COMPANY_ID >> 8, paired_flag & 0xFF])
    name = local_name.encode()[:29]
    rsp = bytes([len(name) + 1, 0x09]) + name
    return adv, rsp


class _Periph:
    """btdev : une commande à la fois (ok/err), les événements à part."""

    def __init__(self, on_event: Callable[[list[str]], None], on_exit: Callable[[], None]) -> None:
        path = BTDEV if os.path.exists(BTDEV) else shutil.which("btdev")
        if not path:
            raise BluetoothUnavailable("btdev n'est pas installé (paquet bluetooth : pkg add bluetooth).")
        try:
            self._proc = subprocess.Popen([path], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                          stderr=subprocess.PIPE, text=True, bufsize=1)
        except OSError as exc:
            raise BluetoothUnavailable(f"btdev ne démarre pas : {exc}") from exc
        self._replies: queue.Queue[str] = queue.Queue()
        self._lock = threading.Lock()
        self._on_event = on_event
        self._on_exit = on_exit
        self._reader = threading.Thread(target=self._read, name="btdev", daemon=True)
        self._reader.start()

    def _read(self) -> None:
        for line in self._proc.stdout:
            line = line.rstrip("\n")
            if line.startswith("ev "):
                try:
                    self._on_event(line.split(" ")[1:])
                except Exception:  # l'application ne doit pas tuer le lecteur
                    log.exception("événement Bluetooth %r", line)
            elif line:
                self._replies.put(line)
        self._replies.put("err closed")
        self._on_exit()

    def call(self, command: str, timeout: float = 10.0) -> str:
        with self._lock:
            if self._proc.poll() is not None:
                return "err closed"
            try:
                self._proc.stdin.write(command + "\n")
                self._proc.stdin.flush()
            except (OSError, ValueError):
                return "err closed"
            try:
                return self._replies.get(timeout=timeout)
            except queue.Empty:
                return "err timeout"

    def stderr(self) -> str:
        try:
            return self._proc.stderr.read() or ""
        except (OSError, ValueError):
            return ""

    def close(self) -> None:
        try:
            self.call("quit", timeout=2)
        except Exception:
            pass
        try:
            self._proc.stdin.close()
        except OSError:
            pass
        try:
            self._proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            self._proc.kill()


class BleServer:
    """Tient le contrôleur Bluetooth pendant l'installation ; c'est le Transport de SetupController."""

    def __init__(
        self,
        local_name: str,
        on_write: Callable[[bytes], None],
        on_disconnect: Callable[[], None],
    ) -> None:
        self._local_name = local_name
        self._on_write = on_write
        self._on_disconnect = on_disconnect
        self._mtu = _ASSUMED_MTU
        self._lock = threading.Lock()
        self._stopped = threading.Event()
        self._periph: _Periph | None = None
        self._rx_handle = 0
        self._tx_handle = 0
        self._connected = False
        self._trace = _RxTrace()

    # -- Transport --------------------------------------------------------------

    def mtu(self) -> int:
        with self._lock:
            return self._mtu

    def send_packets(self, packets: list[bytes]) -> None:
        for i, packet in enumerate(packets):
            if i:
                time.sleep(CHUNK_STAGGER_S)
            self._notify(packet)

    def disconnect(self, delay: float) -> None:
        timer = threading.Timer(delay, self._disconnect_now)
        timer.daemon = True
        timer.start()

    # -- Lifecycle --------------------------------------------------------------

    def open(self) -> None:
        """Prend le contrôleur, ou lève ``BluetoothUnavailable`` en disant pourquoi."""
        periph = self._periph = _Periph(self._event, self._periph_gone)
        status = periph.call("status")
        deadline = time.monotonic() + 15
        while status.startswith("ok init") and time.monotonic() < deadline:
            time.sleep(0.5)
            status = periph.call("status")
        if not status.startswith("ok ready"):
            periph.close()
            self._periph = None
            raise BluetoothUnavailable(self._why(status, periph))
        reply = periph.call("claim")
        if reply != "ok":
            periph.close()
            self._periph = None
            if reply.startswith("err busy"):
                raise BluetoothUnavailable("Le Bluetooth est déjà pris par un autre programme.")
            raise BluetoothUnavailable(f"Le Bluetooth refuse : {reply}")
        log.info("Bluetooth : %s", status)

    @staticmethod
    def _why(status: str, periph: _Periph) -> str:
        if status == "err closed":
            err = periph.stderr().strip()
            return err or "Pas de Bluetooth : le service bt (btd) ne tourne pas."
        if status.startswith("ok nofw"):
            fw = next((w[3:] for w in status.split() if w.startswith("fw=")), "?")
            return ("Le contrôleur Bluetooth attend son micrologiciel, absent : " + fw +
                    " (voir docs/BLUETOOTH.md, ou redémarrez Windows puis Korin par « Redémarrer »).")
        if status.startswith("ok error"):
            return "Le contrôleur Bluetooth ne répond pas (journal de btd)."
        if status.startswith("ok init"):
            return "Le contrôleur Bluetooth ne finit pas sa mise en route."
        return f"Bluetooth indisponible : {status}"

    def run(self) -> None:
        """Annonce et sert jusqu'à :meth:`stop`, après :meth:`open`. Bloque."""
        periph = self._periph
        if periph is None:
            raise RuntimeError("open() d'abord")
        try:
            self._setup(periph)
            log.info("annonce sous le nom %s", self._local_name)
            self._stopped.wait()
        finally:
            self._teardown()

    def stop(self) -> None:
        self._stopped.set()

    # -- Internals --------------------------------------------------------------

    def _check(self, reply: str, what: str) -> str:
        if not reply.startswith("ok"):
            raise BluetoothUnavailable(f"{what} : {reply}")
        return reply

    def _setup(self, periph: _Periph) -> None:
        self._check(periph.call("service " + SERVICE_UUID), "service GATT")
        rx = self._check(periph.call(f"char {RX_UUID} write,write-nr 512"), "caractéristique RX")
        tx = self._check(periph.call(f"char {TX_UUID} read,notify 512"), "caractéristique TX")
        self._rx_handle = int(rx.split()[1])
        self._tx_handle = int(tx.split()[1])
        # Le téléphone lit aussi le nom GAP.
        self._check(periph.call("name " + self._local_name), "nom")
        adv, rsp = advertising(self._local_name)
        self._check(periph.call(f"adv {adv.hex()} {rsp.hex()} {ADV_INTERVAL_MS}"), "annonce")
        self._check(periph.call("adv-on"), "annonce")

    def _event(self, words: list[str]) -> None:
        kind = words[0] if words else ""
        if kind == "write" and len(words) >= 4:
            if int(words[1]) != self._rx_handle:
                return
            value = b"" if words[3] == "-" else bytes.fromhex(words[3])
            self._trace.write(value, words[2] == "1")
            self._on_write(value)
        elif kind == "mtu" and len(words) >= 2:
            with self._lock:
                self._mtu = int(words[1])
            log.info("ATT MTU %s", words[1])
        elif kind == "connect":
            log.info("appareil %s connecté", words[1] if len(words) > 1 else "?")
            self._connected = True
        elif kind == "disconnect":
            log.info("appareil déconnecté (raison %s)", words[1] if len(words) > 1 else "?")
            self._trace.reset()
            with self._lock:
                self._mtu = _ASSUMED_MTU
            if self._connected:
                self._connected = False
                self._on_disconnect()
        elif kind == "sub":
            log.info("abonnement %s", " ".join(words[1:]))
        elif kind == "error":
            log.warning("Bluetooth : %s", " ".join(words[1:]))
        elif kind == "lost":
            log.warning("Bluetooth : %s événements perdus", words[1] if len(words) > 1 else "?")

    def _notify(self, packet: bytes) -> None:
        periph = self._periph
        if periph is None:
            return
        for _ in range(100):
            reply = periph.call(f"notify {self._tx_handle} {packet.hex() or '-'}")
            if reply.startswith("err again"):  # file d'envoi pleine : on attend qu'elle se vide
                time.sleep(0.02)
                continue
            if reply.startswith("err notsub") or reply.startswith("err notconn"):
                return  # comme BlueZ : la valeur est gardée, rien n'est envoyé
            if not reply.startswith("ok"):
                log.warning("notification refusée : %s", reply)
            return

    def _disconnect_now(self) -> None:
        periph = self._periph
        if periph is not None:
            reply = periph.call("disconnect")
            if not reply.startswith("ok") and not reply.startswith("err notconn"):
                log.warning("déconnexion : %s", reply)

    def _periph_gone(self) -> None:
        if not self._stopped.is_set():
            log.error("btdev s'est arrêté")
            self.stop()

    def _teardown(self) -> None:
        periph, self._periph = self._periph, None
        if periph is None:
            return
        periph.call("adv-off", timeout=2)
        periph.call("release", timeout=2)
        periph.close()
