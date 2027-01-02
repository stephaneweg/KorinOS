//! L'essai de la commande `cortex`, lancée comme un agent la lance : sortie dans un tube, CORTEX_HOME.

use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

fn scratch(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("cortex-cli-{}-{name}", std::process::id()));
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
    let root = scratch("command");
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

/// Le serveur MCP : les requêtes d'un client (Claude Code : `initialize` 2025-11-25, ses notifications, la sonde
/// `server/discover`), une réponse par ligne, les outils vus par l'agent nommé par `clientInfo`.
#[test]
fn the_mcp_server() {
    let root = scratch("mcp");
    let home = root.join("home");
    let mem = root.join("memory");
    let project = root.join("projet");
    fs::create_dir_all(&project).unwrap();
    put(&home, "config.toml", &format!("[[folder]]\nname = \"perso\"\npath = {:?}\ninbox = true\n", mem.to_string_lossy()));
    put(&mem, "domains/wifi/broadcom.md", "---\ntitle: Puce Broadcom\ntags: [pi]\n---\n# Puce Broadcom\n\nLe RTO perd les accusés. Voir [[boucle]].\n\n## Sondes\n\nFin de rafale.\n");
    put(&mem, "personal/sante.md", "---\ntitle: Santé\n---\nRendez-vous, accusés de réception.\n");
    put(&mem, "domains/dev/boucle.md", "---\ntitle: Boucle\ntype: snippet\nlang: asm\n---\n```asm\nb loop\n```\n");
    let lines = [
        r#"{"jsonrpc":"2.0","id":"d","method":"server/discover","params":{}}"#.to_string(),
        r#"{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-11-25","capabilities":{},"clientInfo":{"name":"claude-code","version":"2.1"}}}"#.into(),
        r#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#.into(),
        r#"{"jsonrpc":"2.0","id":2,"method":"tools/list"}"#.into(),
        r#"{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"memory_search","arguments":{"query":"accusés"}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":4,"method":"tools/call","params":{"name":"memory_read","arguments":{"note":"broadcom","section":"sondes"}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"memory_snippet","arguments":{"name":"boucle"}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":6,"method":"tools/call","params":{"name":"memory_links","arguments":{"note":"broadcom"}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":7,"method":"tools/call","params":{"name":"memory_tags","arguments":{}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":8,"method":"tools/call","params":{"name":"memory_propose","arguments":{"title":"Canal 11","body":"Le canal 11 marche mieux.","domains":["wifi"]}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":9,"method":"tools/call","params":{"name":"memory_read","arguments":{"note":"personal/sante"}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":10,"method":"tools/call","params":{"name":"memory_propose","arguments":{"title":"x","body":"token: ghp_abcdefghijklmnopqrstuvwxyz0123456789"}}}"#.into(),
        r#"{"jsonrpc":"2.0","id":11,"method":"tools/call","params":{"name":"nexiste","arguments":{}}}"#.into(),
        "pas du json".into(),
        r#"{"jsonrpc":"2.0","id":12,"method":"ping"}"#.into(),
    ];
    let mut c = Command::new(env!("CARGO_BIN_EXE_cortex"));
    c.arg("mcp").env("CORTEX_HOME", &home).env_remove("CORTEX_AGENT").current_dir(&project);
    let mut child = c.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped()).spawn().unwrap();
    child.stdin.take().unwrap().write_all((lines.join("\n") + "\n").as_bytes()).unwrap();
    let o = child.wait_with_output().unwrap();
    assert!(o.status.success(), "{}", String::from_utf8_lossy(&o.stderr));
    let replies: Vec<serde_json::Value> = String::from_utf8_lossy(&o.stdout).lines().map(|l| serde_json::from_str(l).unwrap()).collect();
    assert_eq!(replies.len(), lines.len() - 1, "pas de réponse à une notification");
    let r = |id: serde_json::Value| replies.iter().find(|x| x["id"] == id).unwrap_or_else(|| panic!("pas de réponse {id}")).clone();
    let text = |id: i64| r(id.into())["result"]["content"][0]["text"].as_str().unwrap().to_string();
    assert_eq!(r("d".into())["error"]["code"], -32601);
    assert_eq!(r(1.into())["result"]["protocolVersion"], "2025-11-25");
    assert_eq!(r(1.into())["result"]["serverInfo"]["name"], "cortex");
    let tools = r(2.into())["result"]["tools"].as_array().unwrap().clone();
    assert_eq!(tools.len(), 10);
    let ro: Vec<bool> = tools.iter().map(|t| t["annotations"]["readOnlyHint"].as_bool().unwrap()).collect();
    assert_eq!(ro, vec![true, true, true, true, true, false, true, true, false, false]);
    // l'agent ne voit pas le personnel
    let found: serde_json::Value = serde_json::from_str(&text(3)).unwrap();
    assert_eq!(found.as_array().unwrap().len(), 1);
    assert_eq!(found[0]["note"], "perso:domains/wifi/broadcom.md");
    assert!(text(4).contains("Fin de rafale") && !text(4).contains("RTO"), "{}", text(4));
    let snip: serde_json::Value = serde_json::from_str(&text(5)).unwrap();
    assert_eq!((snip["lang"].as_str(), snip["code"].as_str()), (Some("asm"), Some("b loop\n")));
    assert!(text(6).contains("perso:domains/dev/boucle.md"), "{}", text(6));
    assert!(text(7).contains("\"pi\""), "{}", text(7));
    assert!(text(8).starts_with("proposée") && text(8).contains("perso:inbox/"), "{}", text(8));
    assert_eq!(r(9.into())["result"]["isError"], true);
    assert_eq!(r(10.into())["result"]["isError"], true);
    assert!(text(10).contains("secret"), "{}", text(10));
    assert_eq!(r(11.into())["error"]["code"], -32602);
    assert_eq!(r(serde_json::Value::Null)["error"]["code"], -32700);
    assert_eq!(r(12.into())["result"], serde_json::json!({}));
    // la proposition attend, signée par l'agent du client
    let (_, out, _) = cortex(&home, None, &["review"], None);
    assert!(out.contains("« Canal 11 » (claude-code)"), "{out}");
    let _ = fs::remove_dir_all(&root);
}

/// `cortex setup claude-code` : le crochet ajouté une fois, les réglages de l'utilisateur gardés, puis retiré.
#[test]
fn setup_for_claude_code() {
    let root = scratch("setup");
    let conf = root.join("claude");
    put(&conf, "settings.json", "{\n  \"theme\": \"dark\",\n  \"hooks\": {\"SessionStart\": [{\"matcher\": \"startup\", \"hooks\": [{\"type\": \"command\", \"command\": \"echo bonjour\"}]}]},\n  \"alwaysThinkingEnabled\": true\n}\n");
    // sans « claude » dans le PATH : la commande dit comment déclarer le serveur, elle ne lance rien
    let run = |args: &[&str]| {
        let o = Command::new(env!("CARGO_BIN_EXE_cortex"))
            .args(args)
            .env("CLAUDE_CONFIG_DIR", &conf)
            .env("CORTEX_HOME", root.join("home"))
            .env("PATH", "")
            .output()
            .unwrap();
        (o.status.code().unwrap_or(-1), String::from_utf8_lossy(&o.stdout).into_owned())
    };
    let (code, out) = run(&["setup", "claude-code"]);
    assert_eq!(code, 0, "{out}");
    assert!(out.contains("crochet ajouté") && out.contains("claude mcp add --scope user cortex"), "{out}");
    let t = fs::read_to_string(conf.join("settings.json")).unwrap();
    let v: serde_json::Value = serde_json::from_str(&t).unwrap();
    let keys: Vec<&String> = v.as_object().unwrap().keys().collect();
    assert_eq!(keys, vec!["theme", "hooks", "alwaysThinkingEnabled"], "ordre gardé");
    let groups = v["hooks"]["SessionStart"].as_array().unwrap();
    assert_eq!(groups.len(), 2);
    assert_eq!(groups[0]["hooks"][0]["command"], "echo bonjour");
    assert_eq!(groups[1]["matcher"], "startup|clear|compact");
    assert!(groups[1]["hooks"][0]["command"].as_str().unwrap().ends_with(" brief --hook --outside --agent claude-code"));
    let conf_toml = || fs::read_to_string(root.join("home").join("config.toml")).unwrap_or_default();
    assert!(conf_toml().contains("outside = [\"claude-code\"]"), "{}", conf_toml());
    // le briefing hors de l'app : seulement pour les agents choisis
    let brief = |agent: &str| {
        let o = Command::new(env!("CARGO_BIN_EXE_cortex"))
            .args(["brief", "--outside", "--agent", agent])
            .env("CORTEX_HOME", root.join("home"))
            .output()
            .unwrap();
        String::from_utf8_lossy(&o.stdout).into_owned()
    };
    assert!(brief("claude-code").starts_with("# Mémoire"));
    // lancé par l'app : il a déjà le sien
    let given = Command::new(env!("CARGO_BIN_EXE_cortex"))
        .args(["brief", "--outside", "--agent", "claude-code"])
        .env("CORTEX_HOME", root.join("home"))
        .env("CORTEX_BRIEF_GIVEN", "1")
        .output()
        .unwrap();
    assert!(given.status.success() && given.stdout.is_empty());
    assert_eq!(brief("vibe"), "");
    assert!(run(&["setup", "vibe"]).1.contains("vibe : briefing donné"));
    assert!(brief("vibe").starts_with("# Mémoire"));
    assert_eq!(brief("claude-acp"), "");
    assert!(run(&["setup", "claude-acp"]).1.contains("claude-acp : briefing donné"));
    assert!(brief("claude-acp").starts_with("# Mémoire"));
    assert!(run(&["setup", "claude-acp", "--remove"]).1.contains("claude-acp : briefing retiré"));
    assert_eq!(brief("claude-acp"), "");
    let (_, out) = run(&["setup", "claude-code"]);
    assert!(out.contains("déjà en place"), "{out}");
    let (code, out) = run(&["setup", "claude-code", "--remove"]);
    assert!(code == 0 && out.contains("crochet retiré"), "{out}");
    let v: serde_json::Value = serde_json::from_str(&fs::read_to_string(conf.join("settings.json")).unwrap()).unwrap();
    assert_eq!(v["hooks"]["SessionStart"].as_array().unwrap().len(), 1);
    assert!(conf_toml().contains("outside = [\"vibe\"]"), "{}", conf_toml());
    assert_eq!(brief("claude-code"), "");
    assert_eq!(run(&["setup", "inconnu"]).0, 2);
    let _ = fs::remove_dir_all(&root);
}

/// Plusieurs process ouvrent l'index ensemble (Claude Code lance le serveur MCP et le crochet du briefing en même
/// temps) : chacun attend son tour, aucun « database is locked ».
#[test]
fn concurrent_opens() {
    let root = scratch("concurrent");
    let home = root.join("home");
    let mem = root.join("memory");
    put(&home, "config.toml", &format!("[[folder]]\nname = \"perso\"\npath = {:?}\n", mem.to_string_lossy()));
    for i in 0..400 {
        put(&mem, &format!("domains/d{}/note-{i}.md", i % 6), &format!("---\ntitle: Note {i}\ntags: [t{}]\n---\nTexte {i}, accusés.\n", i % 5));
    }
    let kids: Vec<_> = (0..16)
        .map(|_| {
            let mut c = Command::new(env!("CARGO_BIN_EXE_cortex"));
            c.args(["brief", "--hook", "--agent", "claude-code"]).env("CORTEX_HOME", &home).env_remove("CORTEX_AGENT");
            c.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped()).spawn().unwrap()
        })
        .collect();
    for mut k in kids {
        drop(k.stdin.take());
        let o = k.wait_with_output().unwrap();
        let err = String::from_utf8_lossy(&o.stderr);
        assert!(o.status.success() && err.is_empty(), "{err}");
        assert!(String::from_utf8_lossy(&o.stdout).starts_with("# Mémoire de l'utilisateur"));
    }
    let _ = fs::remove_dir_all(&root);
}
