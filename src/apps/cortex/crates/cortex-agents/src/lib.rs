//! Les agents d'une séance de Cortex (docs/etude/SECOND-CERVEAU.md §9, étape 7) : un agent est un process fils à qui
//! l'on parle sur stdin et stdout, par l'un des deux moteurs :
//!   - Claude Code, en stream-json (`claude --output-format stream-json --input-format stream-json ...`) ;
//!   - un agent ACP (JSON-RPC 2.0, une ligne par message : vibe-acp, claude-acp, mai-acp...).
//!
//! et, sans process, l'agent intégré ([`Engine::OpenAi`], étape 9) : Cortex parle lui-même à un point d'accès
//! compatible OpenAI et fait les outils (pas sous Korin, qui a Vibe).
//!
//! Tous rendent les mêmes [`Event`] ; l'interface ne sait pas lequel tourne. Des threads et `std::process`, pas
//! de runtime asynchrone : la caisse se construit pour Korin, Linux et Windows.
//!
//! [`prep`] prépare ce que l'agent reçoit selon la plateforme (sous Korin, le dossier du compte et les variables que
//! libacp posait : acp_home, src/lib/acp/home.c).

mod acp;
mod claude;
pub mod envelope;
pub mod event;
#[cfg(not(target_os = "korin"))]
mod mcp;
#[cfg(not(target_os = "korin"))]
pub mod openai;
pub mod prep;
mod proc;
pub mod spec;
pub mod vault;
pub mod vibe;

pub use envelope::{Envelope, Level};
pub use event::{Attachment, Diff, Event, PermKind, PermOption, Permission, ToolCall, ToolStatus, Usage};
pub use spec::{Engine, McpServer, Spec};

use std::sync::mpsc::Receiver;
use std::sync::Arc;

/// Un identifiant de séance (la forme d'un UUID v4 : `--session-id` de Claude Code l'exige).
pub fn new_id() -> String {
    use std::hash::{BuildHasher, Hasher};
    let mut bytes = [0u8; 16];
    for (i, chunk) in bytes.chunks_mut(8).enumerate() {
        let mut h = std::collections::hash_map::RandomState::new().build_hasher();
        h.write_u128(std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0));
        h.write_usize(i);
        h.write_u32(std::process::id());
        chunk.copy_from_slice(&h.finish().to_le_bytes());
    }
    bytes[6] = (bytes[6] & 0x0f) | 0x40;
    bytes[8] = (bytes[8] & 0x3f) | 0x80;
    let hex: String = bytes.iter().map(|b| format!("{b:02x}")).collect();
    format!("{}-{}-{}-{}-{}", &hex[0..8], &hex[8..12], &hex[12..16], &hex[16..20], &hex[20..32])
}

/// Ce qui réveille l'interface quand un événement arrive (egui : `request_repaint`).
pub type Waker = Arc<dyn Fn() + Send + Sync>;

/// Un agent lancé.
pub struct Agent {
    inner: Inner,
    rx: Receiver<Event>,
}

enum Inner {
    Claude(claude::Claude),
    Acp(acp::Acp),
    #[cfg(not(target_os = "korin"))]
    OpenAi(openai::OpenAi),
}

impl Agent {
    /// Lance l'agent. L'échec du lancement (programme absent...) est une erreur ici ; ce qui échoue ensuite arrive
    /// en événements ([`Event::Error`], [`Event::Exited`]).
    pub fn spawn(spec: Spec, waker: Option<Waker>) -> Result<Agent, String> {
        let (tx, rx) = std::sync::mpsc::channel();
        let sink = proc::Sink::new(tx, waker);
        let inner = match spec.engine {
            Engine::ClaudeCode => Inner::Claude(claude::Claude::spawn(&spec, sink)?),
            Engine::Acp => Inner::Acp(acp::Acp::spawn(&spec, sink)?),
            #[cfg(not(target_os = "korin"))]
            Engine::OpenAi => Inner::OpenAi(openai::OpenAi::spawn(&spec, sink)?),
            #[cfg(target_os = "korin")]
            Engine::OpenAi => return Err("l'agent intégré n'est pas dans Cortex pour Korin : prenez Vibe".into()),
        };
        Ok(Agent { inner, rx })
    }

    /// Les événements arrivés depuis le dernier appel.
    pub fn poll(&self) -> Vec<Event> {
        let mut out = Vec::new();
        while let Ok(e) = self.rx.try_recv() {
            out.push(e);
        }
        out
    }

    /// Attend un événement (les essais).
    pub fn recv_timeout(&self, d: std::time::Duration) -> Option<Event> {
        self.rx.recv_timeout(d).ok()
    }

    /// Un message de l'utilisateur, et les notes qu'il y joint (`@note`).
    pub fn send(&self, text: &str, attachments: &[Attachment]) -> Result<(), String> {
        match &self.inner {
            Inner::Claude(c) => c.send(text, attachments),
            Inner::Acp(a) => a.send(text, attachments),
            #[cfg(not(target_os = "korin"))]
            Inner::OpenAi(o) => o.send(text, attachments),
        }
    }

    /// La réponse à une demande d'accord : l'option choisie, et pour un refus ce que l'utilisateur veut dire.
    pub fn answer(&self, request: &str, option: &str, message: Option<&str>) -> Result<(), String> {
        match &self.inner {
            Inner::Claude(c) => c.answer(request, option, message),
            Inner::Acp(a) => a.answer(request, option),
            #[cfg(not(target_os = "korin"))]
            Inner::OpenAi(o) => o.answer(request, option, message),
        }
    }

    /// Arrête le tour en cours (l'agent reste là).
    pub fn interrupt(&self) -> Result<(), String> {
        match &self.inner {
            Inner::Claude(c) => c.interrupt(),
            Inner::Acp(a) => a.interrupt(),
            #[cfg(not(target_os = "korin"))]
            Inner::OpenAi(o) => o.interrupt(),
        }
    }

    /// Arrête l'agent (le process est tué ; un [`Event::Exited`] suit).
    pub fn stop(&self) {
        match &self.inner {
            Inner::Claude(c) => c.proc.kill(),
            Inner::Acp(a) => a.proc.kill(),
            #[cfg(not(target_os = "korin"))]
            Inner::OpenAi(o) => o.stop(),
        }
    }

    /// Le process tourne encore.
    pub fn running(&self) -> bool {
        match &self.inner {
            Inner::Claude(c) => c.proc.running(),
            Inner::Acp(a) => a.proc.running(),
            #[cfg(not(target_os = "korin"))]
            Inner::OpenAi(o) => o.running(),
        }
    }
}

impl Drop for Agent {
    fn drop(&mut self) {
        self.stop();
    }
}
