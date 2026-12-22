# Korin OS : le magasin de certificats de musegadget.
#
# musegadget refuse toute connexion tant que le magasin du système garde une racine compromise
# (tls.COMPROMISED_ROOTS). Celui de Korin (/etc/ca-bundle) contient encore « emSign ECC Root CA - G3 »
# (docs/etude/MUSE-GADGET.md §2.3). Sans toucher au fichier du système, on donne à musegadget une copie
# sans les racines que tls.py récuse (compromises et retirées), par SSL_CERT_FILE ; SSL_CERT_DIR vise un
# dossier vide, pour qu'OpenSSL ne lise rien d'autre. La vérification de tls.py reste entière : elle lit
# cette copie.
#
# Fichier ajouté par Korin OS au paquet musegadget du Muse Gadget SDK (Apache 2.0, Meta Platforms).

from __future__ import annotations

import base64
import os
import re
import ssl
import tempfile
from pathlib import Path

SYSTEM_BUNDLE = "/etc/ca-bundle"
_PEM = re.compile(r"-----BEGIN CERTIFICATE-----\s+(.*?)\s+-----END CERTIFICATE-----", re.S)


def filtered_bundle(text: str) -> tuple[str, list[str]]:
    """Le texte PEM sans les racines récusées par tls.py ; et leurs noms."""
    from musegadget import tls

    kept, dropped = [], []
    for m in _PEM.finditer(text):
        try:
            der = base64.b64decode("".join(m.group(1).split()))
        except ValueError:
            continue
        name = tls.distrusted_name(der)
        if name:
            dropped.append(name)
        else:
            kept.append(m.group(0))
    return "\n".join(kept) + "\n", dropped


def prepare(state_dir: Path) -> list[str]:
    """Pose SSL_CERT_FILE et SSL_CERT_DIR (sauf s'ils le sont déjà) -> les racines écartées."""
    if os.environ.get("SSL_CERT_FILE"):
        return []
    source = ssl.get_default_verify_paths().cafile or SYSTEM_BUNDLE
    if not os.path.exists(source):
        source = SYSTEM_BUNDLE
    try:
        text = Path(source).read_text(encoding="ascii", errors="replace")
    except OSError:
        return []
    bundle, dropped = filtered_bundle(text)
    trust = state_dir / "trust"
    trust.mkdir(mode=0o700, parents=True, exist_ok=True)
    empty = trust / "empty"
    empty.mkdir(mode=0o700, exist_ok=True)
    target = trust / "ca-bundle.pem"
    fd, tmp = tempfile.mkstemp(dir=trust, prefix=".ca-")
    try:
        with os.fdopen(fd, "w", encoding="ascii") as f:
            f.write(bundle)
        os.replace(tmp, target)
    except OSError:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        return []
    os.environ["SSL_CERT_FILE"] = str(target)
    os.environ["SSL_CERT_DIR"] = str(empty)
    return dropped
