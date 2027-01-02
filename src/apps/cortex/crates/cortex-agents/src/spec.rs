//! Ce qu'on lance.

use std::path::PathBuf;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Engine {
    /// `claude` en stream-json
    ClaudeCode,
    /// un agent ACP (JSON-RPC 2.0 sur stdio)
    Acp,
    /// l'agent intégré : un point d'accès compatible OpenAI (`program` : son adresse ; pas de process)
    OpenAi,
}

/// L'agent intégré : la variable de [`Spec::env`] qui porte la clé du point d'accès (jamais donnée aux commandes
/// qu'il lance).
pub const OPENAI_KEY: &str = "CORTEX_OPENAI_KEY";

/// Un serveur MCP que l'agent lance sur stdio.
#[derive(Clone, Debug, PartialEq)]
pub struct McpServer {
    pub name: String,
    pub command: String,
    pub args: Vec<String>,
    pub env: Vec<(String, String)>,
}

/// Comment lancer l'agent d'une séance.
#[derive(Clone, Debug)]
pub struct Spec {
    pub engine: Engine,
    pub program: String,
    /// avant ceux du moteur
    pub args: Vec<String>,
    pub cwd: PathBuf,
    pub env: Vec<(String, String)>,
    pub env_remove: Vec<String>,
    /// une séance nouvelle : son identifiant (Claude Code : `--session-id` ; ACP : l'agent choisit)
    pub session_id: Option<String>,
    /// une séance à reprendre (Claude Code : `--resume` ; ACP : `session/load`)
    pub resume: Option<String>,
    pub model: Option<String>,
    /// Claude Code : un fichier ajouté aux consignes (`--append-system-prompt-file` : le briefing)
    pub system_prompt_file: Option<PathBuf>,
    pub mcp: Vec<McpServer>,
    /// mis devant le premier message (le briefing pour un agent ACP qui n'a pas d'autre moyen de le recevoir)
    pub first_prompt_prefix: Option<String>,
    /// le nom du client (ACP `clientInfo`)
    pub client: String,
    /// l'agent intégré : où garder la conversation (la reprise)
    pub history: Option<PathBuf>,
    /// ce que l'agent a le droit de faire (envelope.rs) ; None : ce que l'utilisateur accorde
    pub envelope: Option<crate::Envelope>,
}

impl Spec {
    pub fn new(engine: Engine, program: impl Into<String>, cwd: impl Into<PathBuf>) -> Spec {
        Spec {
            engine,
            program: program.into(),
            args: Vec::new(),
            cwd: cwd.into(),
            env: Vec::new(),
            env_remove: Vec::new(),
            session_id: None,
            resume: None,
            model: None,
            system_prompt_file: None,
            mcp: Vec::new(),
            first_prompt_prefix: None,
            client: "cortex".into(),
            history: None,
            envelope: None,
        }
    }
}
