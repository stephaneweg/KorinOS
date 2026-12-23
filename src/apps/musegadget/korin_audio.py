# Korin OS: live voice audio for `musegadget voice-call --live` through AudioKit, in place of sounddevice/PortAudio
# (voice_audio.LiveAudio): the microphone and the speaker by /bin/akpipe (src/bin/akpipe), which reads and writes
# PCM16LE mono at 24 kHz on pipes. Same interface as voice_audio.LiveAudio: frames(), write(), queued_bytes, flush(),
# close().
#
# Playback is paced here in real time (never more than LEAD_S ahead of what the speaker has played), so
# queued_bytes and flush() mean what VoiceCall expects of them even with a pipe in between. What the call is doing
# goes to stderr as "korin-audio: <state>" lines for the MuseGadget window (korin_voice.py): listening, speaking,
# and "mic <rms>" about five times a second while listening.
#
# MUSEGADGET_AKPIPE: another akpipe; MUSEGADGET_MIC_SOURCE: its capture source (1: the output's loopback, for tests
# without a microphone).
from __future__ import annotations

import asyncio
import collections
import math
import os
import queue
import struct
import subprocess
import sys
import threading
import time

from musegadget.voice_audio import PLAYBACK_QUEUE_BYTES
from musegadget.voice_call import FRAME_BYTES, SAMPLE_RATE

LEAD_S = 0.12              # how far playback runs ahead of the speaker
SPEAKING_HOLD_S = 0.35     # quiet this long after the last written PCM: listening again
CAPTURE_FRAMES = 8         # newest 320 ms of capture, as LiveAudio


def wanted() -> bool:
    """Korin OS (its hardware manager is there), or MUSEGADGET_KORIN_AUDIO=1 (tests elsewhere, with a fake akpipe)."""
    return os.environ.get("MUSEGADGET_KORIN_AUDIO") == "1" or os.path.exists("/sys/svc/hwmanager")


def note(state: str) -> None:
    print(f"korin-audio: {state}", file=sys.stderr, flush=True)


class LiveAudio:
    queue_bytes = PLAYBACK_QUEUE_BYTES

    def __init__(self) -> None:
        akpipe = os.environ.get("MUSEGADGET_AKPIPE", "/bin/akpipe")
        source = os.environ.get("MUSEGADGET_MIC_SOURCE", "0")
        rate = str(SAMPLE_RATE)
        self._rec = subprocess.Popen([akpipe, "rec", rate, source], stdin=subprocess.DEVNULL,
                                     stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        self._play = subprocess.Popen([akpipe, "play", rate], stdin=subprocess.PIPE,
                                      stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        self._capture: queue.Queue[bytes] = queue.Queue(CAPTURE_FRAMES)
        self._playback: collections.deque[bytes] = collections.deque()
        self._playback_bytes = 0
        self._lock = threading.Lock()
        self._wake = threading.Event()
        self._closed = False
        self._speaking = False
        self._last_out = 0.0
        threading.Thread(target=self._read_mic, name="akpipe-rec", daemon=True).start()
        threading.Thread(target=self._write_speaker, name="akpipe-play", daemon=True).start()

    # -- microphone -------------------------------------------------------------
    def _read_mic(self) -> None:
        stream = self._rec.stdout
        count = 0
        while not self._closed:
            data = stream.read(FRAME_BYTES)
            if not data or len(data) < FRAME_BYTES:
                break
            try:
                self._capture.put_nowait(data)
            except queue.Full:
                try:
                    self._capture.get_nowait()
                except queue.Empty:
                    pass
                try:
                    self._capture.put_nowait(data)
                except queue.Full:
                    pass
            count += 1
            if count % 5 == 0 and not self._speaking:
                samples = struct.unpack(f"<{len(data) // 2}h", data)
                note(f"mic {int(math.sqrt(sum(s * s for s in samples) / len(samples)))}")

    async def frames(self):
        while True:  # admission can take seconds: do not replay pre-call capture
            try:
                self._capture.get_nowait()
            except queue.Empty:
                break
        note("listening")
        while True:
            if self._rec.poll() is not None or self._play.poll() is not None:
                raise OSError(f"audio stopped: {self._why()}")
            try:
                yield self._capture.get_nowait()
            except queue.Empty:
                await asyncio.sleep(0.01)

    # -- speaker ----------------------------------------------------------------
    def _write_speaker(self) -> None:
        sink = self._play.stdin
        start = None
        written = 0  # samples given to akpipe since `start`
        while not self._closed:
            with self._lock:
                pcm = self._playback.popleft() if self._playback else None
                if pcm is not None:
                    self._playback_bytes -= len(pcm)
            now = time.monotonic()
            if pcm is None:
                if self._speaking and now - self._last_out > SPEAKING_HOLD_S:
                    self._speaking = False
                    note("listening")
                if start is not None and written / SAMPLE_RATE < now - start:
                    start = None  # the speaker caught up: the next reply starts a new timeline
                self._wake.wait(0.02)
                self._wake.clear()
                continue
            if start is None:
                start, written = now, 0
            ahead = written / SAMPLE_RATE - (now - start)
            if ahead > LEAD_S:
                time.sleep(ahead - LEAD_S)
            try:
                sink.write(pcm)
                sink.flush()
            except (OSError, ValueError):
                break
            written += len(pcm) // 2
            self._last_out = time.monotonic()
            if not self._speaking:
                self._speaking = True
                note("speaking")

    @property
    def queued_bytes(self) -> int:
        if self._play.poll() is not None:
            raise OSError(f"audio stopped: {self._why()}")
        with self._lock:
            return self._playback_bytes

    def write(self, pcm: bytes) -> int:
        if not pcm or len(pcm) > FRAME_BYTES or len(pcm) % 2:
            raise ValueError("playback needs 1–960 PCM16 samples")
        if self._play.poll() is not None:
            raise OSError(f"audio stopped: {self._why()}")
        with self._lock:
            if self._playback_bytes + len(pcm) > PLAYBACK_QUEUE_BYTES:
                raise OSError("audio device playback queue full")
            self._playback.append(pcm)
            self._playback_bytes += len(pcm)
            queued = self._playback_bytes
        self._wake.set()
        return queued

    def flush(self) -> int:
        with self._lock:
            discarded = self._playback_bytes
            self._playback.clear()
            self._playback_bytes = 0
        return discarded

    def _why(self) -> str:
        for proc in (self._rec, self._play):
            if proc.poll() is not None and proc.stderr is not None:
                try:
                    text = proc.stderr.read().decode("utf-8", "replace").strip()
                except (OSError, ValueError):
                    text = ""
                if text:
                    return text
        return "akpipe ended"

    def close(self) -> None:
        self._closed = True
        self._wake.set()
        for proc in (self._rec, self._play):
            try:
                if proc is self._play and proc.stdin:
                    proc.stdin.close()
                proc.terminate()
                proc.wait(2)
            except (OSError, subprocess.TimeoutExpired):
                try:
                    proc.kill()
                except OSError:
                    pass
