//! L'essai de l'index, le même partout : `cargo test` sur la machine de construction, le programme `fts5check` sous
//! Korin (QEMU) et sous Windows (tools/cortex/build.sh). Il écrit une vraie base dans un dossier, la referme, la
//! rouvre, et vérifie ce que la recherche doit faire.

use std::path::Path;

use crate::index::{Index, NoteRow, Query, MARK_CLOSE, MARK_OPEN};
use crate::visibility::Viewer;

/// Un contrôle : son nom et s'il passe, avec un détail quand il échoue.
pub struct Check {
    pub name: &'static str,
    pub ok: bool,
    pub detail: String,
}

fn note(path: &str, title: &str, tags: &[&str], body: &str) -> NoteRow {
    NoteRow {
        folder: "perso".into(),
        path: path.into(),
        title: title.into(),
        kind: "note".into(),
        author: "@user".into(),
        updated: "2026-12-04".into(),
        valid: true,
        ai: "yes".into(),
        tags: tags.iter().map(|t| t.to_string()).collect(),
        body: body.into(),
        mtime: 0,
        size: body.len() as i64,
        ..Default::default()
    }
}

/// Les notes d'essai : du français avec des accents, un mot dans le titre de l'une et dans le texte de l'autre.
pub fn sample() -> Vec<NoteRow> {
    vec![
        note("domains/wifi/coupures-pi.md", "Coupures Wi-Fi du Pi", &["wifi", "pi"],
             "Le RTO du Pi perd les accusés des PC pendant les rafales, hors netd et hors pilote."),
        note("domains/dev/fasmarm/pieges.md", "Pièges FASMARM", &["asm", "abi"],
             "dw vaut 32 bits et dd 64 bits. Les appels système passent par la macro sys, jamais par un numéro."),
        note("domains/securite/coffre.md", "Coffre à secrets", &["keyvault"],
             "La sécurité du coffre : l'identité d'un programme est le chemin de son exécutable."),
        note("projects/korin/journal.md", "Journal du projet", &["journal"],
             "Aujourd'hui : essai des coupures pendant un gros transfert, sans conclusion."),
    ]
}

/// Lance l'essai dans `dir` (créé s'il manque ; la base `fts5check.db` y est refaite).
pub fn run(dir: &Path) -> Vec<Check> {
    let mut out = Vec::new();
    let mut check = |name: &'static str, ok: bool, detail: String| out.push(Check { name, ok, detail });
    let db = dir.join("fts5check.db");
    let _ = std::fs::create_dir_all(dir);
    let _ = std::fs::remove_file(&db);

    // 1. écrire, refermer
    match Index::open(&db) {
        Ok(mut ix) => {
            let mut err = None;
            for n in sample() {
                if let Err(e) = ix.upsert(&n) {
                    err = Some(e.to_string());
                    break;
                }
            }
            check("écrire 4 notes dans un fichier", err.is_none(), err.unwrap_or_default());
            match ix.build_info() {
                Ok((v, opts)) => {
                    let fts5 = opts.iter().any(|o| o == "ENABLE_FTS5");
                    check("SQLite avec FTS5", fts5, format!("SQLite {v}"));
                }
                Err(e) => check("SQLite avec FTS5", false, e.to_string()),
            }
        }
        Err(e) => {
            check("ouvrir la base", false, e.to_string());
            return out;
        }
    }

    // 2. rouvrir et chercher
    let ix = match Index::open(&db) {
        Ok(ix) => ix,
        Err(e) => {
            check("rouvrir la base", false, e.to_string());
            return out;
        }
    };
    check("rouvrir : 4 notes", ix.count().map(|c| c == 4).unwrap_or(false), format!("{:?}", ix.count().ok()));

    let titles = |q: &str| ix.search(&Query::new(q, Viewer::User)).map(|h| h.into_iter().map(|h| h.title).collect::<Vec<_>>());

    let r = titles("securite");
    check("sans accent : « securite » trouve « sécurité »",
          matches!(&r, Ok(t) if t.first().map(String::as_str) == Some("Coffre à secrets")), format!("{r:?}"));

    let r = titles("coupures");
    check("le titre passe avant le texte (« coupures »)",
          matches!(&r, Ok(t) if t.len() == 2 && t[0] == "Coupures Wi-Fi du Pi"), format!("{r:?}"));

    let r = titles("coup");
    check("début de mot : « coup » trouve « coupures »", matches!(&r, Ok(t) if t.len() == 2), format!("{r:?}"));

    let r = titles("pi rafales");
    check("tous les mots exigés (« pi rafales »)",
          matches!(&r, Ok(t) if t == &vec!["Coupures Wi-Fi du Pi".to_string()]), format!("{r:?}"));

    let r = titles("abi");
    check("les étiquettes sont cherchées (« abi »)",
          matches!(&r, Ok(t) if t.first().map(String::as_str) == Some("Pièges FASMARM")), format!("{r:?}"));

    let r = titles("\"OR NEAR( * : ^");
    check("les opérateurs de FTS5 tapés sont des mots, pas une erreur", r.is_ok(), format!("{r:?}"));

    let r = ix.search(&Query::new("accusés", Viewer::User));
    let want = format!("{MARK_OPEN}accusés{MARK_CLOSE}");
    check("l'extrait marque le mot trouvé",
          matches!(&r, Ok(h) if h.len() == 1 && h[0].excerpt.contains(&want)),
          format!("{:?}", r.as_ref().map(|h| h.iter().map(|h| h.excerpt.clone()).collect::<Vec<_>>())));
    drop(ix);

    // 3. remplacer et retirer
    match Index::open(&db) {
        Ok(mut ix) => {
            let mut n = sample().remove(0);
            n.title = "Coupures Wi-Fi du Pi (seuil mesuré)".into();
            n.body = "Les pertes commencent à 900 ko/s.".into();
            let ok = ix.upsert(&n).is_ok()
                && ix.count().ok() == Some(4)
                && ix.search(&Query::new("rafales", Viewer::User)).map(|h| h.is_empty()).unwrap_or(false)
                && ix.search(&Query::new("seuil", Viewer::User)).map(|h| h.len() == 1).unwrap_or(false);
            check("remplacer une note (même chemin)", ok, String::new());
            let ok = ix.remove("perso", "domains/securite/coffre.md").unwrap_or(false)
                && ix.count().ok() == Some(3)
                && ix.search(&Query::new("coffre", Viewer::User)).map(|h| h.is_empty()).unwrap_or(false);
            check("retirer une note", ok, String::new());
        }
        Err(e) => check("rouvrir pour écrire", false, e.to_string()),
    }
    let _ = std::fs::remove_file(&db);
    out
}
