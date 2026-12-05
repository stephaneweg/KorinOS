//! L'essai de la commande `cortex`, lancée comme un agent la lance : sortie dans un tube, CORTEX_HOME.

use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

fn scratch() -> PathBuf {
    let d = std::env::temp_dir().join(format!("cortex-cli-{}", std::process::id()));
    let _ = fs::remove_dir_all(&d);
    fs::create_dir_all(&d).unwrap();
    d
}

fn put(root: &Path, rel: &str, text: &str) {
    let p = root.join(rel);
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    fs::write(p, text).unwrap();
}

/// Lance `cortex` : (code, sortie, erreurs).
fn cortex(home: &Path, agent: Option<&str>, args: &[&str], input: Option<&str>) -> (i32, String, String) {
    let mut c = Command::new(env!("CARGO_BIN_EXE_cortex"));
    c.args(args).env("CORTEX_HOME", home).env_remove("CORTEX_AGENT").stdout(Stdio::piped()).stderr(Stdio::piped());
    if let Some(a) = agent {
        c.env("CORTEX_AGENT", a);
    }
    c.stdin(if input.is_some() { Stdio::piped() } else { Stdio::null() });
    let mut child = c.spawn().unwrap();
    if let Some(i) = input {
        child.stdin.take().unwrap().write_all(i.as_bytes()).unwrap();
    }
    let o = child.wait_with_output().unwrap();
    (o.status.code().unwrap_or(-1), String::from_utf8_lossy(&o.stdout).into_owned(), String::from_utf8_lossy(&o.stderr).into_owned())
}

#[test]
fn the_command() {
    let root = scratch();
    let home = root.join("home");
    let mem = root.join("memory");
    let project = root.join("projet");
    fs::create_dir_all(&project).unwrap();
    put(&home, "config.toml", &format!("[[folder]]\nname = \"perso\"\npath = {:?}\ninbox = true\n", mem.to_string_lossy()));
    put(&mem, "domains/wifi/broadcom.md", "---\ntitle: Puce Broadcom\ntags: [pi]\n---\n# Puce Broadcom\n\nLe RTO perd les accusés.\n\n## Sondes\n\nFin de rafale.\n");
    put(&mem, "personal/sante.md", "---\ntitle: Santé\n---\nRendez-vous, accusés de réception.\n");
    put(&mem, "domains/dev/boucle.md", "---\ntitle: Boucle\ntype: snippet\n---\n```asm\nb loop\n```\n");
    put(
        &mem,
        "projects/p/_summary.md",
        &format!("---\ntype: summary\ntitle: Le projet\npaths: [{:?}]\n---\nRésumé du projet.\n", project.to_string_lossy()),
    );

    // chercher : un agent ne voit pas le personnel ; sans agent ni terminal, non plus ; --user, si
    let (code, out, _) = cortex(&home, Some("vibe"), &["search", "accusés", "--json"], None);
    assert_eq!(code, 0);
    let v: serde_json::Value = serde_json::from_str(&out).unwrap();
    assert_eq!(v.as_array().unwrap().len(), 1);
    assert_eq!(v[0]["note"], "perso:domains/wifi/broadcom.md");
    assert!(v[0]["excerpt"].as_str().unwrap().contains("**accusés**"));
    let (_, out, _) = cortex(&home, None, &["search", "accusés"], None);
    assert!(out.contains("Puce Broadcom") && !out.contains("Santé"), "{out}");
    let (_, out, _) = cortex(&home, None, &["search", "accusés", "--user"], None);
    assert!(out.contains("Santé"), "{out}");

    // lire une section, un bout de code ; introuvable : code 3
    let (_, out, _) = cortex(&home, Some("vibe"), &["read", "broadcom", "--section", "sondes"], None);
    assert!(out.starts_with("# Puce Broadcom (perso:domains/wifi/broadcom.md") && out.contains("Fin de rafale") && !out.contains("RTO"), "{out}");
    let (_, out, _) = cortex(&home, Some("vibe"), &["snippet", "boucle"], None);
    assert_eq!(out, "b loop\n");
    let (code, _, err) = cortex(&home, Some("vibe"), &["read", "personal/sante"], None);
    assert_eq!(code, 3, "{err}");

    // proposer (texte sur l'entrée), relire, accepter ; un secret : refusé
    let (code, out, err) = cortex(&home, Some("vibe"), &["propose", "--title", "Canal 11", "--domain", "wifi"], Some("Le canal 11 marche mieux.\n"));
    assert_eq!(code, 0, "{err}");
    assert!(out.starts_with("proposée, à relire : perso:inbox/"), "{out}");
    let name = out.trim().rsplit(' ').next().unwrap().to_string();
    let (_, out, _) = cortex(&home, None, &["review"], None);
    assert!(out.contains("« Canal 11 » (vibe)"), "{out}");
    let (code, out, _) = cortex(&home, None, &["accept", &name], None);
    assert_eq!((code, out.trim()), (0, "acceptée : perso:domains/wifi/canal-11.md"));
    let (code, _, err) = cortex(&home, Some("vibe"), &["propose", "--title", "x"], Some("token: ghp_abcdefghijklmnopqrstuvwxyz0123456789\n"));
    assert_eq!(code, 1);
    assert!(err.contains("secret"), "{err}");

    // le crochet de Claude Code : le dossier de la séance vient de l'entrée ; une erreur ne bloque jamais
    let hook_in = format!("{{\"session_id\":\"s1\",\"cwd\":{:?},\"hook_event_name\":\"SessionStart\"}}", project.to_string_lossy());
    let (code, out, _) = cortex(&home, None, &["brief", "--hook"], Some(&hook_in));
    assert_eq!(code, 0);
    assert!(out.contains("### Le projet") && out.contains("Résumé du projet."), "{out}");
    let broken = root.join("casse");
    put(&broken, "config.toml", "[[folder]]\nname = \"a:b\"\n");
    let (code, out, _) = cortex(&broken, None, &["brief", "--hook"], Some("pas du json"));
    assert_eq!((code, out.as_str()), (0, ""));
    let (code, _, err) = cortex(&broken, None, &["brief"], None);
    assert!(code == 1 && err.contains("config.toml"), "{err}");

    // usage
    let (code, _, err) = cortex(&home, None, &["inconnue"], None);
    assert_eq!(code, 2, "{err}");
    let (code, out, _) = cortex(&home, None, &["folders"], None);
    assert_eq!(code, 0);
    assert!(out.contains("perso : ") && out.contains("[propositions]"), "{out}");
    let _ = fs::remove_dir_all(&root);
}
