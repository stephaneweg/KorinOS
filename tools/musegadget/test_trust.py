"""Essai hors ligne (WSL, sans réseau) du contournement de la racine emSign (docs/MUSEGADGET.md, korin_trust.py) :
tls.py du SDK refuse le magasin de Korin (skel/sd0/etc/ca-bundle), accepte la copie filtrée par korin_trust.

  sh tools/musegadget/build.sh ; python3 -I tools/musegadget/test_trust.py
"""
import os, sys, ssl, tempfile
from pathlib import Path
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.environ.get("MUSEGADGET_LIB") or os.path.join(ROOT, "build", "pc", "musegadget", "root", "lib"))
sys.dont_write_bytecode = True
bundle = os.path.join(ROOT, "skel", "sd0", "etc", "ca-bundle")
os.environ["SSL_CERT_FILE"] = bundle
os.environ["SSL_CERT_DIR"] = tempfile.mkdtemp()
from musegadget import tls, korin_trust
fails = 0
def check(ok, what):
    global fails
    print(("ok    " if ok else "ÉCHEC ") + what)
    fails += not ok
p = tls.trust_store_problem()
check(p is not None and "emSign ECC Root CA - G3" in p, "magasin de Korin refusé : %r" % p)
try:
    tls.client_context(); check(False, "client_context refuse le magasin de Korin")
except tls.TrustStoreError as e:
    check(True, "client_context refuse le magasin de Korin")
del os.environ["SSL_CERT_FILE"]
real_default = ssl.get_default_verify_paths
class P: pass
def fake():
    r = real_default(); q = P()
    for k in ("cafile","capath","openssl_cafile_env","openssl_cafile","openssl_capath_env","openssl_capath"):
        setattr(q, k, getattr(r, k))
    q.cafile = os.environ.get("SSL_CERT_FILE") or bundle
    return q
ssl.get_default_verify_paths = fake      # (le magasin par défaut de Korin : /etc/ca-bundle)
state = Path(tempfile.mkdtemp())
dropped = korin_trust.prepare(state)
check("emSign ECC Root CA - G3" in dropped, "racines écartées : %s" % dropped)
check(os.environ["SSL_CERT_FILE"].endswith("trust/ca-bundle.pem"), "SSL_CERT_FILE -> copie filtrée")
n_src = open(bundle).read().count("BEGIN CERTIFICATE"); n_dst = open(os.environ["SSL_CERT_FILE"]).read().count("BEGIN CERTIFICATE")
check(n_dst == n_src - len(dropped), "certificats : %d -> %d" % (n_src, n_dst))
check(tls.trust_store_problem() is None, "magasin filtré accepté")
tls._context = None
ctx = tls.client_context()
check(len(ctx.get_ca_certs()) == n_dst, "client_context : %d racines" % len(ctx.get_ca_certs()))
print("trust : %d échec(s)" % fails); sys.exit(1 if fails else 0)
