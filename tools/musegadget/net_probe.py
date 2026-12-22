"""Sonde HTTPS de MuseGadget (docs/MUSEGADGET.md) : pourquoi « VM fetch failed : handshake timed out » ?

    python3 net_probe.py [hôte ...]          (par défaut api.muse.ai, puis www.google.com pour comparer)

Pour chaque hôte : la résolution DNS, la connexion TCP, puis la négociation TLS avec le contexte de MuseGadget (le
magasin de Korin sans les racines que le SDK refuse, comme /bin/musegadget le prépare), en TLS 1.3 puis en TLS 1.2 seul,
avec le temps de chaque étape ; enfin un GET de /fetch_vms sans jeton (401 attendu : le serveur répond). N'envoie aucun
jeton ni aucune donnée de l'utilisateur.
"""
import os
import socket
import ssl
import sys
import time
import urllib.error
import urllib.request

sys.path.insert(0, os.environ.get("MUSEGADGET_LIB", "/lib"))
TIMEOUT = 20


def context(max13=True):
    try:
        from musegadget import korin_trust
        from pathlib import Path
        korin_trust.prepare(Path(os.environ.get("MUSEGADGET_STATE_DIR", os.path.expanduser("~/.musegadget"))))
    except Exception as exc:  # sans le paquet : le magasin du système
        print(f"  (magasin de musegadget indisponible : {exc})")
    ctx = ssl.create_default_context()
    if not max13:
        ctx.maximum_version = ssl.TLSVersion.TLSv1_2
    return ctx


def probe(host):
    print(f"== {host}")
    t = time.monotonic()
    try:
        addrs = sorted({a[4][0] for a in socket.getaddrinfo(host, 443, socket.AF_INET, socket.SOCK_STREAM)})
    except OSError as exc:
        print(f"  DNS : échec ({exc})")
        return
    print(f"  DNS : {', '.join(addrs)} en {time.monotonic() - t:.2f} s")
    for label, max13 in (("TLS 1.3", True), ("TLS 1.2", False)):
        ctx = context(max13)
        t = time.monotonic()
        try:
            raw = socket.create_connection((host, 443), TIMEOUT)
        except OSError as exc:
            print(f"  TCP : échec en {time.monotonic() - t:.2f} s ({exc})")
            return
        tcp = time.monotonic() - t
        t = time.monotonic()
        try:
            with ctx.wrap_socket(raw, server_hostname=host) as s:
                print(f"  {label} : TCP {tcp:.2f} s, négociation {time.monotonic() - t:.2f} s : {s.version()}, "
                      f"{s.cipher()[0]}" + (f", groupe {s.group()}" if callable(getattr(s, "group", None)) else ""))
        except (OSError, ssl.SSLError) as exc:
            print(f"  {label} : TCP {tcp:.2f} s, négociation : ÉCHEC en {time.monotonic() - t:.2f} s ({exc})")
    if host == "api.muse.ai":
        t = time.monotonic()
        try:
            urllib.request.urlopen(urllib.request.Request(f"https://{host}/fetch_vms"), timeout=TIMEOUT,
                                   context=context())
            print(f"  GET /fetch_vms : 200 en {time.monotonic() - t:.2f} s")
        except urllib.error.HTTPError as exc:
            print(f"  GET /fetch_vms : HTTP {exc.code} en {time.monotonic() - t:.2f} s (le serveur répond)")
        except (OSError, ssl.SSLError) as exc:
            print(f"  GET /fetch_vms : ÉCHEC en {time.monotonic() - t:.2f} s ({exc})")


print(f"Python {sys.version.split()[0]}, {ssl.OPENSSL_VERSION}")
for h in sys.argv[1:] or ["api.muse.ai", "www.google.com"]:
    probe(h)
