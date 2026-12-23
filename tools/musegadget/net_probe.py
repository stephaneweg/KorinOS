"""Sonde HTTPS de MuseGadget (docs/MUSEGADGET.md) : pourquoi « VM fetch failed : handshake timed out » ?

    python3 net_probe.py [hôte ...]          (par défaut api.muse.ai, puis www.google.com pour comparer)

Pour chaque hôte : la résolution DNS, puis PROBE_REPEAT (8) négociations TLS par variante (le contexte de MuseGadget :
le magasin de Korin sans les racines que le SDK refuse ; ClientHello court ; ALPN ; TLS 1.2 seul), comptées par issue
(ok, reset, délai, autre) ; enfin trois GET de /fetch_vms sans jeton (401 attendu : le serveur répond). N'envoie aucun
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
REPEAT = int(os.environ.get("PROBE_REPEAT", "8"))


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


def variants():
    """(nom, contexte) : le défaut de Python, un ClientHello court (une seule courbe, P-256 : sans la clé
    post-quantique X25519MLKEM768 d'OpenSSL 3.5, qui fait passer le ClientHello sur deux segments TCP), ALPN
    http/1.1 (comme urllib), TLS 1.2 seul."""
    out = [("défaut", context())]
    c = context()
    try:
        c.set_ecdh_curve("prime256v1")
        out.append(("ClientHello court (P-256)", c))
    except (ValueError, ssl.SSLError) as exc:
        print(f"  (pas de ClientHello court : {exc})")
    c = context()
    c.set_alpn_protocols(["http/1.1"])
    out.append(("ALPN http/1.1", c))
    out.append(("TLS 1.2 seul", context(False)))
    return out


def handshake(host, ctx):
    t = time.monotonic()
    try:
        raw = socket.create_connection((host, 443), TIMEOUT)
    except OSError as exc:
        return "tcp", f"TCP : {exc}", time.monotonic() - t
    port = raw.getsockname()[1]
    try:
        with ctx.wrap_socket(raw, server_hostname=host) as s:
            return "ok", f"{s.version()} (port {port})", time.monotonic() - t
    except (OSError, ssl.SSLError) as exc:
        kind = "reset" if isinstance(exc, ConnectionResetError) else \
               "délai" if isinstance(exc, (socket.timeout, TimeoutError)) else "autre"
        return kind, f"{exc} (port {port})", time.monotonic() - t


def probe(host):
    print(f"== {host}")
    t = time.monotonic()
    try:
        addrs = sorted({a[4][0] for a in socket.getaddrinfo(host, 443, socket.AF_INET, socket.SOCK_STREAM)})
    except OSError as exc:
        print(f"  DNS : échec ({exc})")
        return
    print(f"  DNS : {', '.join(addrs)} en {time.monotonic() - t:.2f} s")
    for name, ctx in variants():
        counts, last = {}, {}
        for _ in range(REPEAT):
            kind, text, dt = handshake(host, ctx)
            counts[kind] = counts.get(kind, 0) + 1
            last[kind] = f"{text}, {dt:.2f} s"
            time.sleep(0.3)
        summary = ", ".join(f"{k} {n}/{REPEAT}" for k, n in sorted(counts.items()))
        print(f"  {name} : {summary}")
        for kind, text in sorted(last.items()):
            if kind != "ok":
                print(f"      dernier {kind} : {text}")
    if host == "api.muse.ai":
        for _ in range(3):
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
