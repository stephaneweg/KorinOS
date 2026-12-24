# Serveur d'essai de latence pour Jet : page HTTP, WebSocket en clair et en TLS (127.0.0.1).
import socket, ssl, threading, hashlib, base64, struct, time, json, sys, os, datetime, ipaddress

HERE = os.path.dirname(os.path.abspath(__file__))

def make_certs():
    if os.path.exists(HERE + "/bundle.pem"):
        return
    from cryptography import x509
    from cryptography.x509.oid import NameOID, ExtendedKeyUsageOID
    from cryptography.hazmat.primitives import hashes, serialization
    from cryptography.hazmat.primitives.asymmetric import ec
    now = datetime.datetime.now(datetime.timezone.utc)
    def name(cn): return x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, cn)])
    def build(subj, issuer, pub, key, ca):
        b = (x509.CertificateBuilder().subject_name(name(subj)).issuer_name(name(issuer)).public_key(pub)
             .serial_number(x509.random_serial_number()).not_valid_before(now - datetime.timedelta(days=1))
             .not_valid_after(now + datetime.timedelta(days=7))
             .add_extension(x509.BasicConstraints(ca=ca, path_length=None), True))
        if not ca:
            b = b.add_extension(x509.SubjectAlternativeName([x509.DNSName("localhost"),
                    x509.IPAddress(ipaddress.ip_address("127.0.0.1"))]), False)
            b = b.add_extension(x509.ExtendedKeyUsage([ExtendedKeyUsageOID.SERVER_AUTH]), False)
        return b.sign(key, hashes.SHA256())
    cak = ec.generate_private_key(ec.SECP256R1()); k = ec.generate_private_key(ec.SECP256R1())
    ca = build("jetbench CA", "jetbench CA", cak.public_key(), cak, True)
    leaf = build("localhost", "jetbench CA", k.public_key(), cak, False)
    pem = serialization.Encoding.PEM
    open(HERE + "/leaf.pem", "wb").write(leaf.public_bytes(pem) + k.private_bytes(pem,
        serialization.PrivateFormat.PKCS8, serialization.NoEncryption()))
    open(HERE + "/bundle.pem", "wb").write(open("/etc/ca-bundle", "rb").read() + b"\n" + ca.public_bytes(pem))

class Plain:
    def __init__(self, s): self.s = s
    def read(self): return self.s.recv(65536)
    def send(self, chunks): self.s.sendall(b"".join(chunks))

class Tls:
    """TLS par MemoryBIO : chaque morceau fait ses enregistrements, tous envoyes d'un seul coup."""
    def __init__(self, s, ctx):
        self.s = s; self.i = ssl.MemoryBIO(); self.o = ssl.MemoryBIO()
        self.t = ctx.wrap_bio(self.i, self.o, server_side=True)
        while True:
            try: self.t.do_handshake(); self.flush(); break
            except ssl.SSLWantReadError:
                self.flush(); d = s.recv(65536)
                if not d: raise EOFError
                self.i.write(d)
    def flush(self):
        d = self.o.read()
        if d: self.s.sendall(d)
    def read(self):
        while True:
            try: return self.t.read(65536)
            except ssl.SSLWantReadError:
                self.flush(); d = self.s.recv(65536)
                if not d: return b""
                self.i.write(d)
    def send(self, chunks):
        for c in chunks: self.t.write(c)
        self.flush()

def frame(op, data):
    n = len(data)
    h = bytes([0x80 | op]) + (bytes([n]) if n < 126 else bytes([126]) + struct.pack(">H", n) if n < 65536
                              else bytes([127]) + struct.pack(">Q", n))
    return h + data

def websocket(c, buf):
    lock = threading.Lock()
    def send(chunks):
        with lock: c.send(chunks)
    def later():
        def f():
            try: send([frame(1, b"tick")])
            except Exception: pass
        threading.Timer(3.0, f).start()
    while True:
        while True:
            if len(buf) >= 2:
                n = buf[1] & 127; off = 2
                if n == 126 and len(buf) >= 4: n = struct.unpack(">H", buf[2:4])[0]; off = 4
                elif n == 127 and len(buf) >= 10: n = struct.unpack(">Q", buf[2:10])[0]; off = 10
                if len(buf) >= off + 4 + n: break
            d = c.read()
            if not d: return
            buf += d
        op = buf[0] & 15; mask = buf[off:off+4]
        data = bytes(b ^ mask[i & 3] for i, b in enumerate(buf[off+4:off+4+n])); buf = buf[off+4+n:]
        if op == 8: return
        if op != 1: continue
        cmd = data.decode().split(":")
        if cmd[0] == "echo": send([frame(1, data)])
        elif cmd[0] == "big": later(); send([frame(2, os.urandom(int(cmd[1])))])
        elif cmd[0] == "burst": later(); send([frame(1, b"b%d " % i + b"x" * int(cmd[2])) for i in range(int(cmd[1]))])

def serve(s, ctx):
    try:
        s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        c = Tls(s, ctx) if ctx else Plain(s)
        buf = b""
        while True:
            while b"\r\n\r\n" not in buf:
                d = c.read()
                if not d: return
                buf += d
            head, buf = buf.split(b"\r\n\r\n", 1)
            lines = head.decode("latin1").split("\r\n"); method, path = lines[0].split()[:2]
            h = {l.split(":", 1)[0].lower(): l.split(":", 1)[1].strip() for l in lines[1:]}
            if h.get("upgrade", "").lower() == "websocket":
                acc = base64.b64encode(hashlib.sha1((h["sec-websocket-key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest())
                c.send([b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: " + acc + b"\r\n\r\n"])
                return websocket(c, buf)
            n = int(h.get("content-length", 0))
            while len(buf) < n: buf += c.read()
            body, buf = buf[:n], buf[n:]
            ctype = "text/plain"; out = b"ok"
            if method == "POST":
                line = body.decode(); print(line, flush=True)
                open(HERE + "/results.txt", "a").write(line + "\n")
            elif path.startswith("/page"):
                ctype = "text/html; charset=utf-8"; out = open(HERE + "/page.html", "rb").read()
            elif path.startswith("/idle"):
                ctype = "text/html"; out = b"<script>var w=new WebSocket('wss://127.0.0.1:18443/ws');w.onopen=()=>{w.send('echo:a');fetch('/result',{method:'POST',body:'ouvert'})};w.onclose=()=>fetch('/result',{method:'POST',body:'ferme'})</script>idle"
            elif path.startswith("/perf"):
                ctype = "text/html; charset=utf-8"; out = open(HERE + "/perf.html", "rb").read()
            elif path.startswith("/cached.js"):
                print("DEMANDE cached.js" + (" (revalidation)" if "if-none-match" in h or "if-modified-since" in h else ""), flush=True)
                out = b"/*" + b"x" * 300000 + b"*/"
                c.send([("HTTP/1.1 200 OK\r\nContent-Type: text/javascript\r\nContent-Length: %d\r\nCache-Control: public, max-age=86400\r\nETag: \"v1\"\r\nDate: %s\r\n\r\n" % (len(out), time.strftime("%a, %d %b %Y %H:%M:%S GMT", time.gmtime()))).encode() + out])
                continue
            elif path.startswith("/big.js"):
                print("DEMANDE big.js", flush=True)
                n = 6000000
                out = b"window.big='" + (b"0123456789abcdef" * (n // 16)) + b"';"
                c.send([("HTTP/1.1 200 OK\r\nContent-Type: text/javascript\r\nContent-Length: %d\r\nCache-Control: public, max-age=86400\r\nETag: \"b1\"\r\nDate: %s\r\n\r\n" % (len(out), time.strftime("%a, %d %b %Y %H:%M:%S GMT", time.gmtime()))).encode() + out])
                continue
            elif path.startswith("/feat"):
                ctype = "text/html; charset=utf-8"; out = open(HERE + "/feat.html", "rb").read()
            elif path.startswith("/probe.js"):
                ctype = "text/javascript; charset=utf-8"
                out = open(HERE + "/feat.html", encoding="utf-8").read().split("const probeSrc = `")[1].split("`;\nconst ask")[0].encode()
            elif path.startswith("/worker.js"):
                ctype = "text/javascript"; out = b"onmessage=e=>postMessage(e.data)"
            c.send([("HTTP/1.1 200 OK\r\nContent-Type: %s\r\nContent-Length: %d\r\nCache-Control: no-store\r\n\r\n" % (ctype, len(out))).encode() + out])
    except Exception as e:
        print("serveur:", repr(e), flush=True)
    finally:
        s.close()

def listen(port, ctx):
    for attempt in range(60):  # (netd garde un moment le port d'un serveur qui vient de finir)
        try:
            l = socket.socket(); l.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); l.bind(("127.0.0.1", port)); l.listen(16)
            break
        except OSError:
            l.close(); time.sleep(1)
    print("ecoute", port, flush=True)
    while True:
        s, _ = l.accept()
        threading.Thread(target=serve, args=(s, ctx), daemon=True).start()

make_certs()
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); ctx.load_cert_chain(HERE + "/leaf.pem")
threading.Thread(target=listen, args=(18443, ctx), daemon=True).start()
listen(18080, None)
