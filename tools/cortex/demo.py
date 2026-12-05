#!/usr/bin/env python3
"""Une mémoire de démonstration pour essayer l'app Cortex et en faire des captures : le contenu d'exemple des
maquettes (docs/maquettes/cortex/maquettes.html : « Pièges FASMARM », ses liens, les catégories du rail, des
propositions dans « À relire », des bouts de code).

    python3 tools/cortex/demo.py DOSSIER
    CORTEX_HOME=DOSSIER/home cortex-app            (ou cortex-app --shot a.png --route note:perso:domains/dev/fasmarm/pieges.md)

DOSSIER/home : config.toml et l'index ; DOSSIER/memory : le dossier de mémoire « perso » (un dépôt git, pour
l'historique) ; DOSSIER/equipe : un second dossier, en lecture seule. Le dossier est refait à chaque fois.
"""

import os
import shutil
import subprocess
import sys

NOTES = {
    "domains/dev/fasmarm/_summary.md": ("fasmarm", "summary", "moi", "2026-11-18", {}, """
L'assembleur de Korin OS : FASM pour ARM64 (FASMARM). Ce qu'il faut savoir avant d'en écrire : les tailles des
données ne sont pas celles de FASM x86, et les appels système passent par la macro `sys`.

- [[Pièges FASMARM]]
- [[Tables des kits]]
"""),
    "domains/dev/fasmarm/pieges.md": ("Pièges FASMARM", "pitfall", "@user", "2026-11-21",
        {"domains": ["fasmarm"], "projects": ["Korin OS"], "tags": ["asm", "abi", "pieges"]}, """
Ce qui surprend en FASMARM, relevé dans les séances sur Korin OS.

## Tailles

**dw** = 32 bits, **dd** = 64 bits (et non 16 et 32 comme en FASM x86).
- `db` 8 bits, `dh` 16 bits.
- [x] vérifié sur le Pi 4

## Appels système

Toujours par la macro `sys SYS_xxx`, jamais par un numéro : les numéros sont dans `src/inc/syscalls.inc`. Voir
[[Appel système avec vérification]].

```fasmarm
        sys     SYS_OPEN
        cmp     x0, #0
        b.lt    .err            ; code d'erreur négatif dans x0
```

## Tables des kits

On ajoute à la fin d'un `.abi`, on ne retire ni ne déplace jamais. Pourquoi : les apps appellent par rang. Voir
[[Tables des kits]] et [[Renommer une ligne d'ABI]].

> [!NOTE]
> Renommer une ligne ne change pas l'ABI si tous les sources suivent : `tools/rename_ids.py`.

---

#asm #korin
"""),
    "domains/dev/fasmarm/tables-des-kits.md": ("Tables des kits", "note", "claude-code", "2026-11-14",
        {"domains": ["fasmarm"], "tags": ["abi"]}, """
Chaque kit (`src/kits/*/*.abi`) donne une table de fonctions ; les apps les appellent par leur rang.

- On ajoute à la fin.
- On ne retire ni ne déplace jamais.

Voir [[Pièges FASMARM]].
"""),
    "domains/dev/fasmarm/appel-systeme.md": ("Appel système avec vérification", "snippet", "@user", "2026-11-12",
        {"domains": ["fasmarm"], "tags": ["asm", "syscall"], "lang": "fasmarm"}, """
```fasmarm
        sys     SYS_OPEN                ; x0 = chemin, x1 = mode
        cmp     x0, #0
        b.lt    .err                    ; code d'erreur négatif dans x0
        mov     x19, x0                 ; le descripteur
        ret
.err:   neg     x0, x0
        bl      print_error
```

Le schéma de tous les appels qui peuvent échouer : le code d'erreur revient négatif dans `x0`. Voir [[Pièges FASMARM]].
"""),
    "domains/dev/fasmarm/kits-ajouter.md": ("Kits : ajouter une fonction", "procedure", "claude-code", "2026-11-10",
        {"domains": ["fasmarm"], "tags": ["abi"]}, """
1. Écrire la fonction dans le kit.
2. L'ajouter **à la fin** de la table `.abi` (voir [[Pièges FASMARM]]).
3. Augmenter la version du paquet.
"""),
    "domains/dev/rust/egui-panneaux.md": ("egui : panneaux imbriqués", "note", "vibe", "2026-12-01",
        {"domains": ["rust"], "tags": ["egui", "ui"]}, """
`Panel::left(id).show(ui, …)` dans un panneau central : le panneau se place dans l'espace du parent.
"""),
    "domains/dev/rust/sort-key.md": ("Trier sans allouer", "snippet", "@user", "2026-11-28",
        {"domains": ["rust"], "tags": ["rust"], "lang": "rust"}, """
```rust
// trier par une clé calculée une seule fois par élément
notes.sort_by_cached_key(|n| n.title.to_lowercase());
let n = notes.iter().filter(|n| n.kind == "snippet").count();
```
"""),
    "domains/ui-design/givre.md": ("Thème Givre", "note", "@user", "2026-11-30",
        {"domains": ["ui-design"], "tags": ["theme", "ui"]}, """
Les couleurs viennent toujours des jetons du thème (`ui_tokens()`), jamais en dur. Voir [[Pièges FASMARM]].
"""),
    "domains/wifi/coupures.md": ("Coupures Wi-Fi du Pi", "note", "vibe", "2026-12-04",
        {"domains": ["wifi"], "projects": ["Korin OS"], "tags": ["wifi", "pi"]}, """
Les coupures viennent de l'économie d'énergie du BCM43455 : la couper au démarrage.
"""),
    "projects/korin-os/_summary.md": ("Korin OS", "summary", "@user", "2026-11-20",
        {"tags": ["korin"], "domains": ["fasmarm", "ui-design"], "paths": ["HOME:/src/korin"]}, """
Le système d'exploitation pour Raspberry Pi 4, surtout en assembleur FASMARM. Voir [[Pièges FASMARM]].
"""),
    "projects/korin-os/onyx-ports.md": ("Ports d'Onyx : règles", "decision", "@user", "2026-11-19",
        {"projects": ["Korin OS"], "tags": ["onyx"]}, """
Une app portée garde son nom d'origine. Pièges de l'assembleur : [[Pièges FASMARM]].
"""),
    "projects/korin-os/qemu.md": ("Pièges de QEMU", "pitfall", "vibe", "2026-11-16",
        {"projects": ["Korin OS"], "tags": ["qemu"]}, """
QEMU (`-M raspi4b`) n'a pas de GPU et ne montre pas les fautes de cache du JIT. Voir [[Pièges FASMARM]].
"""),
    "projects/korin-os/renommer-abi.md": ("Renommer une ligne d'ABI", "procedure", "@user", "2026-11-11",
        {"projects": ["Korin OS"], "tags": ["abi"]}, """
`tools/rename_ids.py ANCIEN NOUVEAU` : tous les sources suivent, la table garde son rang.
"""),
    "projects/cortex/_summary.md": ("Cortex", "summary", "@user", "2026-12-02", {"paths": ["HOME:/src/korin/src/apps/cortex"]}, """
Le second cerveau des agents : une mémoire Markdown, un index, un serveur MCP.
"""),
    "projects/cortex/fts5.md": ("Index FTS5 : accents", "decision", "claude-code", "2026-12-02",
        {"projects": ["Cortex"], "tags": ["sqlite"]}, """
Le texte est replié (sans accents ni casse) avant l'index : « éte » trouve « Été ».
"""),
    "me/profil.md": ("Profil", "profile", "@user", "2026-11-01", {}, """
Développeur de Korin OS. Réponses en français ; code et noms en anglais.
"""),
    "personal/journal-21-nov.md": ("Journal du 21 nov.", "journal", "@user", "2026-11-21", {}, """
Relu les pièges de FASMARM : [[Pièges FASMARM]].
"""),
}

PROPOSALS = {
    "inbox/2026-12-05-coupures-wifi.md": ("Coupures Wi-Fi : la cause", "claude-code", "perso:domains/wifi/coupures.md",
        {"domains": ["wifi"], "projects": ["Korin OS"], "tags": ["wifi", "pi"]}, """
Les coupures viennent de l'économie d'énergie du BCM43455 : la couper au démarrage.

La commande : `iw dev wlan0 set power_save off`, dans `etc/rc` après le lien.
"""),
    "inbox/2026-12-04-jit-cache.md": ("JIT : vider le cache d'instructions", "vibe", None,
        {"domains": ["fasmarm"], "projects": ["Korin OS"], "tags": ["jit", "cache"]}, """
Après avoir écrit du code dans un tampon, le JIT doit nettoyer le cache de données puis invalider le cache
d'instructions (`dc cvau`, `ic ivau`, `dsb ish`, `isb`), sinon le Pi exécute l'ancien contenu.

QEMU ne montre pas ce défaut : à essayer sur le Pi.
"""),
}


def front(title, kind, author, date, extra):
    lines = ["---", f"title: {title}", f"type: {kind}"]
    for k in ("domains", "projects", "tags", "paths"):
        if k in extra:
            lines.append(f"{k}: [{', '.join(extra[k])}]")
    if "lang" in extra:
        lines.append(f"lang: {extra['lang']}")
    if author != "moi":
        lines.append(f"author: {author}")
    lines += [f"created: {date}", f"updated: {date}"]
    if author == "moi":
        lines.append("author: '@user'")
    for k in ("ai", "replaces", "session"):
        if k in extra:
            lines.append(f"{k}: {extra[k]}")
    lines.append("---")
    return "\n".join(lines) + "\n"


HAS_GIT = shutil.which("git") is not None


def git(mem, *args, date=None, env=None):
    if not HAS_GIT:
        return
    e = dict(os.environ, GIT_AUTHOR_NAME="moi", GIT_AUTHOR_EMAIL="moi@exemple.invalid", GIT_COMMITTER_NAME="moi",
             GIT_COMMITTER_EMAIL="moi@exemple.invalid")
    if date:
        e["GIT_AUTHOR_DATE"] = e["GIT_COMMITTER_DATE"] = f"{date}T12:00:00"
    e.update(env or {})
    subprocess.run(["git", "-C", mem, *args], check=True, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def write(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write(text)


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    root = os.path.abspath(sys.argv[1])
    shutil.rmtree(root, ignore_errors=True)
    os.makedirs(root)
    home, mem, team = (os.path.join(root, d) for d in ("home", "memory", "equipe"))
    os.makedirs(home, exist_ok=True)
    write(os.path.join(home, "config.toml"),
          f'[[folder]]\nname = "perso"\npath = {mem!r}\ninbox = true\n\n'
          f'[[folder]]\nname = "equipe"\npath = {team!r}\nwrite = false\n'.replace("'", '"'))
    if HAS_GIT:
        subprocess.run(["git", "init", "-q", mem], check=True)
    else:
        print("demo : git absent, les notes n'auront pas d'historique", file=sys.stderr)
    # l'historique de « Pièges FASMARM » : quatre versions
    pieges = "domains/dev/fasmarm/pieges.md"
    t, k, a, d, x, body = NOTES[pieges]
    for date, who, msg, cut in (("2026-11-02", "moi", "import de .agents/memory", 2),
                                ("2026-11-14", "Claude Code", "Claude Code (accepté)", 3),
                                ("2026-11-18", "moi", "appels système", 4)):
        parts = body.split("\n## ")
        write(os.path.join(mem, pieges), front(t, k, a, date, x) + "\n## ".join(parts[:cut - 1]) + "\n")
        git(mem, "add", "-A", date=date)
        git(mem, "commit", "-q", "-m", f"memory : {t} ({msg})", date=date, env={"GIT_AUTHOR_NAME": who})
    for path, (t, k, a, d, x, body) in NOTES.items():
        write(os.path.join(mem, path), front(t, k, a, d, x) + body.lstrip("\n"))
    for path, (t, a, rep, x, body) in PROPOSALS.items():
        x = dict(x)
        if rep:
            x["replaces"] = rep
        x["session"] = "s2" if a == "vibe" else "s1"
        x["ai"] = "yes"
        write(os.path.join(mem, path), front(t, "note", a, "2026-12-05", x) + body.lstrip("\n"))
    git(mem, "add", "-A", date="2026-11-21")
    git(mem, "commit", "-q", "-m", "memory : Pièges FASMARM (dd = 64 bits)", date="2026-11-21")
    # une copie en conflit d'un service de synchronisation
    write(os.path.join(mem, "domains/ui-design/givre (1).md"),
          front("Thème Givre", "note", "moi", "2026-12-03", {"domains": ["ui-design"]}) +
          "Les couleurs viennent toujours des jetons du thème, jamais en dur.\n\nLe bleu d'accent : `accent`.\n")
    # le dossier de l'équipe, en lecture seule
    write(os.path.join(team, "domains/dev/rust/cargo-korin.md"),
          front("Construire pour Korin", "procedure", "claude-code", "2026-11-25", {"domains": ["rust"], "tags": ["rust", "korin"]}) +
          "`ARCH=x86_64 bash tools/cortex/build.sh` construit la cible `x86_64-unknown-korin`.\n")
    print(f"CORTEX_HOME={home}")


if __name__ == "__main__":
    main()
