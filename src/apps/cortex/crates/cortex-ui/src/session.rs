//! Les séances (docs/DESIGN-CORTEX.md §5, SECOND-CERVEAU.md §9) : ce qu'on en garde (un fichier JSON par séance dans
//! `<données>/sessions/`, avec le briefing qu'a reçu l'agent), ce que les événements de l'agent y changent, les notes
//! lues et proposées pendant la séance, et la clôture (« Clore » : l'agent propose les notes à garder).
//! Sans egui : l'écran est dans views/seance.rs.

use std::path::{Path, PathBuf};
use std::sync::Arc;

use cortex_agents::prep::{self, AgentDef, Plan, System};
use cortex_agents::{Agent, Attachment, Event, Permission, ToolCall, ToolStatus};
use cortex_core::{Brief, BriefRequest, Memory, Proposal};
use serde::{Deserialize, Serialize};
use serde_json::Value;

/// Les secondes depuis 1970 (UTC, le fuseau de Korin).
pub fn now() -> i64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0)
}

/// `14:30` d'un instant (UTC).
pub fn hhmm(t: i64) -> String {
    let s = t.rem_euclid(86400);
    format!("{:02}:{:02}", s / 3600, s % 3600 / 60)
}

/// Quand : l'heure aujourd'hui, « hier », sinon la date (`2 déc.`).
pub fn when(t: i64, today: i64) -> String {
    let d = t.div_euclid(86400);
    if d == today {
        return hhmm(t);
    }
    if d == today - 1 {
        return "hier".into();
    }
    const M: [&str; 12] = ["janv.", "févr.", "mars", "avr.", "mai", "juin", "juil.", "août", "sept.", "oct.", "nov.", "déc."];
    let (_, m, day) = cortex_core::date::civil_from_days(d);
    format!("{day} {}", M[(m - 1) as usize])
}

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

/// Une partie du briefing reçu.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct Part {
    pub name: String,
    pub words: usize,
    pub notes: Vec<(String, String)>,
    /// son texte, tel que l'agent l'a reçu (les séances d'avant n'en ont pas)
    #[serde(default)]
    pub text: String,
}

/// Une note lue par l'agent pendant la séance.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct Read {
    pub note: String,
    pub title: String,
    pub at: i64,
}

/// Une note proposée par l'agent.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct Proposed {
    /// `dossier:chemin` (dans « À relire »)
    pub note: String,
    pub title: String,
    pub excerpt: String,
    pub tags: Vec<String>,
    pub accepted: bool,
}

/// Ce qu'on garde d'une séance.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Meta {
    pub id: String,
    pub title: String,
    /// `claude-code`, `vibe`, `claude-acp`
    pub agent: String,
    pub cwd: String,
    /// le résumé du projet (`dossier:chemin`) et son titre
    pub project: Option<String>,
    pub project_title: Option<String>,
    pub created: i64,
    pub updated: i64,
    /// l'identifiant de la séance chez l'agent (pour la reprendre)
    pub agent_session: Option<String>,
    /// l'agent tel qu'il se nomme, son modèle
    pub agent_name: String,
    pub model: Option<String>,
    /// le modèle demandé au lancement (Vibe : un alias de son config.toml), redonné à la reprise
    pub chosen_model: Option<String>,
    pub memory_tools: bool,
    pub propose_at_end: bool,
    pub brief_words: usize,
    pub brief_budget: usize,
    pub brief_parts: Vec<Part>,
    pub brief_cut: Vec<String>,
    pub read: Vec<Read>,
    pub proposed: Vec<Proposed>,
    pub closed: bool,
}

/// Un élément du fil.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "k", rename_all = "snake_case")]
pub enum Item {
    User { text: String, notes: Vec<String> },
    Agent { text: String },
    Thinking { text: String },
    Tool(Box<Tool>),
    /// une demande d'accord, et la réponse
    Asked { title: String, answer: String },
    Notice { text: String, error: bool },
}

/// Un appel d'outil, gardé.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Tool {
    pub id: String,
    pub name: String,
    pub title: String,
    pub kind: String,
    /// pending, running, done, failed
    pub status: String,
    pub input: Value,
    pub output: String,
    /// (chemin, avant, après)
    pub diff: Option<(String, String, String)>,
    /// l'outil de la mémoire (`memory_read`...)
    pub memory: Option<String>,
}

impl Tool {
    pub fn from(t: &ToolCall) -> Tool {
        Tool {
            id: t.id.clone(),
            name: t.name.clone(),
            title: t.title.clone(),
            kind: t.kind.clone(),
            status: match t.status {
                ToolStatus::Pending => "pending",
                ToolStatus::Running => "running",
                ToolStatus::Done => "done",
                ToolStatus::Failed => "failed",
            }
            .into(),
            input: t.input.clone(),
            output: t.output.clone(),
            diff: t.diff.as_ref().map(|d| (d.path.clone(), d.old.clone(), d.new.clone())),
            memory: t.memory_tool().map(str::to_string),
        }
    }

    /// Ce que l'appel de la mémoire montre à côté de son nom (« thème jetons givre », la note lue).
    pub fn memory_subject(&self) -> String {
        let s = |k: &str| self.input.get(k).and_then(Value::as_str).unwrap_or("").to_string();
        match self.memory.as_deref() {
            Some("memory_search") => format!("« {} »", s("query")),
            Some("memory_read") => {
                let sec = s("section");
                if sec.is_empty() { s("note") } else { format!("{} · section {sec}", s("note")) }
            }
            Some("memory_propose") => s("title"),
            Some("memory_snippet") => s("name"),
            Some("memory_links") => s("note"),
            _ => String::new(),
        }
    }

    /// Le résultat en bref (« 3 résultats », « 22 lignes »).
    pub fn result_summary(&self) -> String {
        if self.status == "failed" {
            return "échec".into();
        }
        if self.status != "done" {
            return "en cours…".into();
        }
        if self.memory.as_deref() == Some("memory_search") {
            return match serde_json::from_str::<Vec<Value>>(&self.output) {
                Ok(v) => format!("{} résultat{}", v.len(), if v.len() > 1 { "s" } else { "" }),
                Err(_) => "aucun résultat".into(),
            };
        }
        if self.memory.as_deref() == Some("memory_propose") {
            return if self.output.starts_with("acceptée") { "acceptée".into() } else { "dans À relire".into() };
        }
        let n = self.output.lines().count();
        if n == 0 {
            String::new()
        } else {
            format!("{n} ligne{}", if n > 1 { "s" } else { "" })
        }
    }
}

/// Une séance gardée : son état et son fil.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct Stored {
    pub meta: Meta,
    pub items: Vec<Item>,
}

/// Le dossier des séances.
pub fn dir(data_dir: &Path) -> PathBuf {
    data_dir.join("sessions")
}

impl Stored {
    pub fn path(dir: &Path, id: &str) -> PathBuf {
        dir.join(format!("{id}.json"))
    }

    pub fn save(&self, dir: &Path) -> Result<(), String> {
        std::fs::create_dir_all(dir).map_err(|e| format!("{} : {e}", dir.display()))?;
        let p = Stored::path(dir, &self.meta.id);
        let tmp = p.with_extension("json.tmp");
        let s = serde_json::to_string(self).map_err(|e| e.to_string())?;
        std::fs::write(&tmp, s).map_err(|e| format!("{} : {e}", tmp.display()))?;
        std::fs::rename(&tmp, &p).map_err(|e| format!("{} : {e}", p.display()))
    }

    pub fn load(dir: &Path, id: &str) -> Result<Stored, String> {
        let p = Stored::path(dir, id);
        let s = std::fs::read_to_string(&p).map_err(|e| format!("{} : {e}", p.display()))?;
        serde_json::from_str(&s).map_err(|e| format!("{} : {e}", p.display()))
    }

    /// Les séances du dossier (leur état seul), la plus récente d'abord.
    pub fn list(dir: &Path) -> Vec<Meta> {
        #[derive(Deserialize)]
        struct OnlyMeta {
            meta: Meta,
        }
        let mut v: Vec<Meta> = std::fs::read_dir(dir)
            .into_iter()
            .flatten()
            .flatten()
            .filter(|e| e.path().extension().is_some_and(|x| x == "json"))
            .filter_map(|e| std::fs::read_to_string(e.path()).ok())
            .filter_map(|s| serde_json::from_str::<OnlyMeta>(&s).ok())
            .map(|m| m.meta)
            .collect();
        v.sort_by_key(|m| std::cmp::Reverse(m.updated));
        v
    }

    /// Ce qu'un événement de l'agent change. Rend vrai quand il vaut la peine d'écrire le fichier.
    pub fn apply(&mut self, e: &Event, at: i64) -> bool {
        self.meta.updated = at;
        match e {
            Event::Ready { session, agent, model, .. } => {
                if !session.is_empty() {
                    self.meta.agent_session = Some(session.clone());
                }
                self.meta.agent_name = agent.clone();
                if model.is_some() {
                    self.meta.model = model.clone();
                }
                true
            }
            Event::Text(t) => {
                match self.items.last_mut() {
                    Some(Item::Agent { text }) => text.push_str(t),
                    _ => self.items.push(Item::Agent { text: t.clone() }),
                }
                false
            }
            Event::Thinking(t) => {
                match self.items.last_mut() {
                    Some(Item::Thinking { text }) => text.push_str(t),
                    _ => self.items.push(Item::Thinking { text: t.clone() }),
                }
                false
            }
            Event::Tool(t) => {
                let tool = Tool::from(t);
                if tool.status == "done" {
                    self.note_memory(&tool, at);
                }
                match self.items.iter_mut().rev().find(|i| matches!(i, Item::Tool(x) if x.id == tool.id)) {
                    Some(Item::Tool(x)) => {
                        // (une mise à jour ACP ne redit pas tout)
                        let keep_input = tool.input.is_null();
                        let input = std::mem::take(&mut x.input);
                        **x = Tool { input: if keep_input { input } else { tool.input.clone() }, diff: tool.diff.clone().or(x.diff.take()), ..tool };
                    }
                    _ => self.items.push(Item::Tool(Box::new(tool))),
                }
                true
            }
            Event::Permission(_) => true,
            Event::TurnEnd { .. } => true,
            Event::Error(m) => {
                self.items.push(Item::Notice { text: m.clone(), error: true });
                true
            }
            Event::Exited { code, tail } => {
                if code.is_some_and(|c| c != 0) || code.is_none() && !tail.is_empty() {
                    let last = tail.lines().rev().find(|l| !l.trim().is_empty()).unwrap_or("");
                    let c = code.map(|c| c.to_string()).unwrap_or_else(|| "?".into());
                    self.items.push(Item::Notice { text: format!("L'agent s'est arrêté (code {c}). {last}"), error: true });
                }
                true
            }
        }
    }

    /// Les notes lues et proposées (le panneau « Ce que l'agent sait »).
    fn note_memory(&mut self, t: &Tool, at: i64) {
        match t.memory.as_deref() {
            Some("memory_read") => {
                // « # Titre (dossier:chemin, date) »
                let first = t.output.lines().next().unwrap_or("").trim_start_matches("# ");
                let (title, name) = match first.rfind(" (") {
                    Some(i) => {
                        let inside = &first[i + 2..];
                        let name = inside.split([',', ')']).next().unwrap_or("").trim().to_string();
                        (first[..i].to_string(), name)
                    }
                    None => (first.to_string(), String::new()),
                };
                let note = if name.is_empty() { t.input["note"].as_str().unwrap_or("").to_string() } else { name };
                if !note.is_empty() && !self.meta.read.iter().any(|r| r.note == note) {
                    self.meta.read.push(Read { note, title, at });
                }
            }
            Some("memory_propose") => {
                // « proposée, … : dossier:chemin » (ou « acceptée … : dossier:chemin »)
                let note = t.output.rsplit(" : ").next().unwrap_or("").trim().to_string();
                if note.contains(':') && !self.meta.proposed.iter().any(|p| p.note == note) {
                    let body = t.input["body"].as_str().unwrap_or("");
                    let tags = t.input["tags"].as_array().map(|a| a.iter().filter_map(Value::as_str).map(str::to_string).collect()).unwrap_or_default();
                    self.meta.proposed.push(Proposed {
                        note,
                        title: t.input["title"].as_str().unwrap_or("").to_string(),
                        excerpt: cortex_core::brief::one_line(body),
                        tags,
                        accepted: t.output.starts_with("acceptée"),
                    });
                }
            }
            _ => {}
        }
    }

    /// Le texte du dernier message de l'agent.
    pub fn last_agent_text(&self) -> &str {
        self.items.iter().rev().find_map(|i| if let Item::Agent { text } = i { Some(text.as_str()) } else { None }).unwrap_or("")
    }
}

/// Le dernier message de la séance, que « Clore » envoie.
pub const CLOSE_PROMPT: &str = "La séance se termine. Propose les notes de ce que tu as appris ou décidé de durable pendant \
cette séance (un choix de l'utilisateur et son pourquoi, un piège, l'état daté d'un chantier, une procédure qui a marché) : \
au plus 5, une idée par note, un titre parlant, la phrase qui suffit au début du texte. Ce que tu as déjà proposé par \
memory_propose n'est pas à redire. N'appelle aucun outil. Réponds seulement par un bloc ```json``` : une liste d'objets \
{\"title\": …, \"type\": \"note\" | \"decision\" | \"procedure\", \"body\": \"le texte en Markdown\", \"domains\": […], \
\"projects\": […], \"tags\": […], \"sure\": true ou false (false si tu doutes que ça vaille d'être gardé)}. Une liste vide \
si rien ne le vaut.";

/// Une note que l'agent propose à la clôture.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Candidate {
    pub title: String,
    pub kind: String,
    pub body: String,
    pub domains: Vec<String>,
    pub projects: Vec<String>,
    pub tags: Vec<String>,
    pub sure: bool,
    /// cochée : elle ira dans « À relire »
    pub checked: bool,
}

impl Candidate {
    /// « Décision · Projets › Cortex · #egui #theme. La première phrase… »
    pub fn line(&self) -> String {
        let kind = match self.kind.as_str() {
            "decision" => "Décision",
            "procedure" => "Procédure",
            _ => "Note",
        };
        let mut parts = vec![kind.to_string()];
        for p in &self.projects {
            parts.push(format!("Projets › {p}"));
        }
        for d in &self.domains {
            parts.push(format!("Domaines › {d}"));
        }
        let tags: Vec<String> = self.tags.iter().map(|t| format!("#{t}")).collect();
        if !tags.is_empty() {
            parts.push(tags.join(" "));
        }
        let mut s = parts.join(" · ");
        let first = cortex_core::brief::one_line(&self.body);
        if !first.is_empty() {
            s.push_str(". ");
            s.push_str(&first);
        }
        if !self.sure {
            s.push_str(" Proposé avec doute.");
        }
        s
    }

    pub fn proposal(&self, session: &str) -> Proposal {
        Proposal {
            title: self.title.clone(),
            body: self.body.clone(),
            kind: Some(self.kind.clone()).filter(|k| !k.is_empty()),
            domains: self.domains.clone(),
            projects: self.projects.clone(),
            tags: self.tags.clone(),
            lang: None,
            replaces: None,
            session: Some(session.to_string()),
        }
    }
}

/// Les notes de la réponse à [`CLOSE_PROMPT`] : le bloc JSON (ou la première liste du texte).
pub fn candidates(text: &str) -> Result<Vec<Candidate>, String> {
    let block = match text.find("```json") {
        Some(i) => {
            let rest = &text[i + 7..];
            &rest[..rest.find("```").unwrap_or(rest.len())]
        }
        None => match (text.find('['), text.rfind(']')) {
            (Some(a), Some(b)) if b > a => &text[a..=b],
            _ => return Err("pas de liste de notes dans la réponse".into()),
        },
    };
    let v: Vec<Value> = serde_json::from_str(block.trim()).map_err(|e| format!("la liste de notes ne se lit pas : {e}"))?;
    let strs = |x: &Value| -> Vec<String> {
        match x {
            Value::Array(a) => a.iter().filter_map(Value::as_str).map(str::to_string).collect(),
            Value::String(s) if !s.is_empty() => vec![s.clone()],
            _ => Vec::new(),
        }
    };
    Ok(v.iter()
        .filter(|o| o["title"].as_str().is_some_and(|t| !t.trim().is_empty()))
        .map(|o| {
            let sure = o["sure"].as_bool().unwrap_or(true);
            Candidate {
                title: o["title"].as_str().unwrap_or("").trim().to_string(),
                kind: o["type"].as_str().unwrap_or("note").to_string(),
                body: o["body"].as_str().unwrap_or("").to_string(),
                domains: strs(&o["domains"]),
                projects: strs(&o["projects"]),
                tags: strs(&o["tags"]),
                sure,
                checked: sure,
            }
        })
        .collect())
}

/// Où l'on en est.
#[derive(Clone, Debug, PartialEq)]
pub enum Phase {
    /// l'agent démarre (ou attend son premier message)
    Idle,
    /// un tour est en cours
    Working,
    /// l'agent attend l'accord de l'utilisateur
    Asking(Box<Permission>),
    /// « Clore » : l'agent rédige ses propositions
    Closing,
    /// les propositions à cocher
    Proposals(Vec<Candidate>),
    /// l'agent est arrêté (la séance peut reprendre)
    Stopped,
}

/// Une séance ouverte : ce qu'on garde, l'agent s'il tourne, où l'on en est.
pub struct Live {
    pub s: Stored,
    agent: Option<Agent>,
    pub phase: Phase,
    dir: PathBuf,
    /// les messages tapés pendant un tour (envoyés à la fin)
    pub queue: Vec<(String, Vec<Attachment>)>,
    /// la clôture a échoué : ce qu'on en dit
    pub close_error: Option<String>,
    /// depuis quand elle est dans son état (le tour commencé, l'accord demandé), pour l'Accueil
    pub since: i64,
    /// le dernier tour n'a pas pu finir : ce qu'on en dit (un arrêt voulu n'en est pas un)
    pub trouble: Option<String>,
    /// l'utilisateur a arrêté le tour
    interrupted: bool,
}

/// Ce que demande une séance neuve.
#[derive(Clone, Debug)]
pub struct NewSession {
    pub agent: AgentDef,
    pub cwd: PathBuf,
    pub memory_tools: bool,
    pub propose_at_end: bool,
    /// le modèle (None : celui de l'agent)
    pub model: Option<String>,
}

/// Le briefing d'une séance neuve (aussi pour le montrer avant de démarrer).
pub fn brief_for(mem: &Memory, agent: &str, cwd: &Path) -> Result<Brief, String> {
    mem.brief(&BriefRequest { cwd: Some(cwd.to_path_buf()), agent: agent.to_string(), local: false, budget: None }).map_err(|e| e.to_string())
}

impl Live {
    /// Ouvre une séance gardée sans lancer l'agent.
    pub fn open(dir: &Path, s: Stored) -> Live {
        Live { s, agent: None, phase: Phase::Stopped, dir: dir.to_path_buf(), queue: Vec::new(), close_error: None, since: now(), trouble: None, interrupted: false }
    }

    /// Une séance neuve : son briefing, son fichier, l'agent lancé.
    pub fn start(mem: &Memory, dir: &Path, req: &NewSession, sys: &System, cortex: String, waker: Option<cortex_agents::Waker>) -> Result<Live, String> {
        let brief = brief_for(mem, req.agent.id, &req.cwd)?;
        let id = new_id();
        let project_title = brief.project.as_ref().and_then(|p| {
            let (f, path) = p.split_once(':')?;
            mem.list(&cortex_core::Viewer::User, "projects/").ok()?.into_iter().find(|m| m.folder == f && m.path == path).map(|m| m.title)
        });
        let t = now();
        let meta = Meta {
            id: id.clone(),
            title: String::new(),
            agent: req.agent.id.into(),
            cwd: req.cwd.to_string_lossy().into_owned(),
            project: brief.project.clone(),
            project_title,
            created: t,
            updated: t,
            agent_name: req.agent.label.into(),
            memory_tools: req.memory_tools,
            propose_at_end: req.propose_at_end,
            chosen_model: req.model.clone(),
            brief_words: brief.words,
            brief_budget: brief.budget,
            brief_parts: brief.parts.iter().map(|p| Part { name: p.name.clone(), words: p.words, notes: p.notes.clone(), text: p.text.clone() }).collect(),
            brief_cut: brief.cut.clone(),
            ..Default::default()
        };
        let mut live = Live::open(dir, Stored { meta, items: Vec::new() });
        live.launch(sys, cortex, Some(brief.text), waker)?;
        Ok(live)
    }

    /// Lance l'agent (une séance neuve, ou reprise : l'agent reprend la sienne).
    pub fn launch(&mut self, sys: &System, cortex: String, brief: Option<String>, waker: Option<cortex_agents::Waker>) -> Result<(), String> {
        let agent = prep::agent(&self.s.meta.agent).ok_or_else(|| format!("agent inconnu : {}", self.s.meta.agent))?;
        let resuming = !self.s.items.is_empty();
        let plan = Plan {
            agent,
            cwd: PathBuf::from(&self.s.meta.cwd),
            session: self.s.meta.id.clone(),
            resume: if resuming { self.s.meta.agent_session.clone() } else { None },
            // (reprise : l'agent a déjà le sien dans sa séance ; Claude Code le relit du fichier)
            brief: if resuming { std::fs::read_to_string(self.brief_file()).ok() } else { brief },
            brief_file: self.brief_file(),
            memory_tools: self.s.meta.memory_tools,
            cortex,
            model: self.s.meta.chosen_model.clone(),
        };
        let mut spec = prep::spec(&plan, sys)?;
        if resuming && agent.engine == cortex_agents::Engine::Acp {
            spec.first_prompt_prefix = None;
        }
        self.agent = Some(Agent::spawn(spec, waker)?);
        self.phase = Phase::Idle;
        self.close_error = None;
        self.save();
        Ok(())
    }

    pub fn brief_file(&self) -> PathBuf {
        self.dir.join(format!("{}.brief.md", self.s.meta.id))
    }

    pub fn running(&self) -> bool {
        self.agent.as_ref().is_some_and(Agent::running)
    }

    pub fn save(&self) {
        if let Err(e) = self.s.save(&self.dir) {
            crate::trace(|| format!("séance non écrite : {e}"));
        }
    }

    /// Les événements arrivés. Rend vrai s'il y en a eu.
    pub fn pump(&mut self) -> bool {
        let Some(agent) = &self.agent else { return false };
        let events = agent.poll();
        if events.is_empty() {
            return false;
        }
        let mut dirty = false;
        for e in &events {
            crate::trace(|| format!("agent : {}", short(e)));
            dirty |= self.s.apply(e, now());
            match e {
                Event::Permission(p) => {
                    self.phase = Phase::Asking(Box::new(p.clone()));
                    self.since = now();
                }
                Event::TurnEnd { .. } => {
                    self.trouble = self.failure();
                    if self.phase == Phase::Closing {
                        match candidates(self.s.last_agent_text()) {
                            Ok(c) => self.phase = Phase::Proposals(c),
                            Err(m) => {
                                self.close_error = Some(m);
                                self.phase = Phase::Proposals(Vec::new());
                            }
                        }
                    } else {
                        self.phase = Phase::Idle;
                        self.flush_queue();
                    }
                }
                Event::Exited { .. } => {
                    // (arrêté en plein tour ; un agent au repos qui s'en va ne manque à personne)
                    if matches!(self.phase, Phase::Working | Phase::Asking(_)) && !self.interrupted {
                        self.trouble = self.failure().or_else(|| Some("L'agent s'est arrêté avant d'avoir fini.".into()));
                    }
                    if self.phase == Phase::Closing {
                        self.close_error = Some("l'agent s'est arrêté avant de répondre".into());
                        self.phase = Phase::Proposals(Vec::new());
                    } else if !matches!(self.phase, Phase::Proposals(_)) {
                        self.phase = Phase::Stopped;
                    }
                    self.agent = None;
                }
                _ => {}
            }
        }
        if dirty {
            self.save();
        }
        true
    }

    /// L'erreur sur laquelle le tour s'est fini.
    fn failure(&self) -> Option<String> {
        match self.s.items.last() {
            Some(Item::Notice { text, error: true }) if !self.interrupted => Some(text.clone()),
            _ => None,
        }
    }

    fn flush_queue(&mut self) {
        if self.queue.is_empty() {
            return;
        }
        let (text, notes) = self.queue.remove(0);
        self.send_now(&text, &notes);
    }

    /// Un message de l'utilisateur (gardé jusqu'à la fin du tour si l'agent travaille).
    pub fn send(&mut self, text: &str, notes: Vec<Attachment>) {
        if matches!(self.phase, Phase::Working | Phase::Asking(_)) {
            self.queue.push((text.to_string(), notes));
            return;
        }
        self.send_now(text, &notes);
    }

    fn send_now(&mut self, text: &str, notes: &[Attachment]) {
        if self.s.meta.title.is_empty() {
            self.s.meta.title = title_of(text);
        }
        self.s.items.push(Item::User { text: text.to_string(), notes: notes.iter().map(|n| n.name.clone()).collect() });
        match &self.agent {
            Some(a) => match a.send(text, notes) {
                Ok(()) => self.phase = Phase::Working,
                Err(e) => self.s.items.push(Item::Notice { text: e, error: true }),
            },
            None => self.s.items.push(Item::Notice { text: "L'agent ne tourne pas : reprends la séance.".into(), error: true }),
        }
        self.s.meta.updated = now();
        self.since = now();
        self.trouble = None;
        self.interrupted = false;
        self.save();
    }

    /// La réponse à la demande d'accord en cours.
    pub fn answer(&mut self, option: &str, label: &str, message: Option<&str>) {
        let Phase::Asking(p) = &self.phase else { return };
        let p = p.clone();
        if let Some(a) = &self.agent {
            if let Err(e) = a.answer(&p.request, option, message) {
                self.s.items.push(Item::Notice { text: e, error: true });
            }
        }
        self.s.items.push(Item::Asked { title: p.tool.title.clone(), answer: label.to_string() });
        self.phase = Phase::Working;
        self.since = now();
        self.save();
    }

    /// Arrête le tour.
    pub fn interrupt(&mut self) {
        self.interrupted = true;
        self.queue.clear();
        if let Some(a) = &self.agent {
            let _ = a.interrupt();
        }
        if let Phase::Asking(_) = self.phase {
            self.phase = Phase::Working;
        }
        if self.phase == Phase::Closing {
            self.phase = Phase::Idle;
        }
    }

    /// « Clore » : le dernier message, qui demande les notes à garder ; sans agent ou sans échange, rien à demander.
    pub fn close(&mut self) {
        let worked = self.s.items.iter().any(|i| matches!(i, Item::Agent { .. } | Item::Tool(_)));
        if self.agent.is_none() || !worked || !self.s.meta.propose_at_end {
            self.phase = Phase::Proposals(Vec::new());
            return;
        }
        if matches!(self.phase, Phase::Working | Phase::Asking(_)) {
            self.interrupt();
        }
        if let Some(a) = &self.agent {
            match a.send(CLOSE_PROMPT, &[]) {
                Ok(()) => {
                    // (la réponse commence un nouveau message de l'agent)
                    self.s.items.push(Item::Notice { text: "Clore : l'agent propose ce qui vaut d'être gardé.".into(), error: false });
                    self.phase = Phase::Closing;
                    self.since = now();
                }
                Err(e) => {
                    self.close_error = Some(e);
                    self.phase = Phase::Proposals(Vec::new());
                }
            }
        }
    }

    /// La fin de la clôture : les notes cochées dans « À relire », l'agent arrêté, la séance close.
    pub fn finish(&mut self, mem: &mut Memory, chosen: &[Candidate]) -> Result<usize, String> {
        // la réponse de l'agent à la clôture (son bloc JSON) : dans le fil, la liste de ce qu'il a proposé
        let at_close = self.s.items.iter().rposition(|i| matches!(i, Item::Notice { text, error: false } if text.starts_with("Clore :")));
        if let (Some(k), false) = (at_close, chosen.is_empty()) {
            let list: Vec<String> = chosen.iter().map(|c| format!("« {} »{}", c.title, if c.checked { " (gardée)" } else { "" })).collect();
            self.s.items.truncate(k + 1);
            self.s.items.push(Item::Notice { text: format!("Proposé à la clôture : {}.", list.join(", ")), error: false });
        }
        let mut n = 0;
        for c in chosen.iter().filter(|c| c.checked) {
            let r = mem.propose(&c.proposal(&self.s.meta.id), &self.s.meta.agent).map_err(|e| e.to_string())?;
            self.s.meta.proposed.push(Proposed {
                note: format!("{}:{}", r.folder, r.path),
                title: c.title.clone(),
                excerpt: cortex_core::brief::one_line(&c.body),
                tags: c.tags.clone(),
                accepted: r.accepted,
            });
            n += 1;
        }
        self.stop();
        self.s.meta.closed = true;
        self.phase = Phase::Stopped;
        self.save();
        Ok(n)
    }

    /// Arrête l'agent (la séance reste ouverte : elle reprend au prochain message).
    pub fn stop(&mut self) {
        self.trouble = None;
        if let Some(a) = self.agent.take() {
            a.stop();
        }
        if !matches!(self.phase, Phase::Proposals(_)) {
            self.phase = Phase::Stopped;
        }
    }

    /// Ce que montre l'en-tête : l'agent et son modèle, ou ce qu'il fait.
    pub fn badge(&self) -> String {
        match &self.phase {
            Phase::Asking(_) => "attend ton accord".into(),
            Phase::Closing => "rédige ses propositions".into(),
            _ => {
                let label = prep::agent(&self.s.meta.agent).map(|a| a.label).unwrap_or("agent");
                match &self.s.meta.model {
                    Some(m) => format!("{label} · {}", short_model(m)),
                    None => label.to_string(),
                }
            }
        }
    }
}

impl Drop for Live {
    fn drop(&mut self) {
        self.stop();
    }
}

/// Le nom court d'un modèle (`claude-opus-…` : Opus).
pub fn short_model(m: &str) -> String {
    for (k, v) in [("opus", "Opus"), ("sonnet", "Sonnet"), ("haiku", "Haiku"), ("fable", "Fable")] {
        if m.contains(k) {
            return v.into();
        }
    }
    m.to_string()
}

/// Le titre d'une séance : le début de son premier message.
pub fn title_of(text: &str) -> String {
    let line = text.lines().find(|l| !l.trim().is_empty()).unwrap_or("").trim();
    let mut t: String = line.chars().take(60).collect();
    if line.chars().count() > 60 {
        if let Some(i) = t.rfind(' ') {
            t.truncate(i);
        }
        t.push('…');
    }
    if t.is_empty() {
        "Séance".into()
    } else {
        t
    }
}

fn short(e: &Event) -> String {
    match e {
        Event::Text(t) => format!("texte {} car.", t.len()),
        Event::Thinking(t) => format!("réflexion {} car.", t.len()),
        Event::Tool(t) => format!("outil {} {:?}", t.title, t.status),
        Event::Permission(p) => format!("accord ? {}", p.tool.title),
        e => format!("{e:?}"),
    }
}

/// Mène une séance sans fenêtre, par la même logique que l'interface (les essais : tools/cortex/sessiontest.py) :
/// `cortex-app --drive AGENT DOSSIER [--close] [--deny] [--model M] [--consolidate] MESSAGE...` (Vibe : M est un
/// alias de son config.toml).
///
/// L'agent est lancé comme par « Nouvelle séance » (briefing, outils de la mémoire) ; un message par tour ; chaque
/// accord demandé est donné (« Oui » ; --deny : refusé) ; --close : « Clore », les propositions cochées (sûres) gardées ;
/// --consolidate : d'abord la consigne de consolidation du projet du dossier.
/// Écrit une ligne par élément du fil, puis `séance ID`. Rend le code de sortie.
pub fn drive_cli(args: &[String]) -> i32 {
    match drive(args) {
        Ok(()) => 0,
        Err(e) => {
            println!("ÉCHEC : {e}");
            1
        }
    }
}

fn drive(args: &[String]) -> Result<(), String> {
    use std::time::{Duration, Instant};
    let mut a: Vec<String> = args.to_vec();
    if a.len() < 2 {
        return Err("cortex-app --drive AGENT DOSSIER [--close] [--deny] [--model M] [--consolidate] MESSAGE...".into());
    }
    let agent = prep::agent(&a.remove(0)).ok_or_else(|| format!("agent inconnu ({})", prep::agents().iter().map(|a| a.id).collect::<Vec<_>>().join(", ")))?;
    let cwd = PathBuf::from(a.remove(0));
    let model = match a.iter().position(|x| x == "--model") {
        Some(i) if i + 1 < a.len() => {
            let m = a.remove(i + 1);
            a.remove(i);
            Some(m)
        }
        _ => None,
    };
    let close = a.iter().any(|x| x == "--close");
    let consolidate = a.iter().any(|x| x == "--consolidate");
    let deny = a.iter().any(|x| x == "--deny");
    let messages: Vec<String> = a.into_iter().filter(|x| !x.starts_with("--")).collect();
    let places = cortex_core::Places::detect();
    let config = cortex_core::Config::load(&places)?;
    let mut mem = Memory::open(places, config).map_err(|e| e.to_string())?;
    let sdir = dir(&mem.places.data_dir);
    let sys = System::detect();
    let beside = std::env::current_exe().ok().and_then(|p| p.parent().map(Path::to_path_buf));
    let cortex = sys.cortex(beside.as_deref());
    let req = NewSession { agent, cwd, memory_tools: true, propose_at_end: true, model };
    let mut live = Live::start(&mem, &sdir, &req, &sys, cortex, None)?;
    println!("briefing {} mots sur {}, projet {}", live.s.meta.brief_words, live.s.meta.brief_budget, live.s.meta.project.as_deref().unwrap_or("aucun"));
    let wait = |live: &mut Live, until: &dyn Fn(&Phase) -> bool| -> Result<(), String> {
        let end = Instant::now() + Duration::from_secs(300);
        loop {
            live.pump();
            if let Phase::Asking(p) = &live.phase {
                let o = if deny { p.options.iter().find(|o| !o.kind.allows()) } else { p.options.iter().find(|o| o.kind.allows()) };
                let (id, label) = o.map(|o| (o.id.clone(), o.label.clone())).unwrap_or_default();
                println!("accord ? {} → {label}", p.tool.title);
                live.answer(&id, &label, deny.then_some("Non : essai du refus."));
                continue;
            }
            if until(&live.phase) {
                return Ok(());
            }
            if live.phase == Phase::Stopped {
                let why = live.s.items.iter().rev().find_map(|i| match i {
                    Item::Notice { text, error: true } => Some(text.clone()),
                    _ => None,
                });
                return Err(why.unwrap_or_else(|| "l'agent s'est arrêté".into()));
            }
            if Instant::now() > end {
                return Err("délai dépassé".into());
            }
            std::thread::sleep(Duration::from_millis(20));
        }
    };
    let mut messages = messages;
    if consolidate {
        // la consolidation du projet de la séance, comme « Consolider la mémoire du projet… »
        let project = live.s.meta.project.clone().ok_or("--consolidate : aucun projet pour ce dossier")?;
        let title = live.s.meta.project_title.clone().unwrap_or_default();
        live.s.meta.title = format!("Consolidation de {title}");
        messages.insert(0, cortex_core::brief::consolidate_prompt(&project, &title, live.s.meta.brief_budget));
    }
    for m in &messages {
        println!("> {}", m.lines().next().unwrap_or(""));
        live.send(m, Vec::new());
        wait(&mut live, &|p| *p == Phase::Idle)?;
    }
    if close {
        println!("> (Clore)");
        live.close();
        wait(&mut live, &|p| matches!(p, Phase::Proposals(_)))?;
        let Phase::Proposals(c) = live.phase.clone() else { unreachable!() };
        if let Some(e) = &live.close_error {
            println!("clôture : {e}");
        }
        for x in &c {
            println!("proposition : {} [{}]", x.title, x.line());
        }
        let n = live.finish(&mut mem, &c)?;
        println!("gardées : {n}");
    }
    // le fil, tel qu'il est gardé
    for i in &live.s.items {
        println!("{}", line_of(i));
    }
    live.stop();
    let m = &live.s.meta;
    for r in &m.read {
        println!("lue : {} ({})", r.note, r.title);
    }
    for p in &m.proposed {
        println!("proposée : {} ({})", p.note, p.title);
    }
    println!("agent {} · {}", m.agent_name, m.model.as_deref().unwrap_or("?"));
    println!("séance {}", m.id);
    Ok(())
}

fn line_of(i: &Item) -> String {
    match i {
        Item::User { text, .. } => format!("vous : {text}"),
        Item::Agent { text } => format!("agent : {}", text.trim()),
        Item::Thinking { text } => format!("réflexion : {} car.", text.len()),
        Item::Tool(t) => format!("outil : {} [{}] {}", t.title, t.status, t.result_summary()),
        Item::Asked { title, answer } => format!("accord : {title} → {answer}"),
        Item::Notice { text, .. } => format!("avis : {text}"),
    }
}

/// Le waker d'egui.
pub fn waker(ctx: &egui::Context) -> cortex_agents::Waker {
    let ctx = ctx.clone();
    Arc::new(move || ctx.request_repaint())
}

#[cfg(test)]
mod tests {
    use super::*;
    use cortex_agents::{PermKind, PermOption};
    use serde_json::json;

    #[test]
    fn ids_and_times() {
        let id = new_id();
        assert_eq!(id.len(), 36);
        assert_eq!(&id[14..15], "4");
        assert_ne!(new_id(), id);
        assert_eq!(hhmm(86400 * 3 + 14 * 3600 + 30 * 60 + 5), "14:30");
        let today = 20000;
        assert_eq!(when(today * 86400 + 60, today), "00:01");
        assert_eq!(when((today - 1) * 86400, today), "hier");
        assert_eq!(when(cortex_core::date::parse("2026-12-02").unwrap() * 86400, today), "2 déc.");
        assert_eq!(title_of("\n  Le thème Givre de Cortex ne suit pas les jetons de Korin quand on change de thème. Corrige."), "Le thème Givre de Cortex ne suit pas les jetons de Korin…");
        assert_eq!(short_model("claude-opus-5-5"), "Opus");
    }

    #[test]
    fn events_make_the_thread_and_the_panel() {
        let mut s = Stored::default();
        s.apply(&Event::Ready { session: "a1".into(), agent: "Claude Code 2".into(), model: Some("m".into()), mcp: vec![] }, 1);
        s.apply(&Event::Text("Je ".into()), 2);
        s.apply(&Event::Text("regarde.".into()), 2);
        let read = ToolCall {
            id: "t1".into(),
            name: "mcp__cortex__memory_read".into(),
            title: "cortex : memory_read".into(),
            input: json!({"note": "ui-design", "section": "Couleurs"}),
            status: ToolStatus::Running,
            ..Default::default()
        };
        s.apply(&Event::Tool(read.clone()), 3);
        s.apply(&Event::Tool(ToolCall { status: ToolStatus::Done, output: "# Givre : jetons (perso:domains/ui/givre.md, 2026-12-01)\n\ntexte\nSections : a · b".into(), ..read }), 4);
        let prop = ToolCall {
            id: "t2".into(),
            name: "mcp__cortex__memory_propose".into(),
            input: json!({"title": "Hôte Korin", "body": "Piège : relire.\n\nSuite.", "tags": ["egui"]}),
            status: ToolStatus::Done,
            output: "proposée, l'utilisateur la relira (« À relire ») : perso:inbox/2026-12-05-hote-korin.md".into(),
            ..Default::default()
        };
        s.apply(&Event::Tool(prop), 5);
        s.apply(&Event::Text("Fini.".into()), 6);
        s.apply(&Event::Exited { code: Some(1), tail: "erreur grave\n".into() }, 7);
        assert_eq!(s.meta.agent_session.as_deref(), Some("a1"));
        assert_eq!(s.items[0], Item::Agent { text: "Je regarde.".into() });
        let Item::Tool(t) = &s.items[1] else { panic!() };
        assert_eq!((t.status.as_str(), t.memory.as_deref(), t.memory_subject().as_str()), ("done", Some("memory_read"), "ui-design · section Couleurs"));
        assert_eq!(t.result_summary(), "4 lignes");
        assert_eq!(s.meta.read, vec![Read { note: "perso:domains/ui/givre.md".into(), title: "Givre : jetons".into(), at: 4 }]);
        assert_eq!(s.meta.proposed[0].note, "perso:inbox/2026-12-05-hote-korin.md");
        assert_eq!((s.meta.proposed[0].excerpt.as_str(), s.meta.proposed[0].tags.clone()), ("Piège : relire.", vec!["egui".to_string()]));
        assert_eq!(s.last_agent_text(), "Fini.");
        assert!(matches!(&s.items[4], Item::Notice { text, error: true } if text.contains("code 1") && text.contains("erreur grave")));
        // gardé, relu
        let dir = std::env::temp_dir().join(format!("cortex-sessions-{}", std::process::id()));
        s.meta.id = "x".into();
        s.meta.updated = 9;
        s.save(&dir).unwrap();
        assert_eq!(Stored::load(&dir, "x").unwrap(), s);
        assert_eq!(Stored::list(&dir)[0].id, "x");
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn search_summary() {
        let t = Tool { memory: Some("memory_search".into()), status: "done".into(), output: "[{\"note\":\"a\"},{\"note\":\"b\"}]".into(), ..Default::default() };
        assert_eq!(t.result_summary(), "2 résultats");
        let t = Tool { memory: Some("memory_search".into()), status: "done".into(), output: "aucun résultat".into(), ..Default::default() };
        assert_eq!(t.result_summary(), "aucun résultat");
    }

    #[test]
    fn closing_candidates() {
        let text = "Voici :\n```json\n[{\"title\": \"Hôte Korin : relire les jetons\", \"type\": \"note\", \"body\": \"Piège : ui_tokens() lu une fois.\", \"projects\": [\"cortex\"], \"tags\": [\"egui\", \"theme\"], \"sure\": true},\n {\"title\": \"cargo build prend 4 min\", \"body\": \"Utile ?\", \"tags\": \"build\", \"sure\": false}, {\"title\": \"\"}]\n```";
        let c = candidates(text).unwrap();
        assert_eq!(c.len(), 2);
        assert!(c[0].checked && !c[1].checked);
        assert_eq!(c[0].line(), "Note · Projets › cortex · #egui #theme. Piège : ui_tokens() lu une fois.");
        assert_eq!(c[1].tags, ["build"]);
        assert!(c[1].line().ends_with("Proposé avec doute."));
        assert_eq!(c[0].proposal("s1").session.as_deref(), Some("s1"));
        assert_eq!(candidates("[]").unwrap(), vec![]);
        assert!(candidates("rien").is_err());
    }

    #[test]
    fn a_permission_is_kept_with_its_answer() {
        let dir = std::env::temp_dir().join(format!("cortex-live-{}", std::process::id()));
        let mut live = Live::open(&dir, Stored::default());
        let p = Permission {
            request: "r1".into(),
            tool: ToolCall { title: "Bash : ls".into(), ..Default::default() },
            options: vec![PermOption { id: "allow".into(), label: "Oui".into(), kind: PermKind::AllowOnce }],
        };
        live.phase = Phase::Asking(Box::new(p));
        assert_eq!(live.badge(), "attend ton accord");
        live.answer("allow", "Oui", None);
        assert_eq!(live.s.items, vec![Item::Asked { title: "Bash : ls".into(), answer: "Oui".into() }]);
        assert_eq!(live.phase, Phase::Working);
        // un message pendant le tour attend la fin
        live.send("encore", vec![]);
        assert_eq!(live.queue.len(), 1);
        let _ = std::fs::remove_dir_all(&dir);
    }
}
