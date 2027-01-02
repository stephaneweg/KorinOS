//! Ce que rend un agent, quel que soit son moteur.

use serde_json::Value;

/// Un événement de l'agent.
#[derive(Clone, Debug, PartialEq)]
pub enum Event {
    /// La séance est ouverte : son identifiant (pour la reprendre), l'agent, son modèle, l'état des serveurs MCP.
    Ready { session: String, agent: String, model: Option<String>, mcp: Vec<(String, String)> },
    /// Un morceau de la réponse.
    Text(String),
    /// Un morceau de la réflexion.
    Thinking(String),
    /// Un appel d'outil, nouveau ou mis à jour (l'état entier : l'interface le remplace par son `id`).
    Tool(ToolCall),
    /// L'agent demande l'accord de l'utilisateur.
    Permission(Permission),
    /// Le tour est fini (`end_turn`, `cancelled`, `error`...).
    TurnEnd { stop: String, usage: Option<Usage> },
    /// Une erreur (le tour, le protocole) ; l'agent peut continuer.
    Error(String),
    /// Le quota de l'abonnement est atteint ; `until` : quand il revient (secondes depuis 1970), si l'agent le sait.
    Limited { until: Option<i64> },
    /// Le process s'est arrêté : son code, et la fin de ce qu'il a écrit sur stderr.
    Exited { code: Option<i32>, tail: String },
}

/// Un appel d'outil.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct ToolCall {
    pub id: String,
    /// le nom de l'outil (`Bash`, `mcp__cortex__memory_search` ; en ACP, le titre quand l'agent ne le donne pas)
    pub name: String,
    pub title: String,
    /// read, edit, execute, search, fetch, other...
    pub kind: String,
    pub status: ToolStatus,
    pub input: Value,
    pub output: String,
    pub diff: Option<Diff>,
}

impl ToolCall {
    /// L'outil de la mémoire que c'est (`memory_search`, `memory_read`, `memory_propose`...), d'après son nom ou son
    /// titre : `mcp__cortex__memory_read` (Claude Code), `cortex_memory_read` (Vibe), `cortex : memory_read`
    /// (claude-acp).
    pub fn memory_tool(&self) -> Option<&'static str> {
        const TOOLS: [&str; 6] =
            ["memory_search", "memory_read", "memory_snippet", "memory_links", "memory_tags", "memory_propose"];
        let hay = format!("{} {}", self.name, self.title);
        if !hay.contains("cortex") && !hay.contains("mcp__team__") {
            return None;
        }
        TOOLS.into_iter().find(|t| hay.contains(t))
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum ToolStatus {
    #[default]
    Pending,
    Running,
    Done,
    Failed,
}

impl ToolStatus {
    pub fn from_acp(s: &str) -> ToolStatus {
        match s {
            "in_progress" => ToolStatus::Running,
            "completed" => ToolStatus::Done,
            "failed" => ToolStatus::Failed,
            _ => ToolStatus::Pending,
        }
    }
}

/// Un changement de fichier.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Diff {
    pub path: String,
    pub old: String,
    pub new: String,
}

/// Une demande d'accord.
#[derive(Clone, Debug, PartialEq)]
pub struct Permission {
    /// à rendre à [`crate::Agent::answer`]
    pub request: String,
    pub tool: ToolCall,
    pub options: Vec<PermOption>,
}

#[derive(Clone, Debug, PartialEq)]
pub struct PermOption {
    pub id: String,
    pub label: String,
    pub kind: PermKind,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PermKind {
    AllowOnce,
    AllowAlways,
    RejectOnce,
    RejectAlways,
}

impl PermKind {
    pub fn from_acp(s: &str) -> PermKind {
        match s {
            "allow_always" => PermKind::AllowAlways,
            "allow_once" => PermKind::AllowOnce,
            "reject_always" => PermKind::RejectAlways,
            _ => PermKind::RejectOnce,
        }
    }
    pub fn allows(self) -> bool {
        matches!(self, PermKind::AllowOnce | PermKind::AllowAlways)
    }
}

/// Ce qu'a coûté un tour.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Usage {
    pub input: u64,
    pub output: u64,
    pub cost_usd: Option<f64>,
}

/// Une note jointe à un message (`@note`) : elle va à l'agent comme une ressource (ACP) ou un bloc de texte (Claude).
#[derive(Clone, Debug, PartialEq)]
pub struct Attachment {
    /// `dossier:chemin`
    pub name: String,
    /// `cortex://dossier/chemin`
    pub uri: String,
    pub text: String,
}

impl Attachment {
    /// Le texte de la note pour un agent qui ne prend que du texte.
    pub fn as_text(&self) -> String {
        format!("<note source=\"{}\">\n{}\n</note>", self.name, self.text.trim_end())
    }
}

/// Un titre lisible pour un outil de Claude Code.
pub fn claude_title(name: &str, input: &Value) -> String {
    let s = |k: &str| input.get(k).and_then(Value::as_str).unwrap_or("");
    let first = |t: &str| t.lines().next().unwrap_or("").chars().take(160).collect::<String>();
    match name {
        "Bash" => format!("Bash : {}", first(s("command"))),
        "Read" => format!("Lecture de {}", s("file_path")),
        "Write" => format!("Écriture de {}", s("file_path")),
        "Edit" | "MultiEdit" => format!("Modification de {}", s("file_path")),
        "Glob" => format!("Glob : {}", s("pattern")),
        "Grep" => format!("Grep : {}", s("pattern")),
        "WebFetch" => format!("Web : {}", s("url")),
        "WebSearch" => format!("Recherche web : {}", s("query")),
        _ => match name.strip_prefix("mcp__") {
            Some(rest) => rest.replacen("__", " : ", 1),
            None => name.to_string(),
        },
    }
}

/// Le genre d'un outil de Claude Code (celui d'ACP).
pub fn claude_kind(name: &str) -> &'static str {
    match name {
        "Read" | "Glob" | "Grep" | "LS" => "read",
        "Write" | "Edit" | "MultiEdit" | "NotebookEdit" => "edit",
        "Bash" => "execute",
        "WebFetch" | "WebSearch" => "fetch",
        _ if name.contains("memory_search") => "search",
        _ if name.contains("memory_read") => "read",
        _ => "other",
    }
}

/// Le changement que fait un outil d'écriture de Claude Code (Edit, Write), d'après son entrée.
pub fn claude_diff(name: &str, input: &Value) -> Option<Diff> {
    let s = |k: &str| input.get(k).and_then(Value::as_str).map(str::to_string);
    match name {
        "Edit" => Some(Diff { path: s("file_path")?, old: s("old_string").unwrap_or_default(), new: s("new_string")? }),
        "Write" => Some(Diff { path: s("file_path")?, old: String::new(), new: s("content")? }),
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use serde_json::json;

    #[test]
    fn memory_tools_of_each_agent() {
        let t = |name: &str, title: &str| ToolCall { name: name.into(), title: title.into(), ..Default::default() };
        assert_eq!(t("mcp__cortex__memory_read", "").memory_tool(), Some("memory_read"));
        assert_eq!(t("cortex_memory_search", "").memory_tool(), Some("memory_search"));
        assert_eq!(t("", "cortex : memory_propose").memory_tool(), Some("memory_propose"));
        assert_eq!(t("Bash", "Bash : ls").memory_tool(), None);
        assert_eq!(t("mcp__other__memory_read", "").memory_tool(), None);
    }

    #[test]
    fn titles_kinds_diffs() {
        assert_eq!(claude_title("Bash", &json!({"command": "ls -l\npwd"})), "Bash : ls -l");
        assert_eq!(claude_title("mcp__cortex__memory_search", &json!({})), "cortex : memory_search");
        assert_eq!(claude_kind("Edit"), "edit");
        assert_eq!(claude_kind("mcp__cortex__memory_search"), "search");
        let d = claude_diff("Edit", &json!({"file_path": "/a", "old_string": "x", "new_string": "y"})).unwrap();
        assert_eq!((d.path.as_str(), d.old.as_str(), d.new.as_str()), ("/a", "x", "y"));
        assert!(claude_diff("Bash", &json!({})).is_none());
    }
}
