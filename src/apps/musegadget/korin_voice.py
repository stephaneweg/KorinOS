# Korin OS: a voice call for the MuseGadget window (korin_ui.py): `musegadget voice-call --live --vm-id <the VM the
# service is connected to>`, whose audio goes through AudioKit (korin_audio.py). Its "korin-audio: <state>" lines
# become voice events: connecting, listening (with the microphone's level), speaking; the end of the call: idle, or
# error with what the SDK said (it says only the failure's class, never credentials).
from __future__ import annotations

import os
import signal
import subprocess
import sys
import threading

LAUNCHER = os.environ.get("MUSEGADGET_LAUNCHER", "/bin/musegadget")


class VoiceChild:
    def __init__(self, vm_id: str, log, on_end) -> None:
        from musegadget.korin_ui import emit
        self._emit, self._log, self._on_end = emit, log, on_end
        self._last_error = ""
        self._stopping = False
        emit({"ev": "voice", "state": "connecting", "detail": ""})
        self.proc = subprocess.Popen(
            [sys.executable, "-I", LAUNCHER, "voice-call", "--live", "--vm-id", vm_id],
            stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, bufsize=1,
            errors="replace")
        threading.Thread(target=self._read, name="voice", daemon=True).start()

    def _read(self) -> None:
        for line in self.proc.stdout:
            line = line.rstrip("\n")
            if line.startswith("korin-audio: "):
                state = line[len("korin-audio: "):]
                if state.startswith("mic "):
                    try:
                        level = int(state[4:])
                    except ValueError:
                        continue
                    self._emit({"ev": "voice", "state": "listening", "level": max(0, min(level, 32767))})
                elif state in ("listening", "speaking"):
                    self._emit({"ev": "voice", "state": state, "detail": ""})
                continue
            if "failed" in line or "unavailable" in line or "error" in line.lower():
                self._last_error = line
            self._log("voice", line)
        code = self.proc.wait()
        if code == 0 or self._stopping or code in (130, -signal.SIGTERM):
            self._emit({"ev": "voice", "state": "idle", "detail": ""})
        else:
            self._emit({"ev": "voice", "state": "error", "detail": self._last_error or f"code {code}"})
        self._on_end()

    def stop(self, wait: float = 5.0) -> None:
        self._stopping = True
        if self.proc.poll() is not None:
            return
        try:
            self.proc.send_signal(signal.SIGINT)   # the SDK hangs up cleanly on Ctrl-C
            self.proc.wait(wait)
        except (OSError, subprocess.TimeoutExpired):
            try:
                self.proc.kill()
            except OSError:
                pass
