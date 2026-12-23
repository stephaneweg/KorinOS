#!/usr/bin/env python3
"""Essai de la reprise de la recherche des VM (korin.patch, muse_api.fetch_vms_with_status) : WSL ou Korin.

  MUSEGADGET_LIB=build/pc/musegadget/root/lib python3 tools/musegadget/test_fetch_retry.py

Vérifie : deux connexions coupées puis une réponse donnent la liste ; trois coupures donnent (aucune VM, None) ;
un 401 n'est pas repris ; chaque essai a son délai court ; la réponse illisible n'est pas reprise.
"""
import io
import json
import os
import sys
import urllib.error

sys.path.insert(0, os.environ["MUSEGADGET_LIB"])
from musegadget import muse_api  # noqa: E402

fails = 0


def check(cond, what):
    global fails
    print(("ok    " if cond else "ÉCHEC ") + what)
    if not cond:
        fails += 1


class Resp(io.BytesIO):
    def getcode(self):
        return 200


BODY = json.dumps({"vm_list": [{"vm_url": "wss://vm1.example.invalid/x", "vm_auth_token": "t", "vm_id": "vm1"}]})


def run(script):
    calls = []

    def fake_open(req, timeout):
        calls.append(timeout)
        step = script[min(len(calls), len(script)) - 1]
        if isinstance(step, BaseException):
            raise step
        return Resp(step.encode())

    muse_api._open, muse_api.time.sleep = fake_open, lambda s: None
    return muse_api.fetch_vms_with_status("token", "https://api.example.invalid"), calls


reset = ConnectionResetError(104, "Connection reset by peer")
(vms, status), calls = run([reset, urllib.error.URLError(TimeoutError("handshake timed out")), BODY])
check(status == 200 and len(vms) == 1 and len(calls) == 3, "deux coupures puis la réponse : 1 VM au 3e essai")
check(all(t == muse_api.FETCH_ATTEMPT_TIMEOUT_S for t in calls), "chaque essai a le délai court")
check(muse_api.FETCH_ATTEMPTS * muse_api.FETCH_ATTEMPT_TIMEOUT_S <= muse_api.FETCH_TIMEOUT_S,
      "tous les essais tiennent dans FETCH_TIMEOUT_S")
(vms, status), calls = run([reset])
check(vms == [] and status is None and len(calls) == muse_api.FETCH_ATTEMPTS, "trois coupures : aucune VM, None")
(vms, status), calls = run([urllib.error.HTTPError("u", 401, "no", {}, None)])
check(status == 401 and len(calls) == 1, "un 401 n'est pas repris")
(vms, status), calls = run(["{pas du json"])
check(status is None and len(calls) == 1, "une réponse illisible n'est pas reprise")
print(f"{fails} échec(s)")
sys.exit(1 if fails else 0)
