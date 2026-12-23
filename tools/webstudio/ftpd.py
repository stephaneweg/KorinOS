#!/usr/bin/env python3
"""ftpd.py : un petit serveur FTP d'essai pour WebStudio (check.sh, et les essais sous QEMU).

    python3 -I tools/webstudio/ftpd.py DOSSIER [--port 2121] [--host 127.0.0.1] [--plain] [--strict] [--old]

Compte : korin / secret. TLS explicite (un certificat auto-signe est fait dans DOSSIER/../ftpd-cert, openssl).
--plain : sans TLS ; --strict : le canal de donnees doit reprendre la session du canal de commande (comme FileZilla
Server ou vsftpd) ; --old : ni MLSD ni EPSV (LIST et PASV seulement). Rien de tout cela n'est fait pour servir ailleurs.
"""
import argparse, os, socket, ssl, subprocess, threading, time

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("dir")
    ap.add_argument("--port", type=int, default=2121)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--plain", action="store_true")
    ap.add_argument("--strict", action="store_true")
    ap.add_argument("--old", action="store_true")
    o = ap.parse_args()
    root = os.path.abspath(o.dir)
    os.makedirs(root, exist_ok=True)
    ctx = None
    if not o.plain:
        c = os.path.join(os.path.dirname(root), "ftpd-cert")
        if not os.path.exists(c + ".pem"):
            subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "3650", "-subj", "/CN=localhost",
                            "-keyout", c + ".key", "-out", c + ".pem"], check=True, stderr=subprocess.DEVNULL)
        ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        ctx.load_cert_chain(c + ".pem", c + ".key")
    s = socket.create_server((o.host, o.port))
    print("ftpd", root, o.port, "sans TLS" if o.plain else "TLS", flush=True)
    while True:
        k, _ = s.accept()
        threading.Thread(target=client, args=(k, root, ctx, o), daemon=True).start()

def client(k, root, ctx, o):
    st = {"cwd": "/", "user": "", "in": False, "prot": False, "pasv": None, "from": None}
    f = k.makefile("rb")
    def say(t):
        k.sendall((t + "\r\n").encode())
    def path(a):
        v = os.path.normpath(os.path.join(st["cwd"], a)) if a else st["cwd"]
        v = "/" + v.lstrip("/")
        return v, os.path.join(root, v.lstrip("/"))
    def data(go):
        d, _ = st["pasv"].accept()
        st["pasv"].close()
        st["pasv"] = None
        say("150 ok")
        try:
            if st["prot"]:
                d = ctx.wrap_socket(d, server_side=True)
                if o.strict and not d.session_reused:
                    d.close()
                    say("522 SSL connection failed: session resuse required")
                    return
            go(d)
            if st["prot"]:
                try: d = d.unwrap()
                except (ssl.SSLError, OSError): pass
            d.close()
            say("226 fini")
        except (ssl.SSLError, OSError) as e:
            say("426 " + str(e).replace("\n", " "))
    def recv_file(p):
        def go(d):
            with open(p, "wb") as g:
                while True:
                    b = d.recv(65536)
                    if not b: break
                    g.write(b)
        return go
    def listing(p, mlsd):
        L = []
        for n in sorted(os.listdir(p)):
            q = os.path.join(p, n); i = os.stat(q); dr = os.path.isdir(q)
            if mlsd: L.append("type=%s;size=%d;modify=%s; %s" % ("dir" if dr else "file", i.st_size, time.strftime("%Y%m%d%H%M%S", time.gmtime(i.st_mtime)), n))
            else: L.append("%s 1 korin korin %d Dec 23 18:12 %s" % ("drwxr-xr-x" if dr else "-rw-r--r--", i.st_size, n))
        return "".join(x + "\r\n" for x in L).encode()
    say("220-Serveur d'essai\r\n220 pret")
    while True:
        l = f.readline()
        if not l: return
        l = l.decode("utf-8", "replace").rstrip("\r\n")
        c, _, a = l.partition(" ")
        c = c.upper()
        try:
            if c == "AUTH":
                if not ctx: say("502 pas de TLS"); continue
                say("234 TLS"); k = ctx.wrap_socket(k, server_side=True); f = k.makefile("rb")
            elif c == "USER": st["user"] = a; say("331 mot de passe ?")
            elif c == "PASS":
                st["in"] = st["user"] == "korin" and a == "secret"
                say("230 bonjour" if st["in"] else "530 non")
            elif c == "QUIT": say("221 au revoir"); return
            elif not st["in"]: say("530 qui etes-vous ?")
            elif c == "FEAT": say("211-FEAT" + ("" if o.old else "\r\n MLST type*;size*;modify*;\r\n EPSV") + "\r\n UTF8\r\n211 fin")
            elif c in ("OPTS", "TYPE", "PBSZ", "NOOP"): say("200 ok")
            elif c == "PROT": st["prot"] = a == "P"; say("200 ok")
            elif c == "PWD": say('257 "%s" ici' % st["cwd"])
            elif c == "CWD":
                v, p = path(a)
                if os.path.isdir(p): st["cwd"] = v; say("250 ok")
                else: say("550 pas de tel dossier")
            elif c in ("EPSV", "PASV"):
                if c == "EPSV" and o.old: say("500 inconnu"); continue
                st["pasv"] = socket.create_server((o.host, 0)); n = st["pasv"].getsockname()[1]
                say("229 (|||%d|)" % n if c == "EPSV" else "227 (10,9,8,7,%d,%d)" % (n >> 8, n & 255))
            elif c in ("MLSD", "LIST"):
                if c == "MLSD" and o.old: say("500 inconnu"); continue
                v, p = path(a.replace("-a ", ""))
                if not os.path.isdir(p): say("550 pas de tel dossier"); continue
                b = listing(p, c == "MLSD"); data(lambda d: d.sendall(b))
            elif c == "RETR":
                v, p = path(a)
                if not os.path.isfile(p): say("550 absent"); continue
                b = open(p, "rb").read(); data(lambda d: d.sendall(b))
            elif c == "STOR":
                v, p = path(a)
                if not os.path.isdir(os.path.dirname(p)): say("553 pas de dossier"); continue
                data(recv_file(p))
            elif c == "MKD": v, p = path(a); os.mkdir(p); say('257 "%s"' % v)
            elif c == "RMD": v, p = path(a); os.rmdir(p); say("250 ok")
            elif c == "DELE": v, p = path(a); os.unlink(p); say("250 ok")
            elif c == "RNFR": v, p = path(a); st["from"] = p; say("350 vers ?" if os.path.exists(p) else "550 absent")
            elif c == "RNTO": v, p = path(a); os.replace(st["from"], p); say("250 ok")
            elif c == "SIZE": v, p = path(a); say("213 %d" % os.path.getsize(p) if os.path.isfile(p) else "550 absent")
            elif c == "MDTM": v, p = path(a); say("213 " + time.strftime("%Y%m%d%H%M%S", time.gmtime(os.path.getmtime(p))))
            else: say("500 inconnu")
        except OSError as e:
            say("550 " + str(e).replace("\n", " "))

if __name__ == "__main__":
    main()
