#!/usr/bin/env python3
"""Un petit serveur eD2k pour les essais de Korin EDK (aucun lien avec l'extérieur) : connexion, liste des fichiers offerts,
recherche par mots, sources, rappel des Low ID (un pseudo qui commence par « low »), et les réponses UDP.
server.py [port] [nom]"""
import socket, struct, sys, threading, zlib

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 4661
NAME = sys.argv[2] if len(sys.argv) > 2 else "Essai"
clients, lock, next_low = {}, threading.Lock(), [100]


def tags(d, p, n):
    out = {}
    for _ in range(n):
        t = d[p]; p += 1
        if t & 0x80:
            k = d[p]; p += 1
        else:
            l, = struct.unpack_from("<H", d, p); k = d[p + 2:p + 2 + l]; p += 2 + l
            k = k[0] if len(k) == 1 else k
        t &= 0x7F
        if t == 2:
            l, = struct.unpack_from("<H", d, p); v = d[p + 2:p + 2 + l]; p += 2 + l
        elif t == 3: v, = struct.unpack_from("<I", d, p); p += 4
        elif t == 8: v, = struct.unpack_from("<H", d, p); p += 2
        elif t == 9: v = d[p]; p += 1
        elif t == 11: v, = struct.unpack_from("<Q", d, p); p += 8
        elif 0x11 <= t <= 0x20: v = d[p:p + t - 0x10]; p += t - 0x10
        else: raise ValueError(t)
        out[k] = v
    return out, p


def stag(k, v): return struct.pack("<BHBH", 2, 1, k, len(v)) + v
def itag(k, v): return struct.pack("<BHBI", 3, 1, k, v)


def match(d, p, f):
    """évalue l'expression préfixée ; -> (vrai, position)"""
    o = d[p]; p += 1
    if o == 0:
        op = d[p]; a, p = match(d, p + 1, f); b, p = match(d, p, f)
        return (a and b if op == 0 else a or b if op == 1 else a and not b), p
    if o == 1:
        l, = struct.unpack_from("<H", d, p); s = d[p + 2:p + 2 + l].lower(); p += 2 + l
        return all(w in f["name"].lower() for w in s.split()), p
    if o == 2:
        l, = struct.unpack_from("<H", d, p); s = d[p + 2:p + 2 + l]; p += 2 + l
        k, = struct.unpack_from("<H", d, p); t = d[p + 2]; p += 2 + k
        return (f["type"] == s if t == 3 else f["name"].lower().endswith(b"." + s.lower())), p
    if o in (3, 8):
        v, = struct.unpack_from("<I" if o == 3 else "<Q", d, p); p += 4 if o == 3 else 8
        op = d[p]; k, = struct.unpack_from("<H", d, p + 1); t = d[p + 3]; p += 3 + k
        x = f["size"] if t == 2 else 1
        return (x > v if op == 1 else x < v if op == 2 else x == v), p
    raise ValueError(o)


def found(expr):
    seen = {}
    with lock:
        for c in clients.values():
            for h, f in c["files"].items():
                if match(expr, 0, f)[0]:
                    e = seen.setdefault(h, [f, 0, c]); e[1] += 1
    return seen


def entry(h, f, n, c):
    t = stag(1, f["name"]) + itag(2, f["size"] & 0xFFFFFFFF) + itag(0x15, n) + itag(0x30, n) + (stag(3, f["type"]) if f["type"] else b"")
    return h + struct.pack("<IHI", c["id"], c["port"], 4 + bool(f["type"])) + t


def sources(h):
    with lock:
        return [(c["id"], c["port"], c["hash"]) for c in clients.values() if h in c["files"]]


def pack(op, b): return struct.pack("<BIB", 0xE3, len(b) + 1, op) + b


def serve(s, a):
    me = None
    buf = b""
    try:
        while True:
            while len(buf) < 5 or len(buf) < 5 + struct.unpack_from("<I", buf, 1)[0]:
                d = s.recv(65536)
                if not d: return
                buf += d
            n, = struct.unpack_from("<I", buf, 1)
            proto, op, b, buf = buf[0], buf[5], buf[6:5 + n], buf[5 + n:]
            if proto == 0xD4: b = zlib.decompress(b)
            print(me and me['nick'], '%02x' % op, len(b), b[:24].hex(), flush=True)
            if op == 1:
                _, port, k = struct.unpack_from("<IHI", b, 16)
                t, _ = tags(b, 26, k)
                nick = t[1].decode("utf8", "replace")
                low = nick.startswith("low")
                if low: next_low[0] += 1; cid = next_low[0]
                else: cid, = struct.unpack("<I", socket.inet_aton(a[0]))
                me = dict(id=cid, port=port, hash=b[:16], files={}, sock=s, ip=a[0], nick=nick)
                with lock: clients[id(s)] = me
                print("connexion", nick, cid, flush=True)
                m = ("server version 17.15 (%s)\nBienvenue, %s." % (NAME, nick)).encode()
                s.sendall(pack(0x38, struct.pack("<H", len(m)) + m) + pack(0x40, struct.pack("<II", cid, 0x1 | 0x8 | 0x10 | 0x100)) +
                          pack(0x34, struct.pack("<II", len(clients), sum(len(c["files"]) for c in clients.values()))) +
                          pack(0x41, bytes(16) + socket.inet_aton(a[0]) + struct.pack("<HI", PORT, 2) + stag(1, NAME.encode()) + stag(11, b"serveur d'essai")))
            elif op == 0x15:
                k, = struct.unpack_from("<I", b); p = 4
                for _ in range(k):
                    h = b[p:p + 16]; m, = struct.unpack_from("<I", b, p + 22)
                    t, p = tags(b, p + 26, m)
                    me["files"][h] = dict(name=t[1], size=t[2], type=t.get(3, b"") if isinstance(t.get(3, b""), bytes) else b"")
            elif op == 0x16:
                r = found(b)
                s.sendall(pack(0x33, struct.pack("<I", len(r)) + b"".join(entry(h, *e) for h, e in r.items()) + b"\0"))
            elif op == 0x19:
                v = [x for x in sources(b[:16]) if x[2] != me["hash"]][:200]
                if v: s.sendall(pack(0x44, b[:16] + bytes([len(v)]) + b"".join(struct.pack("<IHB", i, p, 0x83) + h for i, p, h in v)))
            elif op == 0x1C:
                want, = struct.unpack("<I", b[:4])
                with lock: c = [c for c in clients.values() if c["id"] == want]
                print("rappel", want, len(c), flush=True)
                if c: c[0]["sock"].sendall(pack(0x35, socket.inet_aton(me["ip"]) + struct.pack("<H", me["port"])))
    except (OSError, ValueError, IndexError, struct.error) as e:
        print("client", a, repr(e), flush=True)
    finally:
        with lock: clients.pop(id(s), None)
        s.close()


def udp():
    u = socket.socket(socket.AF_INET, socket.SOCK_DGRAM); u.bind(("0.0.0.0", PORT + 4))
    while True:
        d, a = u.recvfrom(65536)
        op, b = d[1], d[2:]
        if op == 0x96: u.sendto(b"\xe3\x97" + b[:4] + struct.pack("<IIIIIII", 1234, 56789, 5000, 100, 200, 0x13B, 7), a)
        elif op == 0xA2: u.sendto(b"\xe3\xa3" + b[:4] + struct.pack("<I", 2) + stag(1, NAME.encode()) + stag(11, b"par UDP"), a)
        elif op in (0x90, 0x92, 0x98):
            if op == 0x90: _, p = tags(b, 4, struct.unpack_from("<I", b)[0]); b = b[p:]
            for h, e in found(b).items(): u.sendto(b"\xe3\x99" + entry(h, *e), a)
        elif op in (0x94, 0x9A):
            step = 20 if op == 0x94 else 16
            for i in range(0, len(b) - 15, step):
                v = [x for x in sources(b[i:i + 16]) if x[0] >= 0x1000000]
                if v: u.sendto(b"\xe3\x9b" + b[i:i + 16] + bytes([len(v)]) + b"".join(struct.pack("<IH", x, p) for x, p, _ in v), a)


threading.Thread(target=udp, daemon=True).start()
l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); l.bind(("0.0.0.0", PORT)); l.listen(20)
print("prêt", flush=True)
while True:
    s, a = l.accept()
    threading.Thread(target=serve, args=(s, a), daemon=True).start()
