//! L'équipe (docs/etude/CORTEX-EQUIPE.md §2) : les espaces (`spaces/<id>.md`), les rôles (`team/<id>.md`) et les
//! tâches (`tasks/<année>/<id>-<titre>.md`), des notes Markdown d'un dossier de mémoire. Un espace et un rôle de départ
//! sont dans le programme (`team/` du dépôt) ; un fichier du même nom dans la mémoire prend leur place, et rien n'est
//! écrit avant que l'utilisateur change quelque chose.
//! Ces fichiers ne sont pas des connaissances : l'index les garde, mais ils sortent des recherches, du briefing, du
//! graphe et des étiquettes ([`crate::index::NOT_WORK`]).

use std::collections::HashSet;
use std::time::{SystemTime, UNIX_EPOCH};

use crate::date;
use crate::front::Front;
use crate::fsutil::from_slash;
use crate::memory::{Error, Memory, Result};
use crate::note::{slug, Note};
use crate::visibility::Viewer;

/// Ce qu'un rôle peut faire des fichiers et des commandes.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord)]
pub enum Tools {
    /// aucun fichier (le Secrétaire : ses seuls outils sont ceux de `cortex office`)
    None,
    #[default]
    Read,
    Edit,
    /// lire, modifier, et lancer les commandes permises
    Build,
}

impl Tools {
    pub const ALL: [Tools; 4] = [Tools::None, Tools::Read, Tools::Edit, Tools::Build];

    /// Un mot inconnu donne le moins de droits, pas le plus.
    pub fn from_text(s: &str) -> Tools {
        match s.trim().to_lowercase().as_str() {
            "none" => Tools::None,
            "edit" => Tools::Edit,
            "build" => Tools::Build,
            _ => Tools::Read,
        }
    }

    pub fn id(self) -> &'static str {
        match self {
            Tools::None => "none",
            Tools::Read => "read",
            Tools::Edit => "edit",
            Tools::Build => "build",
        }
    }

    pub fn label(self) -> &'static str {
        match self {
            Tools::None => "Aucun fichier",
            Tools::Read => "Lire",
            Tools::Edit => "Lire et modifier",
            Tools::Build => "Modifier et lancer les commandes permises",
        }
    }
}

/// Un rôle.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Role {
    pub id: String,
    pub title: String,
    pub space: String,
    /// `claude-code`, `vibe`, `claude-acp`, `openai`
    pub engine: String,
    pub model: Option<String>,
    pub skills: Vec<String>,
    pub tools: Tools,
    /// peut lire le Web (les analystes : la documentation)
    pub web: bool,
    /// ce qu'il lit du quotidien : `calendar`, `mail`, `budget`
    pub office: Vec<String>,
    /// ses commandes, en plus de celles de l'espace
    pub commands: Vec<String>,
    /// ses consignes
    pub body: String,
    /// le fichier qui le décrit (`dossier`, `chemin`) ; None : un rôle de départ jamais changé
    pub file: Option<(String, String)>,
    /// l'en-tête lu : ses clés inconnues sont réécrites
    pub front: Front,
}

impl Role {
    pub fn parse(id: &str, note: &Note) -> Role {
        let f = &note.front;
        let office: Vec<String> = f.list("office").iter().map(|s| s.to_lowercase()).filter(|s| OFFICE.contains(&s.as_str())).collect();
        let mut r = Role {
            id: id.to_string(),
            title: note.title(id),
            space: or(f.text("space"), "dev"),
            engine: or(f.text("engine"), "claude-code"),
            model: Some(f.text("model")).filter(|m| !m.is_empty()),
            skills: f.list("skills"),
            tools: Tools::from_text(&f.text("tools")),
            web: is_yes(&f.text("web")),
            office,
            commands: f.list("commands"),
            body: note.body.trim().to_string(),
            file: None,
            front: f.clone(),
        };
        r.close_office();
        r
    }

    /// Un rôle qui lit le quotidien n'a ni fichiers, ni commandes, ni Web (§7 : un courrier peut porter des ordres),
    /// quoi que dise son fichier.
    fn close_office(&mut self) {
        if !self.office.is_empty() {
            self.tools = Tools::None;
            self.web = false;
            self.commands.clear();
        }
    }

    /// La note du rôle : les clés qu'on ne connaît pas sont gardées.
    pub fn note(&self) -> Note {
        let mut f = self.front.clone();
        f.set_text("type", "role");
        f.set_text("title", &self.title);
        f.set_text("space", &self.space);
        f.set_text("engine", &self.engine);
        opt(&mut f, "model", self.model.as_deref().unwrap_or(""));
        opt_list(&mut f, "skills", &self.skills);
        f.set_text("tools", self.tools.id());
        opt(&mut f, "web", if self.web { "yes" } else { "" });
        opt_list(&mut f, "office", &self.office);
        opt_list(&mut f, "commands", &self.commands);
        if !f.has("ai") {
            f.set_text("ai", "yes");
        }
        Note { front: f, body: format!("{}\n", self.body.trim()) }
    }
}

/// Ce que `cortex office` sait lire.
pub const OFFICE: [&str; 3] = ["calendar", "mail", "budget"];

/// Un espace : un groupe de projets et ses règles.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Space {
    pub id: String,
    pub title: String,
    /// les projets de la mémoire (`korin` : `projects/korin`) ; l'espace `dev` a tous ceux qu'aucun autre ne nomme
    pub projects: Vec<String>,
    /// les commandes permises à ses rôles `build` (le début de la ligne : `cargo test`)
    pub commands: Vec<String>,
    /// ses tâches sont montrées à tout agent (sinon seulement aux rôles de l'espace)
    pub open: bool,
    pub body: String,
    pub file: Option<(String, String)>,
    /// l'en-tête lu : ses clés inconnues sont réécrites
    pub front: Front,
}

impl Space {
    pub fn parse(id: &str, note: &Note) -> Space {
        let f = &note.front;
        Space {
            id: id.to_string(),
            title: note.title(id),
            projects: f.list("projects").iter().map(|p| p.to_lowercase()).collect(),
            commands: f.list("commands"),
            open: is_yes(&f.text("ai")),
            body: note.body.trim().to_string(),
            file: None,
            front: f.clone(),
        }
    }

    pub fn note(&self) -> Note {
        let mut f = self.front.clone();
        f.set_text("type", "space");
        f.set_text("title", &self.title);
        opt_list(&mut f, "projects", &self.projects);
        opt_list(&mut f, "commands", &self.commands);
        f.set_text("ai", if self.open { "yes" } else { "no" });
        Note { front: f, body: format!("{}\n", self.body.trim()) }
    }
}

/// Où en est une tâche.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum State {
    #[default]
    Todo,
    Doing,
    Waiting,
    Review,
    Done,
    Dropped,
}

impl State {
    pub const ALL: [State; 6] = [State::Todo, State::Doing, State::Waiting, State::Review, State::Done, State::Dropped];

    pub fn from_text(s: &str) -> Option<State> {
        State::ALL.into_iter().find(|x| x.id() == s.trim().to_lowercase())
    }

    pub fn id(self) -> &'static str {
        match self {
            State::Todo => "todo",
            State::Doing => "doing",
            State::Waiting => "waiting",
            State::Review => "review",
            State::Done => "done",
            State::Dropped => "dropped",
        }
    }

    pub fn label(self) -> &'static str {
        match self {
            State::Todo => "À faire",
            State::Doing => "En cours",
            State::Waiting => "En attente",
            State::Review => "À relire",
            State::Done => "Faite",
            State::Dropped => "Abandonnée",
        }
    }

    pub fn open(self) -> bool {
        !matches!(self, State::Done | State::Dropped)
    }
}

/// Une tâche.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Task {
    pub id: String,
    pub title: String,
    pub space: String,
    pub project: String,
    pub role: String,
    pub state: State,
    /// `AAAA-MM-JJ`, ou vide
    pub due: String,
    pub sessions: Vec<String>,
    /// le dépôt où on y travaille, et sa branche
    pub repo: String,
    pub branch: String,
    /// le projet confié dont elle fait partie (`cortex run`)
    pub run: String,
    /// les tâches à finir avant elle
    pub after: Vec<String>,
    pub author: String,
    /// le dernier changement (secondes depuis 1970) : entre deux machines, le plus récent l'emporte
    pub changed: i64,
    /// la demande, puis ce qui a été fait
    pub body: String,
    pub folder: String,
    pub path: String,
    /// l'en-tête lu : ses clés inconnues sont réécrites
    pub front: Front,
}

impl Task {
    pub fn parse(note: &Note, folder: &str, path: &str) -> Task {
        let f = &note.front;
        let stem = path.rsplit('/').next().unwrap_or(path).trim_end_matches(".md");
        Task {
            id: or(f.text("id"), stem.split('-').next().unwrap_or(stem)),
            title: note.title(stem),
            space: or(f.text("space"), "dev"),
            project: f.text("project").to_lowercase(),
            role: f.text("role"),
            state: State::from_text(&f.text("state")).unwrap_or_default(),
            due: f.text("due"),
            sessions: f.list("sessions"),
            repo: f.text("repo"),
            branch: f.text("branch"),
            run: f.text("run"),
            after: f.list("after"),
            author: f.text("author"),
            changed: f.text("changed").parse().unwrap_or(0),
            body: note.body.trim().to_string(),
            folder: folder.to_string(),
            path: path.to_string(),
            front: f.clone(),
        }
    }

    pub fn note(&self) -> Note {
        let mut f = self.front.clone();
        f.set_text("type", "task");
        f.set_text("id", &self.id);
        f.set_text("title", &self.title);
        f.set_text("space", &self.space);
        opt(&mut f, "project", &self.project);
        opt(&mut f, "role", &self.role);
        f.set_text("state", self.state.id());
        opt(&mut f, "due", &self.due);
        opt_list(&mut f, "sessions", &self.sessions);
        opt(&mut f, "repo", &self.repo);
        opt(&mut f, "branch", &self.branch);
        opt(&mut f, "run", &self.run);
        opt_list(&mut f, "after", &self.after);
        opt(&mut f, "author", &self.author);
        f.set_text("changed", &self.changed.to_string());
        Note { front: f, body: format!("{}\n", self.body.trim()) }
    }

    /// Ajoute une ligne datée sous « ## Journal ».
    pub fn log(&mut self, who: &str, text: &str) {
        if !self.body.contains("\n## Journal") && !self.body.starts_with("## Journal") {
            self.body = format!("{}\n\n## Journal\n", self.body.trim()).trim_start().to_string();
        }
        let text = text.trim().replace('\n', "\n  ");
        self.body = format!("{}\n- {} ({who}) : {text}", self.body.trim_end(), date::iso(date::today()));
    }

    /// La demande, sans le journal.
    pub fn request(&self) -> &str {
        match self.body.find("## Journal") {
            Some(i) => self.body[..i].trim(),
            None => self.body.trim(),
        }
    }

    pub fn journal(&self) -> &str {
        match self.body.find("## Journal") {
            Some(i) => self.body[i + "## Journal".len()..].trim(),
            None => "",
        }
    }

    pub fn late(&self, today: i64) -> bool {
        self.state.open() && date::parse(&self.due).is_some_and(|d| d < today)
    }
}

/// Un déroulement (§4.1) : des phases, dans l'ordre.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Workflow {
    pub id: String,
    pub title: String,
    pub body: String,
    pub phases: Vec<Phase>,
    pub file: Option<(String, String)>,
}

/// Une phase : `## Titre`, des lignes `- clé: valeur`, puis ce qu'on y attend.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Phase {
    pub title: String,
    pub role: String,
    /// les livrables attendus (`functional.md`, `mockups/`)
    pub deliver: Vec<String>,
    /// qui accepte : des rôles, ou `user` (la personne)
    pub accept: Vec<String>,
    /// la phase se fait tâche par tâche (la réalisation)
    pub tasks: bool,
    pub text: String,
}

impl Phase {
    /// La personne accepte elle-même : un arrêt.
    pub fn stops(&self) -> bool {
        self.accept.iter().any(|a| a == "user")
    }
}

impl Workflow {
    pub fn parse(id: &str, note: &Note) -> Workflow {
        let mut w = Workflow { id: id.to_string(), title: note.title(id), ..Default::default() };
        for line in note.body.lines() {
            if let Some(t) = line.strip_prefix("## ") {
                w.phases.push(Phase { title: t.trim().to_string(), ..Default::default() });
                continue;
            }
            let Some(p) = w.phases.last_mut() else {
                w.body.push_str(line);
                w.body.push('\n');
                continue;
            };
            let kv = line.strip_prefix("- ").and_then(|l| l.split_once(':'));
            let list = |v: &str| -> Vec<String> { v.split(',').map(|s| s.trim().to_string()).filter(|s| !s.is_empty()).collect() };
            match kv.map(|(k, v)| (k.trim(), v.trim())) {
                Some(("role", v)) => p.role = v.to_string(),
                Some(("deliver", v)) => p.deliver = list(v),
                Some(("accept", v)) => p.accept = list(v),
                Some(("each", v)) => p.tasks = v == "task",
                _ => {
                    p.text.push_str(line);
                    p.text.push('\n');
                }
            }
        }
        w.body = w.body.trim().to_string();
        for p in &mut w.phases {
            p.text = p.text.trim().to_string();
        }
        w
    }

    /// Ce qui empêche de s'en servir.
    pub fn problem(&self, roles: &[Role]) -> Option<String> {
        if self.phases.is_empty() {
            return Some(format!("le déroulement « {} » n'a aucune phase", self.title));
        }
        for p in &self.phases {
            for r in std::iter::once(&p.role).chain(p.accept.iter().filter(|a| *a != "user")) {
                if !roles.iter().any(|x| x.id == *r) {
                    return Some(format!("phase « {} » : pas de rôle « {r} »", p.title));
                }
            }
            if p.accept.contains(&p.role) {
                return Some(format!("phase « {} » : {} accepterait son propre travail", p.title, p.role));
            }
        }
        None
    }
}

fn is_yes(s: &str) -> bool {
    matches!(s.trim().to_lowercase().as_str(), "yes" | "true" | "oui")
}

fn or(s: String, d: &str) -> String {
    if s.trim().is_empty() { d.to_string() } else { s.trim().to_string() }
}

fn opt(f: &mut Front, k: &str, v: &str) {
    if v.is_empty() { f.remove(k) } else { f.set_text(k, v) }
}

fn opt_list(f: &mut Front, k: &str, v: &[String]) {
    if v.is_empty() { f.remove(k) } else { f.set_list(k, v) }
}

/// Les fichiers de départ : (dossier, nom, texte).
const BUILTIN: &[(&str, &str, &str)] = &[
    ("spaces", "dev", include_str!("../team/spaces/dev.md")),
    ("spaces", "home", include_str!("../team/spaces/home.md")),
    ("team", "lead", include_str!("../team/roles/lead.md")),
    ("team", "functional-analyst", include_str!("../team/roles/functional-analyst.md")),
    ("team", "ux-designer", include_str!("../team/roles/ux-designer.md")),
    ("team", "ui-designer", include_str!("../team/roles/ui-designer.md")),
    ("team", "technical-analyst", include_str!("../team/roles/technical-analyst.md")),
    ("team", "developer", include_str!("../team/roles/developer.md")),
    ("team", "reviewer", include_str!("../team/roles/reviewer.md")),
    ("team", "tester", include_str!("../team/roles/tester.md")),
    ("team", "writer", include_str!("../team/roles/writer.md")),
    ("team", "secretary", include_str!("../team/roles/secretary.md")),
    ("workflows", "fix", include_str!("../team/workflows/fix.md")),
    ("workflows", "change", include_str!("../team/workflows/change.md")),
    ("workflows", "project", include_str!("../team/workflows/project.md")),
];

/// Les secondes depuis 1970.
pub fn now() -> i64 {
    SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs() as i64).unwrap_or(0)
}

/// Un identifiant court (5 lettres ou chiffres) : lisible, tapable, et sans ordre commun à deux machines.
fn short_id() -> String {
    use std::hash::{BuildHasher, Hasher};
    let mut h = std::collections::hash_map::RandomState::new().build_hasher();
    h.write_u128(SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_nanos()).unwrap_or(0));
    let mut n = h.finish();
    // (sans i, l, o, 0, 1 : on les confond)
    const A: &[u8] = b"abcdefghjkmnpqrstuvwxyz23456789";
    (0..5)
        .map(|_| {
            let c = A[(n % A.len() as u64) as usize] as char;
            n /= A.len() as u64;
            c
        })
        .collect()
}

impl Memory {
    /// Le dossier où vont l'équipe et les tâches : le premier qui en a déjà, sinon celui des propositions.
    pub fn team_folder(&self) -> Result<String> {
        let ok = |f: &&crate::memory::Folder| f.cfg.write && f.problem.is_none();
        self.folders
            .iter()
            .filter(ok)
            .find(|f| ["tasks", "team", "spaces"].iter().any(|d| f.root.join(d).is_dir()))
            .or_else(|| self.folders.iter().filter(ok).find(|f| f.cfg.inbox))
            .or_else(|| self.folders.iter().find(ok))
            .map(|f| f.cfg.name.clone())
            .ok_or_else(|| Error::ReadOnly("aucun dossier".into()))
    }

    /// Les fichiers `<dir>/<id>.md` de la mémoire par-dessus ceux de départ : (id, note, son fichier).
    fn team_files(&self, dir: &str, kind: &str) -> Vec<(String, Note, Option<(String, String)>)> {
        let mut out: Vec<(String, Note, Option<(String, String)>)> =
            BUILTIN.iter().filter(|(d, _, _)| *d == dir).map(|(_, id, t)| (id.to_string(), Note::parse(t), None)).collect();
        let mut seen = HashSet::new();
        for f in self.folders.iter().filter(|f| f.problem.is_none()) {
            let Ok(list) = std::fs::read_dir(f.root.join(dir)) else { continue };
            let mut names: Vec<String> = list.flatten().filter_map(|e| e.file_name().into_string().ok()).filter(|n| n.ends_with(".md")).collect();
            names.sort();
            for n in names {
                let id = n.trim_end_matches(".md").to_string();
                let Ok(text) = std::fs::read_to_string(f.root.join(dir).join(&n)) else { continue };
                let note = Note::parse(&text);
                // (le premier dossier qui a ce nom l'emporte ; un autre fichier rangé là n'est pas un rôle)
                if note.front.text("type") != kind || !seen.insert(id.clone()) {
                    continue;
                }
                let file = Some((f.cfg.name.clone(), format!("{dir}/{n}")));
                match out.iter_mut().find(|x| x.0 == id) {
                    Some(slot) => *slot = (id, note, file),
                    None => out.push((id, note, file)),
                }
            }
        }
        // (`off: yes` : un rôle de départ dont on ne veut pas)
        out.retain(|(_, n, _)| !is_yes(&n.front.text("off")));
        out
    }

    pub fn roles(&self) -> Vec<Role> {
        self.team_files("team", "role").into_iter().map(|(id, n, file)| Role { file, ..Role::parse(&id, &n) }).collect()
    }

    pub fn role(&self, id: &str) -> Option<Role> {
        self.roles().into_iter().find(|r| r.id == id)
    }

    pub fn spaces(&self) -> Vec<Space> {
        self.team_files("spaces", "space").into_iter().map(|(id, n, file)| Space { file, ..Space::parse(&id, &n) }).collect()
    }

    pub fn workflows(&self) -> Vec<Workflow> {
        self.team_files("workflows", "workflow").into_iter().map(|(id, n, file)| Workflow { file, ..Workflow::parse(&id, &n) }).collect()
    }

    /// L'espace d'un projet : celui qui le nomme, sinon `dev`.
    pub fn space_of(&self, project: &str) -> String {
        let p = project.to_lowercase();
        self.spaces().into_iter().find(|s| !p.is_empty() && s.projects.contains(&p)).map_or_else(|| "dev".into(), |s| s.id)
    }

    fn save_team(&mut self, dir: &str, id: &str, file: &Option<(String, String)>, note: &Note) -> Result<()> {
        if id.is_empty() || slug(id) != id {
            return Err(Error::Invalid(format!("nom invalide : « {id} » (lettres minuscules, chiffres, tirets)")));
        }
        let (folder, path) = match file {
            Some(f) => f.clone(),
            None => (self.team_folder()?, format!("{dir}/{id}.md")),
        };
        self.write(&folder, &path, note, "@user")
    }

    pub fn save_role(&mut self, r: &Role) -> Result<()> {
        self.save_team("team", &r.id, &r.file, &r.note())
    }

    pub fn save_space(&mut self, s: &Space) -> Result<()> {
        self.save_team("spaces", &s.id, &s.file, &s.note())
    }

    /// Écrit un déroulement de départ dans la mémoire, pour le modifier. Rend son fichier.
    pub fn own_workflow(&mut self, id: &str) -> Result<(String, String)> {
        let (_, note, file) = self
            .team_files("workflows", "workflow")
            .into_iter()
            .find(|(i, _, _)| i == id)
            .ok_or_else(|| Error::NotFound(format!("workflows/{id}.md")))?;
        if let Some(f) = file {
            return Ok(f);
        }
        self.save_team("workflows", id, &None, &note)?;
        Ok((self.team_folder()?, format!("workflows/{id}.md")))
    }

    /// Rend un rôle à son état de départ (ou le retire, s'il n'en a pas).
    pub fn reset_role(&mut self, id: &str) -> Result<()> {
        match self.role(id).and_then(|r| r.file) {
            Some((folder, path)) => self.delete(&folder, &path, "@user"),
            None => Ok(()),
        }
    }

    // ---- les tâches --------------------------------------------------------------------------------------------

    /// Toutes les tâches : les ouvertes d'abord, par échéance, puis les plus récentes.
    pub fn tasks(&self) -> Result<Vec<Task>> {
        let mut out = Vec::new();
        for m in self.index().list(&Viewer::User, "tasks/")? {
            if m.kind != "task" || !m.conflict_of.is_empty() {
                continue;
            }
            // (un fichier en conflit git, avec ses marques, attend « À relire »)
            let Ok(raw) = self.read_raw(&m.folder, &m.path) else { continue };
            out.push(Task::parse(&Note::parse(&raw), &m.folder, &m.path));
        }
        out.sort_by(|a, b| {
            let key = |t: &Task| (!t.state.open(), if t.due.is_empty() { "9999".to_string() } else { t.due.clone() }, -t.changed);
            key(a).cmp(&key(b)).then_with(|| a.id.cmp(&b.id))
        });
        Ok(out)
    }

    pub fn task(&self, id: &str) -> Result<Task> {
        self.tasks()?.into_iter().find(|t| t.id == id).ok_or_else(|| Error::NotFound(format!("tâche {id}")))
    }

    /// Crée une tâche : son identifiant et son fichier sont choisis ici.
    pub fn add_task(&mut self, mut t: Task) -> Result<Task> {
        if t.title.trim().is_empty() {
            return Err(Error::Invalid("une tâche a besoin d'un titre".into()));
        }
        t.title = crate::brief::one_line(&t.title);
        if !t.due.is_empty() && date::parse(&t.due).is_none() {
            return Err(Error::Invalid(format!("échéance illisible : {} (AAAA-MM-JJ)", t.due)));
        }
        if let Some(why) = crate::secrets::find(&format!("{}\n{}", t.title, t.body)) {
            return Err(Error::Refused(format!("la tâche contient ce qui ressemble à un secret ({why}) ; rien n'est écrit")));
        }
        t.folder = self.team_folder()?;
        let taken: HashSet<String> = self.tasks()?.into_iter().map(|t| t.id).collect();
        while t.id.is_empty() || taken.contains(&t.id) {
            t.id = short_id();
        }
        if t.space.is_empty() {
            t.space = self.space_of(&t.project);
        }
        t.path = format!("tasks/{}/{}-{}.md", &date::iso(date::today())[..4], t.id, slug(&t.title));
        self.write_task(&mut t)?;
        Ok(t)
    }

    /// Enregistre une tâche. Le fichier et l'index changent tout de suite ; le commit est fait pour plusieurs
    /// changements à la fois (par la synchronisation, [`Memory::commit_tasks`]) : un par changement d'état remplirait
    /// le dépôt.
    pub fn write_task(&mut self, t: &mut Task) -> Result<()> {
        t.changed = now();
        let bytes = t.note().render().into_bytes();
        self.write_files_uncommitted(&t.folder.clone(), &[(t.path.clone(), Some(bytes))], "cortex")
    }

    /// Change une tâche telle qu'elle est maintenant dans son fichier (un agent a pu l'écrire depuis).
    pub fn edit_task(&mut self, id: &str, f: impl FnOnce(&mut Task)) -> Result<Task> {
        let t = self.task(id)?;
        let raw = self.read_raw(&t.folder, &t.path)?;
        let mut t = Task::parse(&Note::parse(&raw), &t.folder, &t.path);
        f(&mut t);
        self.write_task(&mut t)?;
        Ok(t)
    }

    /// Un seul commit pour les tâches changées depuis le dernier (rien hors d'un dépôt).
    pub fn commit_tasks(&mut self) -> Result<()> {
        let names: Vec<String> = self.folders.iter().filter(|f| f.cfg.write && f.repo.is_some() && f.root.join("tasks").is_dir()).map(|f| f.cfg.name.clone()).collect();
        for n in names {
            self.commit_files(&n, &["tasks".to_string()], "tasks : suivi (cortex)")?;
        }
        Ok(())
    }

    /// Règle les conflits git des tâches qu'on peut régler sans personne : le même texte, un état différent (le plus
    /// récent l'emporte). Rend le nombre de ceux qui restent (« À relire »).
    pub(crate) fn settle_tasks(&mut self, folder: &str, conflicts: &[crate::git::Conflict]) -> Result<usize> {
        let mut left = 0;
        for c in conflicts {
            let merged = match (&c.ours, &c.theirs) {
                (Some(a), Some(b)) if c.path.contains("tasks/") => merge(a, b),
                _ => None,
            };
            match merged {
                Some(text) => {
                    self.resolve_conflict(folder, &c.path, Some(&text))?;
                }
                None => left += 1,
            }
        }
        Ok(left)
    }

    /// Le fichier d'une tâche ou d'un rôle, sur le disque.
    pub fn file_of(&self, folder: &str, path: &str) -> Option<std::path::PathBuf> {
        self.folders.iter().find(|f| f.cfg.name == folder).map(|f| from_slash(&f.root, path))
    }
}

/// Deux versions d'une tâche : la plus récente, si leurs textes se suivent (l'un est l'autre, avec une fin de plus).
pub fn merge(a: &str, b: &str) -> Option<String> {
    let (na, nb) = (Note::parse(a), Note::parse(b));
    if na.front.text("type") != "task" || nb.front.text("type") != "task" {
        return None;
    }
    let (ta, tb) = (Task::parse(&na, "", ""), Task::parse(&nb, "", ""));
    let (mut new, old) = if ta.changed >= tb.changed { (ta, tb) } else { (tb, ta) };
    if old.body.starts_with(&new.body) {
        new.body = old.body.clone();
    } else if !new.body.starts_with(&old.body) {
        return None;
    }
    for s in &old.sessions {
        if !new.sessions.contains(s) {
            new.sessions.push(s.clone());
        }
    }
    Some(new.note().render())
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{Config, Places, Query};

    fn memory(name: &str) -> (std::path::PathBuf, Memory) {
        let root = std::env::temp_dir().join(format!("cortex-team-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let places = Places::under(&root);
        let config = Config::default_for(&places);
        (root, Memory::open(places, config).unwrap())
    }

    #[test]
    fn a_role_of_ours_replaces_the_first_one() {
        let (root, mut m) = memory("roles");
        let roles = m.roles();
        assert_eq!(roles.len(), 10);
        assert!(roles.iter().all(|r| r.file.is_none() && !r.body.is_empty()));
        let mut dev = m.role("developer").unwrap();
        assert_eq!(dev.tools, Tools::Build);
        dev.body = "Tu codes en assembleur.".into();
        dev.tools = Tools::Edit;
        m.save_role(&dev).unwrap();
        let again = m.role("developer").unwrap();
        assert_eq!((again.body.as_str(), again.tools), ("Tu codes en assembleur.", Tools::Edit));
        assert!(again.file.is_some());
        m.reset_role("developer").unwrap();
        assert_eq!(m.role("developer").unwrap().tools, Tools::Build);
        assert!(m.save_role(&Role { id: "../x".into(), ..Default::default() }).is_err());
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn who_reads_mail_has_nothing_else() {
        let n = Note::parse("---\ntype: role\ntitle: X\ntools: build\nweb: yes\ncommands: [curl]\noffice: [mail, root]\n---\nx\n");
        let r = Role::parse("x", &n);
        assert_eq!((r.tools, r.web, r.commands.len(), r.office), (Tools::None, false, 0, vec!["mail".to_string()]));
        assert_eq!(Tools::from_text("admin"), Tools::Read);
    }

    #[test]
    fn workflows_hold_together() {
        let (root, m) = memory("workflows");
        let (roles, flows) = (m.roles(), m.workflows());
        assert_eq!(flows.len(), 3);
        for w in &flows {
            assert_eq!(w.problem(&roles), None);
            assert!(w.phases.iter().any(|p| p.tasks));
        }
        let p = flows.iter().find(|w| w.id == "project").unwrap();
        assert_eq!(p.phases.iter().filter(|p| p.stops()).map(|p| p.title.as_str()).collect::<Vec<_>>(), ["Cadrage", "Livraison"]);
        let own = Workflow::parse("x", &Note::parse("## A\n- role: tester\n- accept: tester\n"));
        assert!(own.problem(&roles).unwrap().contains("son propre travail"));
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn tasks_are_files_and_not_knowledge() {
        let (root, mut m) = memory("tasks");
        let t = m.add_task(Task { title: "Export PDF dans Notes".into(), body: "Un export zibeline.".into(), project: "korin".into(), ..Default::default() }).unwrap();
        assert_eq!(t.space, "dev");
        assert!(t.path.ends_with("-export-pdf-dans-notes.md"), "{}", t.path);
        m.edit_task(&t.id, |t| {
            t.state = State::Review;
            t.log("developer", "fait\nessais verts");
        })
        .unwrap();
        let back = m.task(&t.id).unwrap();
        assert_eq!((back.state, back.request()), (State::Review, "Un export zibeline."));
        assert!(back.journal().contains("(developer) : fait"));
        // ni les recherches, ni les listes, ni le briefing ; par son type, oui
        let mut q = Query::new("zibeline", Viewer::User);
        assert!(m.search(&q).unwrap().is_empty());
        q.kind = Some("task".into());
        assert_eq!(m.search(&q).unwrap().len(), 1);
        assert!(m.list(&Viewer::User, "").unwrap().is_empty());
        // un agent ne la lit pas par memory_read
        assert!(m.read(&t.id, None, &Viewer::agent("claude-code")).is_err());
        assert!(m.add_task(Task { title: "x".into(), due: "demain".into(), ..Default::default() }).is_err());
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn the_latest_state_wins_but_not_the_text() {
        let base = Task { id: "ab".into(), title: "T".into(), body: "Demande.".into(), ..Default::default() };
        let a = Task { state: State::Doing, changed: 10, sessions: vec!["1".into()], ..base.clone() };
        let b = Task { state: State::Done, changed: 20, sessions: vec!["2".into()], body: "Demande.\n\n## Journal\n- fait".into(), ..base.clone() };
        let m = Task::parse(&Note::parse(&merge(&a.note().render(), &b.note().render()).unwrap()), "", "");
        assert_eq!((m.state, m.sessions.len()), (State::Done, 2));
        assert!(m.body.contains("fait"));
        let c = Task { changed: 30, body: "Autre demande.".into(), ..base };
        assert!(merge(&c.note().render(), &b.note().render()).is_none());
    }
}
