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

pub const AGENTS: [AgentDef; 4] = [
    AgentDef {
        id: "claude-code",
        label: "Claude Code",
        engine: Engine::ClaudeCode,
        blurb: "Ton abonnement. Outils, accords, reprise.",
    },
    AgentDef { id: "vibe", label: "Vibe", engine: Engine::Acp, blurb: "Mistral, ou un point d'accès compatible OpenAI." },
    AgentDef { id: "claude-acp", label: "claude-acp", engine: Engine::Acp, blurb: "Clé d'API, sur Korin." },
    AgentDef {
        id: "openai",
        label: "Compatible OpenAI",
        engine: Engine::OpenAi,
        blurb: "Tout modèle compatible OpenAI. Rien à installer.",
    },
];

/// L'agent d'un identifiant (aussi ceux qu'on ne propose pas ici : une séance d'ailleurs se lit).
pub fn agent(id: &str) -> Option<AgentDef> {
    AGENTS.iter().copied().find(|a| a.id == id)
}

/// Les agents qu'on propose sur cette plateforme (étape 9) : sous Korin, ceux du système (Vibe et claude-acp sont
/// dans le Python de /devtools) ; sous Windows, Claude Code et l'agent intégré (pas de Python à installer) ; ailleurs
/// (l'hôte de développement), Claude Code, Vibe et l'agent intégré.
pub fn agents() -> Vec<AgentDef> {
    let ids: &[&str] = if cfg!(target_os = "korin") {
        &["claude-code", "vibe", "claude-acp"]
    } else if cfg!(windows) {
        &["claude-code", "openai"]
    } else {
        &["claude-code", "vibe", "openai"]
    };
    ids.iter().filter_map(|id| agent(id)).collect()
}

/// Les outils de la mémoire (cortex mcp), donnés sans demander à Claude Code : la lecture, et la proposition, qui ne
/// fait que mettre une note dans « À relire ».
pub const MEMORY_TOOLS: [&str; 6] =
    ["memory_search", "memory_read", "memory_snippet", "memory_links", "memory_tags", "memory_propose"];

/// Les outils des tâches (cortex mcp), donnés sans demander aussi : ils n'écrivent que le suivi des tâches.
pub const TEAM_SERVER: &str = "team";
pub const TASK_TOOLS: [&str; 4] = ["task_list", "task_read", "task_add", "task_update"];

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
        // (Windows : USERPROFILE, celui de Claude Code et de Vibe ; un HOME posé par Git Bash ou MSYS n'est pas le leur)
        let (a, b) = if cfg!(windows) { ("USERPROFILE", "HOME") } else { ("HOME", "USERPROFILE") };
        let home = vars.get(a).or_else(|| vars.get(b)).filter(|h| !h.is_empty()).map(PathBuf::from).unwrap_or_else(|| PathBuf::from("/"));
        System { korin: cfg!(target_os = "korin"), root: PathBuf::from("/"), home, vars }
    }

    fn var(&self, k: &str) -> Option<&str> {
        self.vars.get(k).map(String::as_str).filter(|v| !v.is_empty())
    }

    /// Le dossier de Claude Code : `CLAUDE_CONFIG_DIR`, sinon ~/.claude.
    pub fn claude_dir(&self) -> PathBuf {
        match self.var("CLAUDE_CONFIG_DIR") {
            Some(d) => PathBuf::from(d),
            None => self.home.join(".claude"),
        }
    }

    /// Le compte sur lequel une séance de Claude Code tourne.
    pub fn claude_account(&self) -> ClaudeAccount {
        let logged = self.claude_dir().join(".credentials.json").is_file();
        let key = self.var("ANTHROPIC_API_KEY").is_some();
        match (logged, key) {
            (true, true) if self.var("CORTEX_CLAUDE_AUTH") == Some("apikey") => ClaudeAccount::ApiKey,
            (true, _) => ClaudeAccount::Subscription { key_set_aside: key },
            (false, true) => ClaudeAccount::ApiKey,
            (false, false) => ClaudeAccount::Unknown,
        }
    }

    /// Les points d'accès de l'agent intégré : `agent/` dans le dossier des réglages de Cortex (`CORTEX_HOME`, sinon
    /// %APPDATA%\Cortex, ~/.config/cortex ; HOME:/cortex sous Korin), au format de Vibe ([`crate::vibe`] :
    /// config.toml, et les clés dans .env).
    pub fn endpoints_home(&self) -> PathBuf {
        let config = if let Some(h) = self.var("CORTEX_HOME") {
            PathBuf::from(h)
        } else if self.korin {
            PathBuf::from("HOME:/cortex")
        } else if cfg!(windows) {
            self.var("APPDATA").map(PathBuf::from).unwrap_or_else(|| self.home.join("AppData").join("Roaming")).join("Cortex")
        } else {
            self.var("XDG_CONFIG_HOME").map(PathBuf::from).unwrap_or_else(|| self.home.join(".config")).join("cortex")
        };
        config.join("agent")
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
        // à côté de l'app : bin\cortex.exe (le zip de Windows : l'app est Cortex.exe, que Windows ne distingue pas de
        // cortex.exe), cortex-cli.exe, cortex ; jamais l'app elle-même
        if let Some(dir) = beside {
            let me = std::env::current_exe().ok().and_then(|p| p.canonicalize().ok());
            for name in ["bin/cortex.exe", "cortex-cli.exe", "cortex.exe", "cortex"] {
                let p = dir.join(name);
                if p.is_file() && p.canonicalize().ok() != me {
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

/// Le compte d'une séance de Claude Code. Cortex lance `claude -p` (stream-json) : dans ce mode, une clé
/// d'ANTHROPIC_API_KEY passe devant la connexion à un compte Claude (en interactif, Claude Code demande laquelle
/// prendre). Connecté à un abonnement (`claude`, puis /login : ~/.claude/.credentials.json), la séance prend
/// l'abonnement, et la clé est mise de côté ; `CORTEX_CLAUDE_AUTH=apikey` garde la clé.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ClaudeAccount {
    Subscription { key_set_aside: bool },
    ApiKey,
    /// ni connexion ni clé trouvées (sous macOS, la connexion est dans le trousseau : on ne la voit pas)
    Unknown,
}

impl ClaudeAccount {
    /// Ce qu'en dit « Nouvelle séance ».
    pub fn text(self) -> &'static str {
        match self {
            ClaudeAccount::Subscription { key_set_aside: false } => "Sur votre abonnement Claude (la connexion de claude).",
            ClaudeAccount::Subscription { key_set_aside: true } => {
                "Sur votre abonnement Claude (la connexion de claude) ; la clé d'ANTHROPIC_API_KEY est mise de côté."
            }
            ClaudeAccount::ApiKey => "Sur la clé d'API d'ANTHROPIC_API_KEY (facturée à l'usage) : claude n'est connecté à aucun abonnement.",
            ClaudeAccount::Unknown => "Pas de connexion trouvée : dans un terminal, claude, puis /login.",
        }
    }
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
    /// ce que son rôle a le droit de faire (None : ce que l'utilisateur accorde)
    pub envelope: Option<crate::Envelope>,
    /// en plus de `cortex mcp --agent <id>` (`--role`, `--task`, `--pipe`)
    pub mcp_args: Vec<String>,
    /// d'autres serveurs (`cortex office`)
    pub servers: Vec<McpServer>,
}

/// Le lancement de l'agent.
pub fn spec(plan: &Plan, sys: &System) -> Result<Spec, String> {
    let a = plan.agent;
    let mut s = Spec::new(a.engine, sys.program(a.id), &plan.cwd);
    if a.engine == Engine::OpenAi {
        openai(&mut s, plan, sys)?;
    } else if a.id == "vibe" {
        // (Vibe : un alias de son config.toml, pour cette séance seulement)
        if let Some(m) = &plan.model {
            s.env.push(("VIBE_ACTIVE_MODEL".into(), m.clone()));
        }
        vibe_key(&mut s, plan, sys);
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
        // (dans une équipe, un autre nom : sous Korin, /bin/claude ajoute de lui-même son serveur « cortex »)
        name: if plan.mcp_args.is_empty() { "cortex" } else { TEAM_SERVER }.into(),
        command: plan.cortex.clone(),
        args: [vec!["mcp".into(), "--agent".into(), a.id.into()], plan.mcp_args.clone()].concat(),
        env: vec![("CORTEX_SESSION".into(), plan.session.clone())],
    };
    match a.engine {
        Engine::ClaudeCode => {
            if let ClaudeAccount::Subscription { key_set_aside: true } = sys.claude_account() {
                s.env_remove.push("ANTHROPIC_API_KEY".into());
            }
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
                if !(sys.korin && plan.mcp_args.is_empty() && sys.sys("/etc/cortex/mcp.json").is_file()) {
                    s.mcp.push(cortex_mcp);
                }
                if plan.envelope.is_none() {
                    let allowed: Vec<String> = MEMORY_TOOLS.iter().chain(&TASK_TOOLS).map(|t| format!("mcp__cortex__{t}")).collect();
                    s.args.extend(["--allowedTools".into(), allowed.join(",")]);
                }
            }
        }
        Engine::OpenAi => {
            // (Cortex tient la conversation : son identifiant est celui de la séance)
            s.session_id = Some(plan.session.clone());
            s.resume = plan.resume.clone();
            s.history = Some(plan.brief_file.with_file_name(format!("{}.chat.json", plan.session)));
            if brief.is_some() {
                s.system_prompt_file = Some(plan.brief_file.clone());
            }
            if plan.memory_tools {
                s.mcp.push(cortex_mcp);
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
    s.mcp.extend(plan.servers.iter().cloned());
    if let Some(e) = &plan.envelope {
        if (e.unattended || e.closed) && !crate::envelope::proven(a.engine) {
            return Err(format!("{} : on ne sait pas limiter ce moteur à coup sûr ; prenez Claude Code pour ce rôle", a.label));
        }
        e.apply(&mut s);
    }
    Ok(s)
}

/// Vibe sous Korin avec un coffre à secrets (crate::vault) : la clé du fournisseur du modèle. Dans le `.env` de
/// Vibe, vibe-acp la lit lui-même et Cortex en garde une copie dans son coffre (l'app Vibe l'en retirera pour la
/// ranger dans le sien, que Cortex ne lit pas) ; sinon Cortex passe la sienne dans l'environnement de vibe-acp.
fn vibe_key(s: &mut Spec, plan: &Plan, sys: &System) {
    let Some(vault) = crate::vault::Vault::of(sys) else { return };
    let home = crate::vibe::home(sys);
    let cfg = crate::vibe::read(&home);
    let Some(var) = cfg.provider(plan.model.as_deref()).map(|p| p.key_env.clone()).filter(|v| !v.is_empty()) else { return };
    if sys.var(&var).is_some() {
        return;
    }
    match crate::vibe::env_key(&home, &var) {
        Some(k) => {
            if vault.get(&var).as_deref() != Some(k.as_str()) {
                let _ = vault.set(&var, &k);
            }
        }
        None => {
            if let Some(k) = vault.get(&var) {
                s.env.push((var, k));
            }
        }
    }
}

/// L'agent intégré : le point d'accès du modèle choisi (son alias ; sinon celui des séances), sa clé.
fn openai(s: &mut Spec, plan: &Plan, sys: &System) -> Result<(), String> {
    let home = sys.endpoints_home();
    let cfg = crate::vibe::read(&home);
    let m = cfg.model(plan.model.as_deref()).or_else(|| cfg.models.first()).ok_or("aucun point d'accès : ajoutez-en un (adresse, clé, modèle) dans « Nouvelle séance »")?;
    let p = cfg.providers.iter().find(|p| p.name == m.provider).ok_or_else(|| format!("le fournisseur {} du modèle {} n'est pas déclaré", m.provider, m.alias))?;
    s.program = p.api_base.clone();
    s.model = Some(m.name.clone());
    if let Some(k) = crate::vibe::key(&home, &p.key_env) {
        s.env.push((crate::spec::OPENAI_KEY.into(), k));
    }
    Ok(())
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
            envelope: None,
            mcp_args: vec![],
            servers: vec![],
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
    fn claude_account() {
        let d = scratch("acct");
        let mut sys = System { korin: false, root: d.clone(), home: d.clone(), vars: HashMap::new() };
        assert_eq!(sys.claude_account(), ClaudeAccount::Unknown);
        sys.vars.insert("ANTHROPIC_API_KEY".into(), "sk-essai-factice".into());
        assert_eq!(sys.claude_account(), ClaudeAccount::ApiKey);
        assert!(spec(&plan("claude-code", &d), &sys).unwrap().env_remove.is_empty());
        // connecté à un abonnement (claude, puis /login) : la clé de l'environnement est mise de côté
        std::fs::create_dir_all(d.join(".claude")).unwrap();
        std::fs::write(d.join(".claude/.credentials.json"), "{}").unwrap();
        assert_eq!(sys.claude_account(), ClaudeAccount::Subscription { key_set_aside: true });
        assert!(spec(&plan("claude-code", &d), &sys).unwrap().env_remove.contains(&"ANTHROPIC_API_KEY".to_string()));
        sys.vars.insert("CORTEX_CLAUDE_AUTH".into(), "apikey".into());
        assert_eq!(sys.claude_account(), ClaudeAccount::ApiKey);
        sys.vars.clear();
        assert_eq!(sys.claude_account(), ClaudeAccount::Subscription { key_set_aside: false });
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

    #[cfg(unix)]
    #[test]
    fn vibe_key_from_the_vault() {
        let d = scratch("vault");
        crate::vault::fake(&d);
        let sys = System { korin: true, root: d.clone(), home: PathBuf::from("/home"), vars: HashMap::new() };
        let vault = crate::vault::Vault::of(&sys).unwrap();
        let vh = d.join("home/.local/vibe");
        // la clé de Mistral dans le .env de Vibe : vibe-acp la lit, Cortex en garde une copie
        std::fs::create_dir_all(&vh).unwrap();
        std::fs::write(vh.join(".env"), "MISTRAL_API_KEY='m-cle'\n").unwrap();
        let s = spec(&plan("vibe", &d), &sys).unwrap();
        assert!(env(&s, "MISTRAL_API_KEY").is_none());
        assert_eq!(vault.get("MISTRAL_API_KEY").as_deref(), Some("m-cle"));
        // l'app Vibe l'a emportée dans son coffre : Cortex donne la sienne
        std::fs::write(vh.join(".env"), "").unwrap();
        let s = spec(&plan("vibe", &d), &sys).unwrap();
        assert_eq!(env(&s, "MISTRAL_API_KEY"), Some("m-cle"));
        // un modèle d'un autre fournisseur : sa clé à lui
        crate::vibe::add_endpoint(&vh, "example", "https://api.example.com/v1", "", "m1").unwrap();
        vault.set("EXAMPLE_API_KEY", "e-cle").unwrap();
        let s = spec(&Plan { model: Some("m1".into()), ..plan("vibe", &d) }, &sys).unwrap();
        assert_eq!((env(&s, "EXAMPLE_API_KEY"), env(&s, "MISTRAL_API_KEY")), (Some("e-cle"), None));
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
