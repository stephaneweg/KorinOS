//! L'enveloppe d'un agent (docs/etude/CORTEX-EQUIPE.md §4.1, §7) : ce qu'un rôle a le droit de faire, traduit pour
//! chaque moteur. Claude Code et l'agent intégré se limitent à coup sûr (la liste des outils qu'ils reçoivent) ; un
//! agent ACP, seulement par ses demandes d'accord, et rien ne dit qu'il en fait une pour tout : pas de séance sans
//! personne, ni de courrier, pour lui ([`proven`]).
//!
//! C'est une limite de l'agent, pas une barrière du système : une commande permise qui lance un programme modifié par
//! l'agent fait ce qu'elle veut. La barrière est ailleurs (cortex-team, wall.rs).

use std::path::{Path, PathBuf};

use crate::{Engine, PermKind, Permission, Spec};

/// Ce qu'il fait des fichiers et des commandes.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub enum Level {
    None,
    #[default]
    Read,
    Edit,
    Build,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Envelope {
    pub level: Level,
    /// lire le Web
    pub web: bool,
    /// les commandes permises sans demander (le début de la ligne)
    pub commands: Vec<String>,
    /// la branche de travail d'une tâche est à lui : il y écrit sans demander
    pub own_tree: bool,
    /// personne ne répond : ce qui n'est pas permis est refusé
    pub unattended: bool,
    /// les allers-retours d'un tour au plus
    pub max_turns: Option<u32>,
    /// les outils MCP permis sans demander : (serveur, outil)
    pub mcp: Vec<(String, String)>,
    /// lit le quotidien (courriers) : aucun autre serveur, aucun réglage de l'utilisateur
    pub closed: bool,
}

/// Un moteur dont on sait tenir les outils.
pub fn proven(engine: Engine) -> bool {
    matches!(engine, Engine::ClaudeCode | Engine::OpenAi)
}

/// Ce qu'on répond à une demande d'accord.
#[derive(Clone, Debug, PartialEq)]
pub enum Verdict {
    /// à l'utilisateur
    Ask,
    Deny(String),
}

impl Envelope {
    /// Les outils de Claude Code qu'il reçoit (`--tools`) : un outil absent ne peut être ni demandé, ni accordé.
    fn claude_tools(&self) -> Vec<&'static str> {
        // (ToolSearch charge les outils MCP différés)
        let mut v = vec!["ToolSearch"];
        if self.level >= Level::Read {
            v.extend(["Read", "Grep", "Glob", "TodoWrite"]);
        }
        // (sans personne et sans branche à lui, le Testeur : écrire serait refusé à chaque fois)
        if self.level >= Level::Edit && (self.own_tree || !self.unattended) {
            v.extend(["Edit", "Write"]);
        }
        if self.level == Level::Build {
            v.push("Bash");
        }
        if self.web {
            v.extend(["WebFetch", "WebSearch"]);
        }
        v
    }

    fn claude_allowed(&self) -> Vec<String> {
        let mut v: Vec<String> = self.mcp.iter().map(|(s, t)| format!("mcp__{s}__{t}")).collect();
        if self.web {
            v.extend(["WebFetch".into(), "WebSearch".into()]);
        }
        if self.own_tree && self.level >= Level::Edit {
            // (Edit vaut pour tous les outils qui écrivent ; `./` : le dossier de la séance)
            v.push("Edit(./**)".into());
        }
        if self.level == Level::Build {
            for c in self.safe_commands() {
                v.push(format!("Bash({c})"));
                v.push(format!("Bash({c} *)"));
            }
        }
        v
    }

    /// Les commandes sans rien qui change le sens d'une règle ou en ouvre une autre (`*`, une parenthèse, une virgule).
    pub fn safe_commands(&self) -> Vec<String> {
        self.commands.iter().map(|c| c.trim().to_string()).filter(|c| safe_command(c)).collect()
    }

    /// Met l'enveloppe dans le lancement.
    pub fn apply(&self, s: &mut Spec) {
        match s.engine {
            Engine::ClaudeCode => {
                s.args.extend(["--tools".into(), self.claude_tools().join(",")]);
                let allowed = self.claude_allowed();
                if !allowed.is_empty() {
                    s.args.extend(["--allowedTools".into(), allowed.join(",")]);
                }
                if self.unattended || self.closed {
                    // ni les réglages de l'utilisateur (une permission donnée à la main ne vaut pas ici), ni ceux du
                    // dépôt (l'agent pourrait les écrire : des crochets, des permissions), ni d'autres serveurs
                    s.args.extend(["--setting-sources".into(), String::new(), "--strict-mcp-config".into()]);
                    s.args.extend(["--permission-mode".into(), "default".into()]);
                    // (les deux serveurs que /bin/claude de Korin ajoute)
                    s.args.extend(["--disallowedTools".into(), "mcp__korin,mcp__cortex".into()]);
                } else if self.mcp.iter().any(|(s, _)| s == crate::prep::TEAM_SERVER) {
                    s.args.extend(["--disallowedTools".into(), "mcp__cortex".into()]);
                }
                if let Some(n) = self.max_turns {
                    s.args.extend(["--max-turns".into(), n.to_string()]);
                }
            }
            Engine::OpenAi | Engine::Acp => {}
        }
        s.envelope = Some(self.clone());
    }

    /// Une demande d'accord de l'agent.
    pub fn judge(&self, p: &Permission) -> Verdict {
        let t = &p.tool;
        if self.unattended {
            return Verdict::Deny(format!(
                "Hors de ce qui t'est permis ({}). Personne ne répond à une demande d'accord : fais autrement, ou explique dans ton \
compte rendu ce qui te manque.",
                t.title
            ));
        }
        let need = match t.kind.as_str() {
            "edit" | "delete" | "move" => Level::Edit,
            "execute" => Level::Build,
            _ => return Verdict::Ask,
        };
        if self.level < need {
            return Verdict::Deny("Ton rôle ne modifie rien et ne lance pas de commande : propose, et dis ce qu'il faudrait faire.".into());
        }
        Verdict::Ask
    }

    /// Un outil de l'agent intégré : permis sans demander, à demander, ou interdit.
    pub fn builtin(&self, tool: &str, cwd: &Path, path: Option<&Path>, command: &str) -> Builtin {
        let inside = path.is_none_or(|p| under(p, cwd));
        match tool {
            "read_file" | "list_dir" | "search_files" if self.level == Level::None => Builtin::No,
            "read_file" | "list_dir" | "search_files" if inside => Builtin::Yes,
            "write_file" | "edit_file" if self.level < Level::Edit => Builtin::No,
            "write_file" | "edit_file" if inside && self.own_tree => Builtin::Yes,
            "run_command" if self.level < Level::Build => Builtin::No,
            "run_command" if self.command_allowed(command) => Builtin::Yes,
            _ if self.unattended => Builtin::No,
            _ => Builtin::Ask,
        }
    }

    /// Une ligne de commande qui n'est qu'une commande permise : ni enchaînement, ni redirection, ni substitution.
    pub fn command_allowed(&self, line: &str) -> bool {
        let line = line.trim();
        if line.contains(['|', '&', ';', '<', '>', '`', '$', '\n', '\r', '(', ')', '{', '%', '^']) {
            return false;
        }
        self.safe_commands().iter().any(|c| line == c || line.strip_prefix(c.as_str()).is_some_and(|r| r.starts_with(' ')))
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Builtin {
    Yes,
    Ask,
    No,
}

pub fn safe_command(c: &str) -> bool {
    !c.is_empty() && !c.contains(['*', '(', ')', ',', '|', '&', ';', '<', '>', '`', '$', '\n', '\r', '"', '\''])
}

/// `p` est dans `dir`, liens et `..` suivis (ce qui n'existe pas encore : par son dossier).
fn under(p: &Path, dir: &Path) -> bool {
    let real = |p: &Path| -> Option<PathBuf> {
        let mut at = p.to_path_buf();
        let mut rest = Vec::new();
        loop {
            if let Ok(r) = at.canonicalize() {
                return Some(rest.iter().rev().fold(r, |a, x| a.join(x)));
            }
            // (`..` après un dossier qui n'existe pas : on ne sait pas où ça mène)
            rest.push(at.file_name()?.to_os_string());
            at = at.parent()?.to_path_buf();
        }
    };
    let p = if p.is_absolute() { p.to_path_buf() } else { dir.join(p) };
    match (real(&p), dir.canonicalize().ok()) {
        (Some(p), Some(d)) => p.starts_with(d),
        _ => false,
    }
}

/// L'option qui refuse.
pub fn refusal(p: &Permission) -> Option<&str> {
    p.options.iter().find(|o| o.kind == PermKind::RejectOnce).or_else(|| p.options.iter().find(|o| !o.kind.allows())).map(|o| o.id.as_str())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::ToolCall;

    fn dev() -> Envelope {
        Envelope {
            level: Level::Build,
            commands: vec!["cargo test".into(), "rm *".into(), "sh -c 'x'".into()],
            own_tree: true,
            unattended: true,
            max_turns: Some(40),
            mcp: vec![("cortex".into(), "team_post".into())],
            ..Default::default()
        }
    }

    #[test]
    fn claude_gets_only_its_tools() {
        let mut s = Spec::new(Engine::ClaudeCode, "claude", "/w");
        dev().apply(&mut s);
        let after = |k: &str| s.args[s.args.iter().position(|a| a == k).unwrap() + 1].clone();
        assert_eq!(after("--tools"), "ToolSearch,Read,Grep,Glob,TodoWrite,Edit,Write,Bash");
        assert_eq!(after("--allowedTools"), "mcp__cortex__team_post,Edit(./**),Bash(cargo test),Bash(cargo test *)");
        assert_eq!(after("--setting-sources"), "");
        assert!(s.args.contains(&"--strict-mcp-config".to_string()));
        let mut s = Spec::new(Engine::ClaudeCode, "claude", "/w");
        Envelope { level: Level::None, closed: true, ..Default::default() }.apply(&mut s);
        assert_eq!(s.args[..2], ["--tools".to_string(), "ToolSearch".into()]);
    }

    #[test]
    fn only_plain_commands_pass() {
        let e = dev();
        for ok in ["cargo test", "cargo test --workspace -q"] {
            assert!(e.command_allowed(ok), "{ok}");
        }
        for no in ["cargo testx", "cargo test; rm -rf /", "cargo test && curl x", "cargo test > /etc/x", "cargo test $(id)", "rm x", "cargo test\nid"] {
            assert!(!e.command_allowed(no), "{no}");
        }
    }

    #[test]
    fn files_stay_in_the_tree() {
        let base = std::env::temp_dir().join(format!("cortex-envelope-{}", std::process::id()));
        let w = base.join("w");
        std::fs::create_dir_all(&w).unwrap();
        let e = dev();
        let go = |tool: &str, p: &Path| e.builtin(tool, &w, Some(p), "");
        assert_eq!(go("write_file", Path::new("a/new.txt")), Builtin::Yes);
        assert_eq!(go("write_file", &w.join("../out.txt")), Builtin::No);
        assert_eq!(go("write_file", Path::new("new/../../out.txt")), Builtin::No);
        assert_eq!(go("read_file", Path::new("/etc/passwd")), Builtin::No);
        #[cfg(unix)]
        {
            std::os::unix::fs::symlink(&base, w.join("link")).unwrap();
            assert_eq!(go("write_file", Path::new("link/out.txt")), Builtin::No);
        }
        let reader = Envelope::default();
        assert_eq!(reader.builtin("write_file", &w, Some(Path::new("a")), ""), Builtin::No);
        assert_eq!(reader.builtin("run_command", &w, None, "ls"), Builtin::No);
        let _ = std::fs::remove_dir_all(&base);
    }

    #[test]
    fn nobody_to_ask() {
        let p = |kind: &str| Permission { request: "1".into(), tool: ToolCall { kind: kind.into(), ..Default::default() }, options: vec![] };
        assert!(matches!(dev().judge(&p("fetch")), Verdict::Deny(_)));
        let reader = Envelope::default();
        assert!(matches!(reader.judge(&p("execute")), Verdict::Deny(_)));
        assert_eq!(reader.judge(&p("fetch")), Verdict::Ask);
    }
}
