//! Ce que reçoit l'agent d'une séance, selon la plateforme (docs/etude/SECOND-CERVEAU.md §9.3) : le programme, les
//! variables, le briefing, les serveurs MCP.
//!
//! Le briefing va :
//!   - à Claude Code par `--append-system-prompt-file` (un fichier : pas de limite de ligne de commande sous Windows) ;
//!   - à claude-acp par `CLAUDE_ACP_BRIEF` (le fichier ; claude_acp/agent.py) ;
//!   - au Vibe de Korin avec son prompt de base (`KORIN_VIBE_BASE_PROMPT`, korin.patch) ;
//!   - à un autre agent ACP (Vibe hors de Korin) devant le premier message.
//!
//! `CORTEX_BRIEF_GIVEN` dit au crochet `cortex brief --hook` (cortex setup claude-code) de ne pas le redonner.
//!
//! Sous Korin, les agents ACP reçoivent ce que libacp leur préparait (acp_home, src/lib/acp/home.c) : leur dossier
//! du compte (`VIBE_HOME`, `CLAUDE_ACP_HOME` : ~/.local/<agent>), les compétences du système et des apps
//! (`VIBE_SKILL_PATHS`), le prompt de base de Vibe. Ce que libacp fait une fois par compte pour les comptes d'avant
//! (les anciens dossiers déplacés) reste à l'app de l'agent.

use std::collections::HashMap;
use std::path::{Path, PathBuf};

use crate::{Engine, McpServer, Spec};

/// Un agent qu'on peut choisir.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct AgentDef {
    /// le nom de l'agent pour la mémoire (`--agent`, ce qu'il voit, son budget de briefing)
    pub id: &'static str,
    pub label: &'static str,
    pub engine: Engine,
    pub blurb: &'static str,
}

pub const AGENTS: [AgentDef; 3] = [
    AgentDef {
        id: "claude-code",
        label: "Claude Code",
        engine: Engine::ClaudeCode,
        blurb: "Ton abonnement. Outils, accords, reprise.",
    },
    AgentDef { id: "vibe", label: "Vibe", engine: Engine::Acp, blurb: "Mistral, ou un point d'accès compatible OpenAI." },
    AgentDef { id: "claude-acp", label: "claude-acp", engine: Engine::Acp, blurb: "Clé d'API, sur Korin." },
];

pub fn agent(id: &str) -> Option<AgentDef> {
    AGENTS.iter().copied().find(|a| a.id == id)
}

/// Les outils de la mémoire (cortex mcp), donnés sans demander à Claude Code : la lecture, et la proposition, qui ne
/// fait que mettre une note dans « À relire ».
pub const MEMORY_TOOLS: [&str; 6] =
    ["memory_search", "memory_read", "memory_snippet", "memory_links", "memory_tags", "memory_propose"];

/// La machine : Korin ou non, sa racine (les essais : une racine d'essai), le dossier personnel, les variables.
#[derive(Clone, Debug)]
pub struct System {
    pub korin: bool,
    pub root: PathBuf,
    pub home: PathBuf,
    pub vars: HashMap<String, String>,
}

impl System {
    pub fn detect() -> System {
        let vars: HashMap<String, String> = std::env::vars().collect();
        let home = vars.get("HOME").or_else(|| vars.get("USERPROFILE")).map(PathBuf::from).unwrap_or_else(|| PathBuf::from("/"));
        System { korin: cfg!(target_os = "korin"), root: PathBuf::from("/"), home, vars }
    }

    fn var(&self, k: &str) -> Option<&str> {
        self.vars.get(k).map(String::as_str).filter(|v| !v.is_empty())
    }

    /// Un chemin du système (`/bin/claude` sous la racine).
    pub fn sys(&self, p: &str) -> PathBuf {
        self.root.join(p.trim_start_matches('/'))
    }

    /// La commande `cortex` : `CORTEX_CLI`, sinon /bin/cortex (Korin), sinon celle d'à côté de l'app, sinon le PATH.
    pub fn cortex(&self, beside: Option<&Path>) -> String {
        if let Some(p) = self.var("CORTEX_CLI") {
            return p.to_string();
        }
        if self.korin {
            return "/bin/cortex".into();
        }
        if let Some(dir) = beside {
            for name in ["cortex.exe", "cortex-cli.exe", "cortex"] {
                let p = dir.join(name);
                if p.is_file() {
                    return p.to_string_lossy().into_owned();
                }
            }
        }
        "cortex".into()
    }

    /// Le programme d'un agent : la variable d'essai, sinon la commande du système (Korin), sinon celle du PATH.
    pub fn program(&self, id: &str) -> String {
        let (var, name) = match id {
            "claude-code" => ("CORTEX_CLAUDE", "claude"),
            "vibe" => ("CORTEX_VIBE", "vibe-acp"),
            _ => ("CORTEX_CLAUDE_ACP", "claude-acp"),
        };
        if let Some(p) = self.var(var) {
            return p.to_string();
        }
        if let Some(p) = self.find(name) {
            return p.to_string_lossy().into_owned();
        }
        if self.korin {
            return format!("/bin/{name}");
        }
        name.to_string()
    }

    /// Où chercher un programme : le PATH ; sous Korin aussi /bin et /devtools/*/bin (vibe-acp, claude-acp et
    /// mai-acp sont dans le Python de /devtools) ; ailleurs aussi ~/.local/bin et ~/.claude/local (où s'installe
    /// claude : une app de bureau n'a pas toujours ~/.local/bin dans son PATH). Comme KorinStudio (agent.rs).
    fn search_dirs(&self) -> Vec<PathBuf> {
        let mut v: Vec<PathBuf> = self.var("PATH").map(|p| std::env::split_paths(p).collect()).unwrap_or_default();
        if self.korin {
            v.push(self.sys("/bin"));
            if let Ok(rd) = std::fs::read_dir(self.sys("/devtools")) {
                let mut more: Vec<PathBuf> = rd.flatten().map(|e| e.path().join("bin")).collect();
                more.sort();
                v.extend(more);
            }
        } else {
            v.push(self.home.join(".local").join("bin"));
            v.push(self.home.join(".claude").join("local"));
        }
        v
    }

    /// Un programme dans les dossiers de [`System::search_dirs`] (sous Windows : .exe, .cmd, .bat).
    pub fn find(&self, name: &str) -> Option<PathBuf> {
        let exts: &[&str] = if cfg!(windows) { &[".exe", ".cmd", ".bat", ""] } else { &[""] };
        for d in self.search_dirs() {
            for e in exts {
                let p = d.join(format!("{name}{e}"));
                if p.is_file() {
                    return Some(p);
                }
            }
        }
        None
    }
}

/// Ce qu'on lance pour un programme : sous Korin, un script (`#!/chemin/interp [arg]`, ou `#!/usr/bin/env prog`, que
/// Korin n'a pas) est lancé par son interprète, comme le fait KorinStudio ; ailleurs, le programme tel quel.
pub(crate) fn launcher(program: &str) -> (String, Vec<String>) {
    if cfg!(target_os = "korin") {
        let sys = System::detect();
        if let Some((exe, mut pre)) = shebang(Path::new(program), &|n| sys.find(n)) {
            pre.push(program.to_string());
            return (exe.to_string_lossy().into_owned(), pre);
        }
    }
    (program.to_string(), Vec::new())
}

/// L'interprète d'un script et ses arguments ; None si ce n'est pas un script ou si l'interprète manque.
fn shebang(p: &Path, find: &dyn Fn(&str) -> Option<PathBuf>) -> Option<(PathBuf, Vec<String>)> {
    use std::io::Read;
    let mut head = Vec::with_capacity(256);
    std::fs::File::open(p).ok()?.take(256).read_to_end(&mut head).ok()?;
    if !head.starts_with(b"#!") {
        return None;
    }
    let end = head.iter().position(|&c| c == b'\n').unwrap_or(head.len());
    let line = String::from_utf8_lossy(&head[2..end]).trim().to_string();
    let (interp, rest) = match line.find(char::is_whitespace) {
        Some(i) => (line[..i].to_string(), line[i..].trim().to_string()),
        None => (line.clone(), String::new()),
    };
    if interp.is_empty() {
        return None;
    }
    let ip = PathBuf::from(&interp);
    if ip.file_name().and_then(|s| s.to_str()) == Some("env") {
        let mut parts = rest.split_whitespace();
        let mut prog = parts.next()?;
        if prog == "-S" {
            prog = parts.next()?;
        }
        return Some((find(prog)?, parts.map(str::to_string).collect()));
    }
    let exe = if ip.is_file() { ip } else { find(ip.file_name()?.to_str()?)? };
    Some((exe, if rest.is_empty() { vec![] } else { vec![rest] }))
}

/// Ce qu'on demande.
#[derive(Clone, Debug)]
pub struct Plan {
    pub agent: AgentDef,
    pub cwd: PathBuf,
    /// l'identifiant de la séance pour Cortex (et `--session-id` de Claude Code)
    pub session: String,
    /// l'identifiant de l'agent, pour reprendre
    pub resume: Option<String>,
    /// le briefing (None : sans)
    pub brief: Option<String>,
    /// où l'écrire
    pub brief_file: PathBuf,
    /// les outils de la mémoire
    pub memory_tools: bool,
    /// la commande cortex
    pub cortex: String,
    pub model: Option<String>,
}

/// Le lancement de l'agent.
pub fn spec(plan: &Plan, sys: &System) -> Result<Spec, String> {
    let a = plan.agent;
    let mut s = Spec::new(a.engine, sys.program(a.id), &plan.cwd);
    if a.id == "vibe" {
        // (Vibe : un alias de son config.toml, pour cette séance seulement)
        if let Some(m) = &plan.model {
            s.env.push(("VIBE_ACTIVE_MODEL".into(), m.clone()));
        }
    } else {
        s.model = plan.model.clone();
    }
    s.env.push(("CORTEX_AGENT".into(), a.id.into()));
    s.env.push(("CORTEX_SESSION".into(), plan.session.clone()));
    let brief = plan.brief.as_deref().filter(|b| !b.trim().is_empty());
    if let Some(b) = brief {
        if let Some(d) = plan.brief_file.parent() {
            std::fs::create_dir_all(d).map_err(|e| format!("{} : {e}", d.display()))?;
        }
        std::fs::write(&plan.brief_file, b).map_err(|e| format!("{} : {e}", plan.brief_file.display()))?;
        s.env.push(("CORTEX_BRIEF_GIVEN".into(), "1".into()));
    }
    let brief_path = plan.brief_file.to_string_lossy().into_owned();
    let cortex_mcp = McpServer {
        name: "cortex".into(),
        command: plan.cortex.clone(),
        args: vec!["mcp".into(), "--agent".into(), a.id.into()],
        env: vec![("CORTEX_SESSION".into(), plan.session.clone())],
    };
    match a.engine {
        Engine::ClaudeCode => {
            if plan.resume.is_some() {
                s.resume = plan.resume.clone();
            } else {
                s.session_id = Some(plan.session.clone());
            }
            if brief.is_some() {
                s.system_prompt_file = Some(plan.brief_file.clone());
            }
            if plan.memory_tools {
                // (sous Korin, /bin/claude passe déjà /etc/cortex/mcp.json : le même serveur)
                if !(sys.korin && sys.sys("/etc/cortex/mcp.json").is_file()) {
                    s.mcp.push(cortex_mcp);
                }
                let allowed: Vec<String> = MEMORY_TOOLS.iter().map(|t| format!("mcp__cortex__{t}")).collect();
                s.args.extend(["--allowedTools".into(), allowed.join(",")]);
            }
        }
        Engine::Acp => {
            s.resume = plan.resume.clone();
            if plan.memory_tools {
                s.mcp.push(cortex_mcp);
                if sys.korin && sys.var("KORIN_MCP") != Some("0") && sys.sys("/bin/korin-mcp").is_file() {
                    s.mcp.insert(0, McpServer { name: "korin".into(), command: "/bin/korin-mcp".into(), args: vec![], env: vec![] });
                }
            }
            if sys.korin {
                korin_acp(&mut s, a.id, sys, brief.map(|_| brief_path.as_str()))?;
            } else if a.id == "claude-acp" {
                if brief.is_some() {
                    s.env.push(("CLAUDE_ACP_BRIEF".into(), brief_path.clone()));
                }
            } else if let Some(b) = brief {
                s.first_prompt_prefix = Some(b.to_string());
            }
        }
    }
    Ok(s)
}

/// acp_home (src/lib/acp/home.c) pour Vibe et claude-acp sous Korin.
fn korin_acp(s: &mut Spec, id: &str, sys: &System, brief: Option<&str>) -> Result<(), String> {
    let (var, local, res) = match id {
        "vibe" => ("VIBE_HOME", "vibe", "/res/agents/vibe"),
        _ => ("CLAUDE_ACP_HOME", "claude-acp", "/res/agents/claude-acp"),
    };
    let home = match sys.var(var) {
        Some(v) => PathBuf::from(v),
        None if id == "vibe" => crate::vibe::home(sys),
        None => {
            let base = if sys.home.as_os_str().len() > 1 { sys.home.clone() } else { PathBuf::new() };
            sys.root.join(base.strip_prefix("/").unwrap_or(&base)).join(".local").join(local)
        }
    };
    std::fs::create_dir_all(&home).map_err(|e| format!("{} : {e}", home.display()))?;
    s.env.push((var.into(), home.to_string_lossy().into_owned()));
    let res_dir = sys.sys(res);
    if id == "vibe" {
        let skills = format!("[\"{}\", \"{}\"]", sys.sys("/res/agents/skills").display(), sys.sys("/apps").display());
        s.env.push(("VIBE_SKILL_PATHS".into(), skills));
        s.env.push(("VIBE_DISABLED_TOOLS".into(), "[\"cron\", \"unified_harness_scratchpad\"]".into()));
        let base = res_dir.join("base.md");
        if base.is_file() {
            let mut list = format!("{}:{}", base.display(), res_dir.join("AGENTS.md").display());
            if let Some(b) = brief {
                list.push(':');
                list.push_str(b);
            }
            s.env.push(("KORIN_VIBE_BASE_PROMPT".into(), list));
        } else if let Some(b) = brief {
            // (un Vibe sans le prompt de base de Korin : le briefing devant le premier message)
            s.first_prompt_prefix = std::fs::read_to_string(b).ok();
        }
    } else {
        // ce que l'agent sait de Korin : copié dans le compte s'il y manque (il est à l'utilisateur une fois posé)
        let (from, to) = (res_dir.join("AGENTS.md"), home.join("AGENTS.md"));
        if from.is_file() && !to.exists() {
            let _ = std::fs::copy(&from, &to);
        }
        if let Some(b) = brief {
            s.env.push(("CLAUDE_ACP_BRIEF".into(), b.into()));
        }
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn scratch(name: &str) -> PathBuf {
        let d = std::env::temp_dir().join(format!("cortex-prep-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(&d).unwrap();
        d
    }

    fn plan(id: &str, dir: &Path) -> Plan {
        Plan {
            agent: agent(id).unwrap(),
            cwd: dir.into(),
            session: "s1".into(),
            resume: None,
            brief: Some("# Mémoire\n".into()),
            brief_file: dir.join("sessions").join("s1.brief.md"),
            memory_tools: true,
            cortex: "/bin/cortex".into(),
            model: None,
        }
    }

    fn env<'a>(s: &'a Spec, k: &str) -> Option<&'a str> {
        s.env.iter().find(|(a, _)| a == k).map(|(_, v)| v.as_str())
    }

    #[test]
    fn programs_and_scripts() {
        let d = scratch("find");
        std::fs::create_dir_all(d.join("devtools/python/bin")).unwrap();
        std::fs::create_dir_all(d.join("bin")).unwrap();
        std::fs::write(d.join("devtools/python/bin/python3"), "").unwrap();
        std::fs::write(d.join("devtools/python/bin/claude-acp"), "#!/usr/bin/env python3 -u\nimport x\n").unwrap();
        std::fs::write(d.join("bin/claude"), "#!/bin/bash\n").unwrap();
        let sys = System { korin: true, root: d.clone(), home: d.join("home"), vars: HashMap::new() };
        assert_eq!(sys.program("claude-acp"), d.join("devtools/python/bin/claude-acp").to_string_lossy());
        assert_eq!(sys.program("claude-code"), d.join("bin/claude").to_string_lossy());
        assert_eq!(sys.program("vibe"), "/bin/vibe-acp");
        let (exe, pre) = shebang(&d.join("devtools/python/bin/claude-acp"), &|n| sys.find(n)).unwrap();
        assert_eq!((exe, pre), (d.join("devtools/python/bin/python3"), vec!["-u".to_string()]));
        assert_eq!(shebang(&d.join("devtools/python/bin/python3"), &|n| sys.find(n)), None);
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn claude_code_elsewhere() {
        let d = scratch("cc");
        let sys = System { korin: false, root: d.clone(), home: d.clone(), vars: HashMap::new() };
        let s = spec(&plan("claude-code", &d), &sys).unwrap();
        assert_eq!((s.program.as_str(), s.engine), ("claude", Engine::ClaudeCode));
        assert_eq!(s.session_id.as_deref(), Some("s1"));
        assert_eq!(s.system_prompt_file.as_deref(), Some(d.join("sessions/s1.brief.md").as_path()));
        assert_eq!(std::fs::read_to_string(d.join("sessions/s1.brief.md")).unwrap(), "# Mémoire\n");
        assert_eq!(s.mcp[0].args, ["mcp", "--agent", "claude-code"]);
        assert!(s.args[1].contains("mcp__cortex__memory_propose"));
        assert_eq!(env(&s, "CORTEX_BRIEF_GIVEN"), Some("1"));
        // reprise, sans briefing ni outils
        let mut p = plan("claude-code", &d);
        p.resume = Some("old".into());
        p.brief = None;
        p.memory_tools = false;
        let s = spec(&p, &sys).unwrap();
        assert!(s.session_id.is_none() && s.resume.as_deref() == Some("old") && s.mcp.is_empty() && s.args.is_empty());
        assert!(s.system_prompt_file.is_none() && env(&s, "CORTEX_BRIEF_GIVEN").is_none());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn claude_code_on_korin_takes_the_system_server() {
        let d = scratch("cck");
        std::fs::create_dir_all(d.join("etc/cortex")).unwrap();
        std::fs::write(d.join("etc/cortex/mcp.json"), "{}").unwrap();
        let sys = System { korin: true, root: d.clone(), home: d.join("home"), vars: HashMap::new() };
        let s = spec(&plan("claude-code", &d), &sys).unwrap();
        assert_eq!(s.program, "/bin/claude");
        assert!(s.mcp.is_empty() && s.args[0] == "--allowedTools");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn acp_agents_on_korin() {
        let d = scratch("acpk");
        std::fs::create_dir_all(d.join("res/agents/vibe")).unwrap();
        std::fs::write(d.join("res/agents/vibe/base.md"), "base").unwrap();
        std::fs::create_dir_all(d.join("res/agents/claude-acp")).unwrap();
        std::fs::write(d.join("res/agents/claude-acp/AGENTS.md"), "korin").unwrap();
        std::fs::create_dir_all(d.join("bin")).unwrap();
        std::fs::write(d.join("bin/korin-mcp"), "").unwrap();
        let sys = System { korin: true, root: d.clone(), home: PathBuf::from("/home"), vars: HashMap::new() };
        let s = spec(&plan("vibe", &d), &sys).unwrap();
        assert_eq!((s.program.as_str(), s.engine), ("/bin/vibe-acp", Engine::Acp));
        let vh = d.join("home/.local/vibe");
        assert!(vh.is_dir());
        assert_eq!(env(&s, "VIBE_HOME"), Some(vh.to_str().unwrap()));
        let bp = env(&s, "KORIN_VIBE_BASE_PROMPT").unwrap();
        assert!(bp.ends_with(&format!("AGENTS.md:{}", d.join("sessions/s1.brief.md").display())), "{bp}");
        assert!(env(&s, "VIBE_SKILL_PATHS").unwrap().contains("res/agents/skills"));
        assert_eq!(s.mcp.iter().map(|m| m.name.as_str()).collect::<Vec<_>>(), ["korin", "cortex"]);
        assert!(s.first_prompt_prefix.is_none());
        let s = spec(&plan("claude-acp", &d), &sys).unwrap();
        assert_eq!(env(&s, "CLAUDE_ACP_BRIEF"), Some(d.join("sessions/s1.brief.md").to_str().unwrap()));
        assert_eq!(std::fs::read_to_string(d.join("home/.local/claude-acp/AGENTS.md")).unwrap(), "korin");
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn acp_agents_elsewhere() {
        let d = scratch("acp");
        let mut vars = HashMap::new();
        vars.insert("CORTEX_VIBE".to_string(), "/opt/vibe-acp".to_string());
        let sys = System { korin: false, root: d.clone(), home: d.clone(), vars };
        let s = spec(&plan("vibe", &d), &sys).unwrap();
        assert_eq!(s.program, "/opt/vibe-acp");
        assert_eq!(s.first_prompt_prefix.as_deref(), Some("# Mémoire\n"));
        assert_eq!(s.mcp.len(), 1);
        assert!(env(&s, "VIBE_ACTIVE_MODEL").is_none());
        // un modèle choisi : pour Vibe un alias de son config.toml, par l'environnement (pas --model)
        let s = spec(&Plan { model: Some("local/qwen".into()), ..plan("vibe", &d) }, &sys).unwrap();
        assert_eq!((env(&s, "VIBE_ACTIVE_MODEL"), s.model.as_deref()), (Some("local/qwen"), None));
        let s = spec(&plan("claude-acp", &d), &sys).unwrap();
        assert!(s.first_prompt_prefix.is_none() && env(&s, "CLAUDE_ACP_BRIEF").is_some());
        let _ = std::fs::remove_dir_all(&d);
    }
}
