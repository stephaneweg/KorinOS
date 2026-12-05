//! `cortex setup claude-code [--remove]` : donner la mémoire à Claude Code lancé hors de l'app (§4.4) : le choix dans
//! `[brief] outside` de config.toml (main.rs), le crochet
//! `SessionStart` dans `~/.claude/settings.json` (le briefing au début de chaque séance), et hors de Korin le serveur
//! MCP par `claude mcp add` (sous Korin, `/bin/claude` le passe déjà par `--mcp-config=/etc/cortex/mcp.json`).
//! Les réglages de l'utilisateur sont gardés tels quels (ordre des clés compris) ; on ne touche qu'à notre entrée.

use std::path::{Path, PathBuf};

use serde_json::{json, Map, Value};

/// Les débuts de séance qui reçoivent le briefing : pas `resume` (il est déjà dans la conversation reprise).
pub const MATCHER: &str = "startup|clear|compact";

/// Le fichier des réglages de Claude Code de l'utilisateur.
pub fn settings_file() -> PathBuf {
    if let Ok(d) = std::env::var("CLAUDE_CONFIG_DIR") {
        if !d.is_empty() {
            return PathBuf::from(d).join("settings.json");
        }
    }
    let home = std::env::var_os(if cfg!(windows) { "USERPROFILE" } else { "HOME" })
        .filter(|h| !h.is_empty())
        .map(PathBuf::from)
        .unwrap_or_else(|| PathBuf::from(if cfg!(target_os = "korin") { "HOME:/" } else { "." }));
    home.join(".claude").join("settings.json")
}

/// La commande du crochet : ce programme, par son chemin (le `PATH` de Claude Code peut ne pas l'avoir).
pub fn hook_command(exe: &Path) -> String {
    // sous Windows, Claude Code lance ses crochets par Git Bash : des « / » (C:/Users/…/cortex.exe)
    let p = if cfg!(windows) { exe.to_string_lossy().replace('\\', "/") } else { exe.to_string_lossy().into_owned() };
    let q = if p.contains(' ') { format!("\"{p}\"") } else { p };
    format!("{q} brief --hook --outside --agent claude-code")
}

fn ours(h: &Value) -> bool {
    h.get("command").and_then(Value::as_str).is_some_and(|c| c.contains("cortex") && c.contains(" brief --hook"))
}

/// Ajoute (ou retire) le crochet dans les réglages ; vrai si quelque chose a changé.
pub fn edit(settings: &mut Value, command: Option<&str>) -> Result<bool, String> {
    if !settings.is_object() {
        if settings.is_null() {
            *settings = Value::Object(Map::new());
        } else {
            return Err("settings.json n'est pas un objet JSON".into());
        }
    }
    let root = settings.as_object_mut().unwrap();
    let hooks = root.entry("hooks").or_insert_with(|| json!({}));
    let hooks = hooks.as_object_mut().ok_or("settings.json : « hooks » n'est pas un objet")?;
    let start = hooks.entry("SessionStart").or_insert_with(|| json!([]));
    let groups = start.as_array_mut().ok_or("settings.json : « hooks.SessionStart » n'est pas une liste")?;
    // retirer nos entrées (et les groupes qu'elles laissent vides)
    let mut changed = false;
    for g in groups.iter_mut() {
        if let Some(list) = g.get_mut("hooks").and_then(Value::as_array_mut) {
            let before = list.len();
            list.retain(|h| !ours(h));
            changed |= list.len() != before;
        }
    }
    groups.retain(|g| g.get("hooks").and_then(Value::as_array).is_none_or(|l| !l.is_empty()));
    if let Some(cmd) = command {
        groups.push(json!({"matcher": MATCHER, "hooks": [{"type": "command", "command": cmd, "timeout": 30}]}));
        changed = true;
    }
    if groups.is_empty() {
        hooks.remove("SessionStart");
    }
    if hooks.is_empty() {
        root.remove("hooks");
    }
    Ok(changed)
}

/// Lit les réglages (absents : un objet vide).
pub fn load(path: &Path) -> Result<Value, String> {
    match std::fs::read_to_string(path) {
        Ok(t) if t.trim().is_empty() => Ok(json!({})),
        Ok(t) => serde_json::from_str(&t).map_err(|e| format!("{} : JSON illisible ({e}) ; rien n'est changé", path.display())),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(json!({})),
        Err(e) => Err(format!("{} : {e}", path.display())),
    }
}

/// Le crochet est-il déjà en place, avec cette commande ?
pub fn installed(settings: &Value, command: &str) -> bool {
    settings
        .pointer("/hooks/SessionStart")
        .and_then(Value::as_array)
        .into_iter()
        .flatten()
        .filter(|g| g.get("matcher").and_then(Value::as_str) == Some(MATCHER))
        .filter_map(|g| g.get("hooks").and_then(Value::as_array))
        .flatten()
        .any(|h| h.get("command").and_then(Value::as_str) == Some(command))
}
