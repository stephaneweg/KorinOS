//! Un projet confié à l'équipe, sur le disque (docs/etude/CORTEX-EQUIPE.md §4.1) : `<données>/runs/<id>/`.
//!
//! ```text
//! run.json        où il en est ; seul le coordinateur (run.rs) l'écrit
//! thread.jsonl    le fil : questions, réponses, décisions, verdicts ; idem
//! orders/         ce que l'utilisateur demande (répondre, dire, pause) : un fichier par ordre, pris dans l'ordre
//! alive           touché tant que le coordinateur tourne
//! turns/          ce qu'a fait chaque tour d'agent
//! ```
//!
//! Les livrables et les décisions sont dans la mémoire (`work/…`), les tâches aussi (`tasks/`) : ils valent sur toutes
//! les machines. Le fil, les séances et les worktrees sont de cette machine.

use std::collections::BTreeMap;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::time::{Duration, SystemTime};

use serde::{Deserialize, Serialize};

use crate::tree::Tree;

/// Où en est un projet.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Status {
    /// l'équipe travaille, ou peut travailler
    #[default]
    Running,
    /// l'utilisateur l'a arrêté, ou un ennui (`reason`)
    Paused,
    /// le quota est atteint : reprise à `until`
    Quota,
    /// tout attend une réponse de l'utilisateur
    Waiting,
    Done,
    Dropped,
}

/// Les plafonds (0 : sans).
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Limits {
    /// tours d'agent en tout
    pub turns: u32,
    /// heures de travail des agents
    pub hours: f64,
    /// dollars, quand l'agent le dit
    pub cost: f64,
}

impl Limits {
    /// De départ, selon la taille.
    pub fn of(size: &str) -> Limits {
        match size {
            "fix" => Limits { turns: 20, hours: 3.0, cost: 10.0 },
            "project" => Limits { turns: 250, hours: 40.0, cost: 150.0 },
            _ => Limits { turns: 70, hours: 10.0, cost: 40.0 },
        }
    }
}

#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Used {
    pub turns: u32,
    pub secs: u64,
    pub cost: f64,
    pub input: u64,
    pub output: u64,
}

impl Used {
    /// Le plafond atteint, s'il y en a un.
    pub fn over(&self, l: &Limits) -> Option<String> {
        if l.turns > 0 && self.turns >= l.turns {
            return Some(format!("{} tours d'agent", l.turns));
        }
        if l.hours > 0.0 && self.secs as f64 >= l.hours * 3600.0 {
            return Some(format!("{} h de travail", l.hours));
        }
        if l.cost > 0.0 && self.cost >= l.cost {
            return Some(format!("{} $", l.cost));
        }
        None
    }
}

/// Une étape d'un travail.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Stage {
    /// l'auteur travaille
    #[default]
    Do,
    /// le n-ième qui accepte regarde
    Accept,
    /// la branche de la tâche va dans celle du projet
    Merge,
    Done,
}

/// Un travail : une phase, ou une tâche de la réalisation.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Job {
    /// `p2` (la phase 2) ou l'identifiant de la tâche
    pub id: String,
    pub title: String,
    pub role: String,
    pub deliver: Vec<String>,
    pub accept: Vec<String>,
    pub task: bool,
    pub stage: Stage,
    /// qui accepte en ce moment (rang dans `accept`)
    pub judge: usize,
    /// combien de fois il a été refusé
    pub refused: u32,
    /// ce qu'on dira à l'auteur au prochain tour (vide : la demande de départ)
    pub say: String,
    /// le compte rendu de l'auteur à son dernier tour
    pub report: String,
    /// les questions posées à un autre rôle depuis le départ
    pub asked: BTreeMap<String, u32>,
    /// les appels à l'utilisateur sans réponse : ce travail attend, pas les autres
    pub calls: Vec<u64>,
    /// le worktree de la tâche
    pub tree: Option<Tree>,
    /// les séances de ce travail, par rôle
    pub sessions: BTreeMap<String, String>,
    /// tours de suite sans rien rendre
    pub idle: u32,
}

/// Une phase du déroulement, telle qu'elle était au départ (le fichier peut changer depuis).
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct PhaseState {
    pub title: String,
    pub role: String,
    pub deliver: Vec<String>,
    pub accept: Vec<String>,
    pub tasks: bool,
    pub text: String,
    /// todo, doing, done
    pub state: String,
}

/// Un appel à l'utilisateur.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Call {
    pub n: u64,
    /// le rôle qui appelle (`cortex` : le coordinateur)
    pub from: String,
    pub job: String,
    /// question, approve (accepter un livrable), limit (un plafond), blocked
    pub kind: String,
    pub text: String,
    pub choices: Vec<String>,
    /// le choix conseillé
    pub advice: String,
    pub files: Vec<String>,
    pub at: i64,
}

#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Run {
    pub id: String,
    pub title: String,
    /// la demande de l'utilisateur
    pub request: String,
    /// le déroulement (`fix`, `change`, `project`, ou le sien)
    pub size: String,
    pub space: String,
    pub project: String,
    pub repo: PathBuf,
    /// la branche d'où il part, et la sienne
    pub from: String,
    pub branch: String,
    pub commands: Vec<String>,
    pub limits: Limits,
    /// tourner même sans barrière du système : l'utilisateur l'a accepté
    pub unconfined: bool,
    pub created: i64,
    pub updated: i64,
    pub status: Status,
    /// pourquoi il est arrêté
    pub reason: String,
    pub until: Option<i64>,
    /// où sont les livrables (dossier de mémoire, chemin)
    pub folder: String,
    pub work: String,
    pub phases: Vec<PhaseState>,
    pub at: usize,
    pub jobs: Vec<Job>,
    /// la branche du projet
    pub tree: Option<Tree>,
    /// la dernière séance de chaque rôle dans la branche du projet : une question la réveille
    pub sessions: BTreeMap<String, String>,
    pub calls: Vec<Call>,
    /// des phases refaites après une recette qui a trouvé des défauts
    pub loops: u32,
    pub used: Used,
    /// le prochain numéro du fil
    pub next: u64,
    /// ce qui se passe maintenant : « Développeur : Export PDF »
    pub now: String,
}

/// Une ligne du fil.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Entry {
    pub n: u64,
    pub at: i64,
    /// un rôle, `user`, ou `cortex`
    pub from: String,
    #[serde(skip_serializing_if = "String::is_empty")]
    pub to: String,
    /// post, ask, answer, decide, call, deliver, verdict, note
    pub kind: String,
    pub text: String,
    /// ce à quoi elle répond
    #[serde(skip_serializing_if = "Option::is_none")]
    pub re: Option<u64>,
    #[serde(skip_serializing_if = "String::is_empty")]
    pub job: String,
    /// un verdict : accepté ou non
    #[serde(skip_serializing_if = "Option::is_none")]
    pub ok: Option<bool>,
}

/// Ce que l'utilisateur demande.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(tag = "order", rename_all = "lowercase")]
pub enum Order {
    /// répondre à un appel ; `ok` : accepter un livrable
    Answer { call: u64, text: String, ok: bool },
    /// dire quelque chose à l'équipe
    Say { text: String },
    Pause,
    Resume,
    Limits { limits: Limits },
}

/// Les projets de cette machine.
#[derive(Clone, Debug)]
pub struct Store {
    pub data: PathBuf,
}

const ALIVE: Duration = Duration::from_secs(20);

fn write(path: &Path, text: &str) -> Result<(), String> {
    cortex_core::fsutil::write_atomic(path, text.as_bytes()).map_err(|e| format!("{} : {e}", path.display()))
}

impl Store {
    pub fn new(data: &Path) -> Store {
        // (Korin : « HOME:/ » est le dossier de qui demande ; un agent enfermé, ou la couche Linux de Claude Code, n'a pas
        // le même : le vrai chemin)
        let text = data.to_string_lossy();
        let home = std::env::var("HOME").ok().filter(|h| h.starts_with('/'));
        match (text.strip_prefix("HOME:/"), home) {
            (Some(rest), Some(h)) => Store { data: Path::new(&h).join(rest) },
            _ => Store { data: data.to_path_buf() },
        }
    }

    pub fn dir(&self, id: &str) -> PathBuf {
        self.data.join("runs").join(id)
    }

    /// Là où les agents écrivent : les worktrees et le passage vers le coordinateur, rien d'autre (wall.rs).
    pub fn desk(&self) -> PathBuf {
        self.data.join("team")
    }

    pub fn load(&self, id: &str) -> Result<Run, String> {
        if id.is_empty() || !id.chars().all(|c| c.is_ascii_alphanumeric()) {
            return Err(format!("projet inconnu : {id}"));
        }
        let p = self.dir(id).join("run.json");
        let t = std::fs::read_to_string(&p).map_err(|_| format!("projet inconnu : {id}"))?;
        serde_json::from_str(&t).map_err(|e| format!("{} : {e}", p.display()))
    }

    pub fn save(&self, r: &Run) -> Result<(), String> {
        let d = self.dir(&r.id);
        std::fs::create_dir_all(d.join("orders")).map_err(|e| format!("{} : {e}", d.display()))?;
        write(&d.join("run.json"), &serde_json::to_string_pretty(r).map_err(|e| e.to_string())?)
    }

    /// Les projets, le dernier touché d'abord.
    pub fn list(&self) -> Vec<Run> {
        let mut v: Vec<Run> = std::fs::read_dir(self.data.join("runs"))
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|e| self.load(&e.file_name().into_string().ok()?).ok())
            .collect();
        v.sort_by_key(|r| (std::cmp::Reverse(r.updated), r.id.clone()));
        v
    }

    /// Ajoute au fil (le coordinateur seul).
    pub fn append(&self, id: &str, e: &Entry) -> Result<(), String> {
        let p = self.dir(id).join("thread.jsonl");
        let mut line = serde_json::to_string(e).map_err(|e| e.to_string())?;
        line.push('\n');
        std::fs::OpenOptions::new().create(true).append(true).open(&p).and_then(|mut f| f.write_all(line.as_bytes())).map_err(|e| format!("{} : {e}", p.display()))
    }

    /// Le fil (une ligne coupée par un arrêt est passée).
    pub fn thread(&self, id: &str) -> Vec<Entry> {
        std::fs::read_to_string(self.dir(id).join("thread.jsonl")).unwrap_or_default().lines().filter_map(|l| serde_json::from_str(l).ok()).collect()
    }

    /// Dépose un ordre de l'utilisateur.
    pub fn order(&self, id: &str, o: &Order) -> Result<(), String> {
        let d = self.dir(id).join("orders");
        std::fs::create_dir_all(&d).map_err(|e| format!("{} : {e}", d.display()))?;
        let t = SystemTime::now().duration_since(SystemTime::UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0);
        write(&d.join(format!("{t:024}.json")), &serde_json::to_string(o).map_err(|e| e.to_string())?)
    }

    /// Les ordres arrivés, dans l'ordre ; ils sont retirés.
    pub fn take_orders(&self, id: &str) -> Vec<Order> {
        let Ok(list) = std::fs::read_dir(self.dir(id).join("orders")) else { return Vec::new() };
        let mut files: Vec<PathBuf> = list.flatten().map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x == "json")).collect();
        files.sort();
        let mut out = Vec::new();
        for f in files {
            if let Some(o) = std::fs::read_to_string(&f).ok().and_then(|t| serde_json::from_str(&t).ok()) {
                out.push(o);
            }
            let _ = std::fs::remove_file(&f);
        }
        out
    }

    /// Des ordres attendent (un projet à relancer).
    pub fn has_orders(&self, id: &str) -> bool {
        std::fs::read_dir(self.dir(id).join("orders")).is_ok_and(|mut l| l.any(|e| e.is_ok_and(|e| e.path().extension().is_some_and(|x| x == "json"))))
    }

    /// Un coordinateur tourne pour ce projet.
    pub fn alive(&self, id: &str) -> bool {
        std::fs::metadata(self.dir(id).join("alive"))
            .and_then(|m| m.modified())
            .is_ok_and(|t| SystemTime::now().duration_since(t).map_or(true, |d| d < ALIVE))
    }

    pub(crate) fn beat(&self, id: &str) {
        let _ = std::fs::write(self.dir(id).join("alive"), std::process::id().to_string());
    }

    pub(crate) fn rest(&self, id: &str) {
        let _ = std::fs::remove_file(self.dir(id).join("alive"));
    }
}
