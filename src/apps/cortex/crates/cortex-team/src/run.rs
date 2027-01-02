//! Le coordinateur d'un projet confié à l'équipe (`cortex run`, docs/etude/CORTEX-EQUIPE.md §4.1). Sans modèle à lui : il
//! suit le déroulement, lance les séances des rôles l'une après l'autre, porte leurs questions et leurs verdicts, fait les
//! commits et les fusions, tient les plafonds. Tout ce qu'il sait est dans les fichiers (store.rs), écrit avant et après
//! chaque tour : arrêté n'importe quand, il reprend au tour interrompu.

use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use cortex_agents::envelope::{self, Envelope, Level};
use cortex_agents::prep::{self, Plan, System, MEMORY_TOOLS};
use cortex_agents::{Agent, Event, ToolStatus};
use cortex_core::team::{now, Role, State, Task, Tools};
use cortex_core::{BriefRequest, Memory, Note};
use serde_json::{json, Value};

use crate::mcp::{self, list, s, CallError, Who};
use crate::pipe::Desk;
use crate::store::{Call, Entry, Job, Limits, Order, PhaseState, Run, Stage, Status, Store, Used};
use crate::tree::{self, Tree};
use crate::{prompts, wall};

/// Un tour d'agent ne dure pas plus que ça : au-delà, il tourne en rond ou il est bloqué.
const TURN_MAX: Duration = Duration::from_secs(90 * 60);
/// Les allers-retours d'un tour.
const TURN_STEPS: u32 = 200;
/// Après tant de refus, le Chef de projet tranche ; après tant d'autres, l'utilisateur.
const REFUSALS_LEAD: u32 = 3;
const REFUSALS_USER: u32 = 5;
/// Questions d'un travail à un même rôle ; au-delà, le Chef de projet tranche.
const ASKS: u32 = 3;
/// Quota atteint sans date de retour : on réessaie après.
const QUOTA_RETRY: i64 = 30 * 60;
const LEAD: &str = "lead";
/// Un livrable.
const FILE_MAX: usize = 1 << 20;
const IMAGE_MAX: u64 = 8 << 20;

/// Ce qu'on demande pour confier un travail.
#[derive(Clone, Debug, Default)]
pub struct NewRun {
    pub title: String,
    pub request: String,
    pub size: String,
    pub repo: PathBuf,
    pub commands: Option<Vec<String>>,
    pub limits: Option<Limits>,
    pub unconfined: bool,
}

/// Prépare un projet : sa fiche, son dossier de livrables, sa branche. Rien ne tourne encore.
pub fn create(mem: &mut Memory, store: &Store, sys: &System, req: &NewRun) -> Result<Run, String> {
    if req.request.trim().is_empty() {
        return Err("la demande est vide".into());
    }
    if let Some(why) = cortex_core::secrets::find(&req.request) {
        return Err(format!("la demande contient ce qui ressemble à un secret ({why}) : il irait à l'agent et dans la mémoire"));
    }
    let roles = mem.roles();
    let flow = mem.workflows().into_iter().find(|w| w.id == req.size).ok_or_else(|| format!("pas de déroulement « {} »", req.size))?;
    if let Some(p) = flow.problem(&roles) {
        return Err(p);
    }
    let used: Vec<&Role> = roles
        .iter()
        .filter(|r| r.id == LEAD || flow.phases.iter().any(|p| p.role == r.id || p.accept.contains(&r.id)))
        .collect();
    if !used.iter().any(|r| r.id == LEAD) {
        return Err("il faut un Chef de projet (rôle « lead »)".into());
    }
    for r in &used {
        usable(r)?;
    }
    if !wall::ready(sys) && !req.unconfined {
        return Err(wall::WHY.into());
    }
    let repo = tree::repo_of(&req.repo)?;
    let (on, sha) = tree::head(&repo)?;
    let from = if on == "HEAD" { sha } else { on };
    let project = mem
        .project_for(&repo, &cortex_core::Viewer::User)
        .ok()
        .flatten()
        .and_then(|(m, _)| m.path.split('/').nth(1).map(str::to_string))
        .unwrap_or_default();
    let space = mem.space_of(&project);
    let commands = req.commands.clone().unwrap_or_else(|| mem.spaces().into_iter().find(|s| s.id == space).map(|s| s.commands).unwrap_or_default());
    if let Some(c) = commands.iter().find(|c| !envelope::safe_command(c)) {
        return Err(format!("commande permise illisible : « {c} » (le début de la ligne seulement, sans *, guillemets, ; ni |)"));
    }
    let title = if req.title.trim().is_empty() { short(&req.request, 60) } else { req.title.trim().to_string() };
    let t = now();
    let id = cortex_agents::new_id()[..8].to_string();
    let run = Run {
        work: format!("work/{}/{id}-{}", &cortex_core::date::iso(cortex_core::date::today())[..4], cortex_core::note::slug(&title)),
        folder: mem.team_folder().map_err(|e| e.to_string())?,
        branch: format!("cortex/{id}"),
        phases: flow
            .phases
            .iter()
            .map(|p| PhaseState {
                title: p.title.clone(),
                role: p.role.clone(),
                deliver: p.deliver.clone(),
                accept: p.accept.clone(),
                tasks: p.tasks,
                text: p.text.clone(),
                state: "todo".into(),
            })
            .collect(),
        limits: req.limits.clone().unwrap_or_else(|| Limits::of(&req.size)),
        id,
        title,
        request: req.request.trim().to_string(),
        size: req.size.clone(),
        space,
        project,
        repo,
        from,
        commands,
        unconfined: req.unconfined,
        created: t,
        updated: t,
        next: 1,
        ..Default::default()
    };
    store.save(&run)?;
    Ok(run)
}

/// Ce rôle peut travailler sans personne.
fn usable(r: &Role) -> Result<(), String> {
    let a = prep::agent(&r.engine).ok_or_else(|| format!("rôle {} : moteur inconnu « {} »", r.title, r.engine))?;
    if !envelope::proven(a.engine) {
        return Err(format!("rôle {} : on ne sait pas limiter {} à coup sûr ; dans une équipe, prenez Claude Code", r.title, a.label));
    }
    if !prep::agents().iter().any(|x| x.id == a.id) {
        return Err(format!("rôle {} : {} n'existe pas sur cette machine", r.title, a.label));
    }
    Ok(())
}

fn short(text: &str, max: usize) -> String {
    let l = cortex_core::brief::one_line(text);
    if l.chars().count() <= max { l } else { l.chars().take(max).collect::<String>().trim_end().to_string() + "…" }
}

/// Ce qu'un tour a fait par ses outils.
#[derive(Default)]
struct Effects {
    asks: Vec<(String, String, u64)>,
    calls: Vec<Call>,
    verdict: Option<(bool, String)>,
    delivered: Vec<String>,
    added: Vec<String>,
}

/// La fin d'un tour.
struct Turn {
    text: String,
    fx: Effects,
}

/// Ce qui arrête tout.
enum Halt {
    /// pause demandée
    Paused,
    Quota(i64),
    /// un plafond
    Limit(String),
    Trouble(String),
    /// la séance à reprendre n'existe plus (l'agent a été tué avant de l'écrire) : le pas est refait à neuf
    Lost,
}

type Res<T> = Result<T, Halt>;

impl From<String> for Halt {
    fn from(e: String) -> Halt {
        Halt::Trouble(e)
    }
}

/// Qui parle, et avec quoi.
struct Speaker<'a> {
    role: &'a Role,
    job: Option<&'a Job>,
    cwd: PathBuf,
    /// la branche est à lui
    writes: bool,
    /// lancer des commandes
    builds: bool,
    resume: Option<String>,
    /// peut poser des questions aux autres
    asks: bool,
    /// peut appeler l'utilisateur
    calls: bool,
    /// le diff à montrer
    tree: Option<&'a Tree>,
}

pub struct Coordinator {
    desk: mcp::Server,
    store: Store,
    sys: System,
    /// la commande cortex (l'agent la lance pour ses outils)
    cortex: String,
    pub run: Run,
    roles: Vec<Role>,
    beat: Instant,
    /// un ordre de pause est arrivé pendant un tour
    pause: bool,
    /// ce que l'utilisateur a dit, à porter au Chef de projet
    said: Vec<String>,
    log: bool,
}

impl Coordinator {
    pub fn open(mem: Memory, store: Store, sys: System, cortex: String, id: &str, log: bool) -> Result<Coordinator, String> {
        let run = store.load(id)?;
        let roles = mem.roles();
        let who = Who { agent: Some("claude-code".into()), ..Default::default() };
        Ok(Coordinator { desk: mcp::Server::new(mem, who), store, sys, cortex, run, roles, beat: Instant::now(), pause: false, said: Vec::new(), log })
    }

    /// Travaille jusqu'à la fin, une pause, ou (`once`) jusqu'à ce qu'il n'y ait plus rien à faire sans l'utilisateur.
    pub fn work(&mut self, once: bool) -> Result<Status, String> {
        if self.store.alive(&self.run.id) {
            return Err(format!("le projet {} est déjà mené par un autre cortex run", self.run.id));
        }
        if matches!(self.run.status, Status::Done | Status::Dropped) {
            return Ok(self.run.status);
        }
        if !wall::ready(&self.sys) && !self.run.unconfined {
            return Err(wall::WHY.into());
        }
        self.store.beat(&self.run.id);
        self.run.status = Status::Running;
        self.run.reason.clear();
        let r = self.steps(once);
        self.run.now.clear();
        let saved = self.save();
        self.store.rest(&self.run.id);
        let _ = self.desk.memory().commit_tasks();
        r?;
        saved?;
        Ok(self.run.status)
    }

    fn steps(&mut self, once: bool) -> Result<(), String> {
        loop {
            self.orders()?;
            if self.pause {
                self.pause = false;
                return self.stop(Status::Paused, "arrêté à ta demande");
            }
            if let (Status::Quota, Some(t)) = (self.run.status, self.run.until) {
                if now() < t {
                    if once {
                        return Ok(());
                    }
                    self.sleep(Duration::from_secs(5));
                    continue;
                }
                self.run.until = None;
                self.run.reason.clear();
            }
            self.run.status = Status::Running;
            let r = self.step();
            self.run.now.clear();
            match r {
                Ok(true) => self.save()?,
                Ok(false) if self.run.status == Status::Done => return Ok(()),
                Ok(false) => {
                    if self.run.status != Status::Waiting {
                        self.run.status = Status::Waiting;
                        self.save()?;
                    }
                    if once && !self.store.has_orders(&self.run.id) {
                        return Ok(());
                    }
                    self.sleep(Duration::from_millis(700));
                }
                Err(Halt::Paused | Halt::Lost) => self.save()?,
                Err(Halt::Quota(t)) => {
                    self.run.status = Status::Quota;
                    self.run.until = Some(t);
                    self.run.reason = "le quota de l'abonnement est atteint".into();
                    self.note(&format!("Le quota est atteint : reprise vers {}.", clock(t)), "")?;
                    self.save()?;
                }
                Err(Halt::Limit(what)) => {
                    if !self.run.calls.iter().any(|c| c.kind == "limit") {
                        let text = format!("Le plafond est atteint ({what}). Continuer, avec la moitié en plus ?");
                        self.call(Call { from: "cortex".into(), kind: "limit".into(), text, choices: vec!["Continuer".into(), "Arrêter là".into()], ..Default::default() })?;
                    }
                    self.run.status = Status::Waiting;
                    self.save()?;
                    if once && !self.store.has_orders(&self.run.id) {
                        return Ok(());
                    }
                    self.sleep(Duration::from_millis(700));
                }
                Err(Halt::Trouble(e)) => return self.stop(Status::Paused, &e),
            }
        }
    }

    fn stop(&mut self, st: Status, why: &str) -> Result<(), String> {
        self.run.status = st;
        self.run.reason = why.to_string();
        self.note(&format!("Le projet est arrêté : {why}."), "")?;
        self.save()
    }

    fn sleep(&mut self, d: Duration) {
        self.pulse();
        std::thread::sleep(d);
    }

    fn pulse(&mut self) {
        if self.beat.elapsed() > Duration::from_secs(4) {
            self.store.beat(&self.run.id);
            self.beat = Instant::now();
        }
    }

    fn save(&mut self) -> Result<(), String> {
        self.run.updated = now();
        self.store.save(&self.run)
    }

    fn say(&self, text: &str) {
        if self.log {
            eprintln!("{} {text}", clock(now()));
        }
    }

    // ---- le fil ------------------------------------------------------------------------------------------------

    fn entry(&mut self, mut e: Entry) -> Result<u64, String> {
        e.n = self.run.next;
        e.at = now();
        self.run.next += 1;
        self.say(&format!("[{}] {}{} : {}", e.kind, e.from, if e.to.is_empty() { String::new() } else { format!(" → {}", e.to) }, short(&e.text, 140)));
        self.store.append(&self.run.id, &e)?;
        Ok(e.n)
    }

    fn note(&mut self, text: &str, job: &str) -> Result<u64, String> {
        self.entry(Entry { from: "cortex".into(), kind: "note".into(), text: text.into(), job: job.into(), ..Default::default() })
    }

    /// Appelle l'utilisateur.
    fn call(&mut self, mut c: Call) -> Result<u64, String> {
        let n = self.entry(Entry { from: c.from.clone(), to: "user".into(), kind: "call".into(), text: c.text.clone(), job: c.job.clone(), ..Default::default() })?;
        c.n = n;
        c.at = now();
        if let Some(j) = self.run.jobs.iter_mut().find(|j| j.id == c.job) {
            j.calls.push(n);
        }
        self.run.calls.push(c);
        self.save()?;
        Ok(n)
    }

    // ---- les ordres de l'utilisateur -----------------------------------------------------------------------------

    fn orders(&mut self) -> Result<(), String> {
        for o in self.store.take_orders(&self.run.id) {
            match o {
                Order::Pause => self.pause = true,
                Order::Resume => {
                    self.pause = false;
                    self.run.until = self.run.until.map(|_| 0);
                }
                Order::Limits { limits } => self.run.limits = limits,
                Order::Say { text } => {
                    self.entry(Entry { from: "user".into(), kind: "post".into(), text: text.clone(), ..Default::default() })?;
                    self.said.push(text);
                }
                Order::Answer { call, text, ok } => self.answered(call, &text, ok)?,
            }
            self.save()?;
        }
        Ok(())
    }

    fn answered(&mut self, n: u64, text: &str, ok: bool) -> Result<(), String> {
        let Some(i) = self.run.calls.iter().position(|c| c.n == n) else { return Ok(()) };
        let c = self.run.calls.remove(i);
        let shown = if text.trim().is_empty() { if ok { "D'accord." } else { "Non." } } else { text.trim() };
        self.entry(Entry { from: "user".into(), to: c.from.clone(), kind: "answer".into(), text: shown.into(), re: Some(n), job: c.job.clone(), ..Default::default() })?;
        if c.kind == "limit" {
            if ok {
                let l = &mut self.run.limits;
                l.turns += l.turns.div_ceil(2);
                l.hours *= 1.5;
                l.cost *= 1.5;
            } else {
                self.pause = true;
            }
            return Ok(());
        }
        let Some(j) = self.run.jobs.iter_mut().find(|j| j.id == c.job) else { return Ok(()) };
        j.calls.retain(|x| *x != n);
        match c.kind.as_str() {
            "approve" if ok => {
                j.judge += 1;
                j.stage = Stage::Accept;
                if !text.trim().is_empty() {
                    self.said.push(format!("(en acceptant « {} ») {}", c.text, text.trim()));
                }
            }
            "approve" => {
                j.refused += 1;
                j.stage = Stage::Do;
                j.judge = 0;
                j.say = prompts::refused("L'utilisateur", shown);
            }
            _ => {
                let line = format!("Tu avais demandé à l'utilisateur :\n\n{}\n\nIl répond :\n\n{}", prompts::quote(&c.text), prompts::quote(shown));
                j.say = if j.say.is_empty() || j.stage != Stage::Do { line } else { format!("{}\n\n{line}", j.say) };
                j.stage = Stage::Do;
                j.judge = 0;
                j.idle = 0;
            }
        }
        Ok(())
    }

    // ---- le déroulement ------------------------------------------------------------------------------------------

    fn role(&self, id: &str) -> Res<Role> {
        self.roles.iter().find(|r| r.id == id).cloned().ok_or_else(|| Halt::Trouble(format!("il n'y a plus de rôle « {id} »")))
    }

    fn title(&self, id: &str) -> String {
        self.roles.iter().find(|r| r.id == id).map_or_else(|| id.to_string(), |r| r.title.clone())
    }

    /// Les tâches du projet confié.
    fn tasks(&mut self) -> Res<Vec<Task>> {
        let id = self.run.id.clone();
        let m = self.desk.memory();
        m.refresh().map_err(|e| e.to_string())?;
        Ok(m.tasks().map_err(|e| e.to_string())?.into_iter().filter(|t| t.run == id).collect())
    }

    /// Un pas. Ok(false) : rien à faire sans l'utilisateur (ou tout est fini).
    fn step(&mut self) -> Res<bool> {
        if self.run.tree.is_none() {
            let path = self.store.desk().join("trees").join(&self.run.id).join("project");
            self.run.tree = Some(tree::create(&self.run.repo, &path, &self.run.branch, &self.run.from)?);
            self.note(&format!("Le travail se fait sur la branche {}, à part de la tienne.", self.run.branch), "")?;
            return Ok(true);
        }
        if let Some(text) = self.said.first().cloned() {
            let lead = self.role(LEAD)?;
            let t = self.team_turn(&lead, None, &prompts::said(&text), true)?;
            self.said.remove(0);
            self.entry(Entry { from: LEAD.into(), to: "user".into(), kind: "answer".into(), text: t.text.clone(), ..Default::default() })?;
            for c in t.fx.calls {
                self.call(c)?;
            }
            return Ok(true);
        }
        let Some(p) = self.run.phases.get(self.run.at).cloned() else { return self.finish() };
        if p.state != "doing" {
            self.run.phases[self.run.at].state = "doing".into();
            self.note(&format!("Phase « {} » : {}.", p.title, self.title(&p.role)), "")?;
        }
        if p.tasks {
            return self.build(&p);
        }
        let id = format!("p{}", self.run.at);
        if !self.run.jobs.iter().any(|j| j.id == id) {
            self.run.jobs.push(Job { id: id.clone(), title: p.title.clone(), role: p.role.clone(), deliver: p.deliver.clone(), accept: p.accept.clone(), ..Default::default() });
        }
        let i = self.run.jobs.iter().position(|j| j.id == id).unwrap_or(0);
        if self.run.jobs[i].stage == Stage::Done {
            return self.next_phase();
        }
        self.advance(i, &p)
    }

    fn next_phase(&mut self) -> Res<bool> {
        self.run.phases[self.run.at].state = "done".into();
        // des tâches ajoutées après la réalisation (un défaut de la recette) : on y revient, puis on refait la suite
        let build = self.run.phases.iter().position(|p| p.tasks);
        if let Some(b) = build.filter(|b| *b < self.run.at) {
            if self.tasks()?.iter().any(|t| t.state.open()) {
                self.run.loops += 1;
                if self.run.loops > 3 {
                    self.run.loops = 0;
                    let text = "La recette trouve encore des défauts après trois corrections. Regarde le rapport : on continue ?".to_string();
                    let c = Call { from: "cortex".into(), kind: "limit".into(), text, choices: vec!["Continuer".into(), "Arrêter là".into()], files: vec!["test-report.md".into()], ..Default::default() };
                    self.call(c)?;
                }
                for p in &mut self.run.phases[b..] {
                    p.state = "todo".into();
                }
                let at = b;
                self.run.jobs.retain(|j| j.task || j.id.strip_prefix('p').and_then(|n| n.parse::<usize>().ok()).is_none_or(|n| n < at));
                self.run.at = b;
                return Ok(true);
            }
        }
        self.run.at += 1;
        Ok(true)
    }

    fn finish(&mut self) -> Res<bool> {
        self.run.status = Status::Done;
        let text = format!(
            "C'est fini : {} tour{}, {}. Le travail est sur la branche {} ; rien n'a été fusionné ni envoyé.",
            self.run.used.turns,
            if self.run.used.turns > 1 { "s" } else { "" },
            used_text(&self.run.used),
            self.run.branch
        );
        self.note(&text, "")?;
        Ok(false)
    }

    /// La réalisation : une tâche à la fois, la première qui n'attend ni une autre ni l'utilisateur.
    fn build(&mut self, p: &PhaseState) -> Res<bool> {
        let mut tasks = self.tasks()?;
        if tasks.is_empty() {
            // (une correction : la demande est la tâche)
            let t = Task {
                title: self.run.title.clone(),
                body: self.run.request.clone(),
                project: self.run.project.clone(),
                space: self.run.space.clone(),
                role: p.role.clone(),
                run: self.run.id.clone(),
                author: "@user".into(),
                ..Default::default()
            };
            tasks.push(self.desk.memory().add_task(t).map_err(|e| e.to_string())?);
        }
        // (l'ordre de création, pas celui des échéances)
        tasks.sort_by_key(|t| self.run.jobs.iter().position(|j| j.id == t.id).unwrap_or(usize::MAX));
        for t in &tasks {
            if t.state.open() && !self.run.jobs.iter().any(|j| j.id == t.id) {
                let role = if self.roles.iter().any(|r| r.id == t.role) { t.role.clone() } else { p.role.clone() };
                let accept = p.accept.iter().filter(|a| **a != role).cloned().collect();
                self.run.jobs.push(Job { id: t.id.clone(), title: t.title.clone(), role, accept, task: true, ..Default::default() });
            }
        }
        let open = |id: &str| tasks.iter().any(|t| t.id == id && t.state.open());
        let mut left = false;
        for t in tasks.iter().filter(|t| t.state.open()) {
            left = true;
            let Some(i) = self.run.jobs.iter().position(|j| j.id == t.id) else { continue };
            let j = &self.run.jobs[i];
            // (une dépendance vers une tâche qui n'existe pas n'attend rien)
            if !j.calls.is_empty() || t.after.iter().any(|a| *a != t.id && open(a)) {
                continue;
            }
            return self.advance(i, p);
        }
        if !left {
            return self.next_phase();
        }
        if self.run.jobs.iter().all(|j| !j.task || j.calls.is_empty()) {
            return Err(Halt::Trouble("les tâches qui restent s'attendent l'une l'autre : corrige « after: » dans l'une d'elles".into()));
        }
        Ok(false)
    }

    /// Fait avancer un travail d'un tour.
    fn advance(&mut self, i: usize, p: &PhaseState) -> Res<bool> {
        if !self.run.jobs[i].calls.is_empty() {
            return Ok(false);
        }
        match self.run.jobs[i].stage {
            Stage::Do => self.author(i, p),
            Stage::Accept => self.accept(i, p),
            Stage::Merge => self.merge(i),
            Stage::Done => Ok(true),
        }
    }

    fn set_task(&mut self, job: &Job, state: State, by: &str, note: &str) -> Res<()> {
        if !job.task {
            return Ok(());
        }
        let branch = job.tree.as_ref().map(|t| t.branch.clone()).unwrap_or_default();
        let repo = self.run.repo.to_string_lossy().into_owned();
        self.desk
            .memory()
            .edit_task(&job.id, |t| {
                if t.state.open() {
                    t.state = state;
                }
                if !branch.is_empty() {
                    t.branch = branch;
                    t.repo = repo;
                }
                if !note.is_empty() {
                    t.log(by, &short(note, 400));
                }
            })
            .map_err(|e| Halt::Trouble(e.to_string()))?;
        Ok(())
    }

    /// L'auteur travaille.
    fn author(&mut self, i: usize, p: &PhaseState) -> Res<bool> {
        let mut job = self.run.jobs[i].clone();
        let role = self.role(&job.role)?;
        if job.task && job.tree.is_none() {
            let path = self.store.desk().join("trees").join(&self.run.id).join(&job.id);
            let from = self.run.branch.clone();
            job.tree = Some(tree::create(&self.run.repo, &path, &format!("{}-{}", self.run.branch, job.id), &from)?);
            self.run.jobs[i] = job.clone();
            self.save()?;
        }
        self.set_task(&job, State::Doing, "", "")?;
        let files = self.files();
        let mut prompt = job.say.clone();
        if prompt.is_empty() || !job.sessions.contains_key(&role.id) {
            // (une suite sans la séance d'avant : il faut redire la demande)
            let start = if job.task {
                let t = self.desk.memory().task(&job.id).map_err(|e| e.to_string())?;
                prompts::task(&self.run, &t, &files, &p.text)
            } else {
                prompts::phase(&self.run, p, &files)
            };
            prompt = if prompt.is_empty() { start } else { format!("{start}\n\nTu as déjà commencé ce travail dans une séance perdue. La suite :\n\n{prompt}") };
        }
        self.run.now = format!("{} : {}", role.title, job.title);
        let writes = job.tree.is_some() || role.tools == Tools::Edit;
        let t = self.turn(
            Speaker {
                role: &role,
                job: Some(&job),
                cwd: self.cwd(&job),
                writes,
                builds: true,
                resume: job.sessions.get(&role.id).cloned(),
                asks: true,
                calls: true,
                tree: job.tree.as_ref().or(self.run.tree.as_ref()).cloned().as_ref(),
            },
            &prompt,
        )?;
        let job = &mut self.run.jobs[i];
        job.say.clear();
        job.report = t.text.clone();
        let (id, title) = (job.id.clone(), job.title.clone());
        // ses changements
        let tree = self.run.jobs[i].tree.clone().or_else(|| self.run.tree.clone());
        if let Some(tr) = &tree {
            if writes {
                tr.commit(&format!("{title}\n\nProjet « {} » ({}), par {}.", self.run.title, self.run.id, role.title))?;
            } else if tr.set_aside(&self.store.dir(&self.run.id).join("aside").join(format!("{id}-{}.patch", self.run.used.turns)))? {
                self.note(&format!("{} a laissé des fichiers dans la branche : mis de côté.", role.title), &id)?;
            }
        }
        self.entry(Entry { from: role.id.clone(), kind: "post".into(), text: t.text.clone(), job: id.clone(), ..Default::default() })?;
        if self.questions(i, &role, t.fx.asks, t.fx.calls)? {
            return Ok(true);
        }
        // ce qui manque
        let have = self.files();
        let missing: Vec<String> =
            self.run.jobs[i].deliver.iter().filter(|d| !have.iter().any(|f| f == *d || d.ends_with('/') && f.starts_with(d.as_str()))).cloned().collect();
        let marks = tree.as_ref().filter(|_| writes).map(|t| t.conflicts()).unwrap_or_default();
        let job = &mut self.run.jobs[i];
        let never = job.task && tree.as_ref().is_some_and(|t| t.diff(None).is_ok_and(|d| d.files.is_empty()));
        let again = if !missing.is_empty() {
            Some(format!("Il manque encore : {}. Rends-le avec team_deliver.", missing.join(", ")))
        } else if !marks.is_empty() {
            Some(format!("Il reste des marques de conflit dans : {}. Règle-les.", marks.join(", ")))
        } else if never {
            Some("Aucun fichier n'a changé. Fais ce que la tâche demande ; si rien n'est à changer, appelle team_escalate et dis pourquoi.".to_string())
        } else {
            None
        };
        if let Some(a) = again {
            job.idle += 1;
            job.say = a.clone();
            if job.idle >= 3 {
                let text = format!("{} n'avance plus sur « {title} ». {a}\n\nSon dernier compte rendu : {}", role.title, short(&t.text, 600));
                self.call(Call { from: "cortex".into(), job: id, kind: "blocked".into(), text, ..Default::default() })?;
            }
            return Ok(true);
        }
        job.idle = 0;
        job.stage = Stage::Accept;
        job.judge = 0;
        let job = job.clone();
        self.set_task(&job, State::Review, &role.id, &t.text)?;
        Ok(true)
    }

    /// Porte les questions d'un travail : les réponses feront son prochain tour. Vrai s'il y en avait.
    fn questions(&mut self, i: usize, from: &Role, asks: Vec<(String, String, u64)>, calls: Vec<Call>) -> Res<bool> {
        if asks.is_empty() && calls.is_empty() {
            return Ok(false);
        }
        let id = self.run.jobs[i].id.clone();
        let mut answers = Vec::new();
        for (to, text, n) in asks {
            let count = {
                let c = self.run.jobs[i].asked.entry(to.clone()).or_default();
                *c += 1;
                *c
            };
            let settle = count > ASKS && from.id != LEAD;
            let r = self.role(if settle { LEAD } else { &to })?;
            let prompt = prompts::question(&from.title, &text, &self.files(), settle);
            let t = self.team_turn(&r, None, &prompt, false)?;
            self.entry(Entry { from: r.id.clone(), to: from.id.clone(), kind: "answer".into(), text: t.text.clone(), re: Some(n), job: id.clone(), ..Default::default() })?;
            answers.push(format!("{} répond à ta question :\n\n{}", r.title, prompts::quote(&t.text)));
            for c in t.fx.calls {
                self.call(Call { job: id.clone(), ..c })?;
            }
        }
        for c in calls {
            // un appel passe d'abord par le Chef de projet
            if from.id == LEAD {
                self.call(Call { job: id.clone(), ..c })?;
                continue;
            }
            let lead = self.role(LEAD)?;
            let t = self.team_turn(&lead, None, &prompts::escalation(&from.title, &c.text, &c.advice), true)?;
            if t.fx.calls.is_empty() {
                self.entry(Entry { from: LEAD.into(), to: from.id.clone(), kind: "answer".into(), text: t.text.clone(), job: id.clone(), ..Default::default() })?;
                answers.push(format!("Le Chef de projet répond, sans appeler l'utilisateur :\n\n{}", prompts::quote(&t.text)));
            }
            for c in t.fx.calls {
                self.call(Call { job: id.clone(), ..c })?;
            }
        }
        let job = &mut self.run.jobs[i];
        job.stage = Stage::Do;
        job.judge = 0;
        job.say = answers.join("\n\n");
        let job = job.clone();
        if !job.calls.is_empty() {
            self.set_task(&job, State::Waiting, "cortex", "attend une réponse de l'utilisateur")?;
        }
        Ok(true)
    }

    /// Le suivant de ceux qui acceptent.
    fn accept(&mut self, i: usize, p: &PhaseState) -> Res<bool> {
        let job = self.run.jobs[i].clone();
        let Some(by) = job.accept.get(job.judge).cloned() else {
            self.run.jobs[i].stage = if job.task { Stage::Merge } else { Stage::Done };
            return Ok(true);
        };
        if by == "user" {
            let text = format!("« {} » est prêt. Tu acceptes ?", job.title);
            self.call(Call { from: job.role.clone(), job: job.id.clone(), kind: "approve".into(), text, files: job.deliver.clone(), ..Default::default() })?;
            return Ok(true);
        }
        let role = self.role(&by)?;
        let task = if job.task { Some(self.desk.memory().task(&job.id).map_err(|e| e.to_string())?) } else { None };
        let mut prompt = prompts::judge(&self.run, &job, &self.title(&job.role), task.as_ref(), if job.task { &p.text } else { "" });
        let mut resume = job.sessions.get(&by).cloned();
        self.run.now = format!("{} : {}", role.title, job.title);
        let tree = job.tree.clone().or_else(|| self.run.tree.clone());
        for attempt in 0..2 {
            let t = self.turn(
                Speaker { role: &role, job: Some(&job), cwd: self.cwd(&job), writes: false, builds: job.task, resume: resume.clone(), asks: false, calls: false, tree: tree.as_ref() },
                &prompt,
            )?;
            if let Some(tr) = &tree {
                // un juge ne change rien : ce qu'il a laissé n'a été relu par personne
                if tr.set_aside(&self.store.dir(&self.run.id).join("aside").join(format!("{}-{}.patch", job.id, self.run.used.turns)))? {
                    self.note(&format!("{} a laissé des fichiers dans la branche : mis de côté.", role.title), &job.id)?;
                }
            }
            if let Some((ok, text)) = t.fx.verdict {
                return self.verdict(i, &role, ok, if text.trim().is_empty() { t.text } else { text });
            }
            resume = self.run.jobs[i].sessions.get(&by).cloned();
            prompt = "Tu n'as pas rendu ton avis. Appelle team_verdict maintenant.".into();
            if attempt == 1 {
                // (sans avis, ce n'est pas un oui)
                return self.verdict(i, &role, false, format!("(sans avis rendu) {}", t.text));
            }
        }
        Ok(true)
    }

    fn verdict(&mut self, i: usize, role: &Role, ok: bool, text: String) -> Res<bool> {
        let job = self.run.jobs[i].clone();
        self.entry(Entry { from: role.id.clone(), to: job.role.clone(), kind: "verdict".into(), text: text.clone(), ok: Some(ok), job: job.id.clone(), ..Default::default() })?;
        if ok {
            self.run.jobs[i].judge += 1;
            self.set_task(&job, State::Review, &role.id, &format!("accepté. {text}"))?;
            return Ok(true);
        }
        let n = job.refused + 1;
        let mut say = prompts::refused(&role.title, &text);
        {
            let j = &mut self.run.jobs[i];
            j.refused = n;
            j.judge = 0;
            j.stage = Stage::Do;
        }
        if n == REFUSALS_LEAD && role.id != LEAD && job.role != LEAD {
            let lead = self.role(LEAD)?;
            let q = format!("« {} » a été refusé {n} fois. {} dit : {text}\n\n{} disait : {}", job.title, role.title, self.title(&job.role), job.report);
            let prompt = prompts::question("Cortex", &q, &self.files(), true);
            let t = self.team_turn(&lead, None, &prompt, false)?;
            self.entry(Entry { from: LEAD.into(), to: job.role.clone(), kind: "answer".into(), text: t.text.clone(), job: job.id.clone(), ..Default::default() })?;
            say = format!("{say}\n\nLe Chef de projet tranche :\n\n{}", prompts::quote(&t.text));
        }
        self.run.jobs[i].say = say;
        self.set_task(&job, State::Doing, &role.id, &format!("refusé. {text}"))?;
        if n >= REFUSALS_USER && n % REFUSALS_USER == 0 {
            let text = format!("« {} » a été refusé {n} fois, l'équipe n'y arrive pas. Le dernier avis, de {} : {}", job.title, role.title, short(&text, 600));
            self.call(Call { from: "cortex".into(), job: job.id, kind: "blocked".into(), text, ..Default::default() })?;
        }
        Ok(true)
    }

    /// La branche d'une tâche acceptée va dans celle du projet.
    fn merge(&mut self, i: usize) -> Res<bool> {
        let job = self.run.jobs[i].clone();
        let (Some(t), Some(project)) = (&job.tree, self.run.tree.clone()) else { return Err(Halt::Trouble("la branche de la tâche a disparu".into())) };
        if !project.merge(&t.branch, &format!("{} ({})", job.title, job.id), false)? {
            // une autre tâche a changé les mêmes lignes : l'auteur règle, et c'est relu à nouveau
            t.merge(&project.branch, &format!("Reprend {}", project.branch), true)?;
            let marks = t.conflicts();
            self.note(&format!("« {} » et une autre tâche ont changé les mêmes lignes.", job.title), &job.id)?;
            let j = &mut self.run.jobs[i];
            j.stage = Stage::Do;
            j.judge = 0;
            j.say = format!(
                "Ton travail est accepté, mais une autre tâche a changé les mêmes lignes. La fusion est en cours dans ton dossier : règle les marques de conflit \
(<<<<<<<, >>>>>>>) dans {}, en gardant ce que font les deux, et relance les essais.",
                marks.join(", ")
            );
            return Ok(true);
        }
        if let Err(e) = t.remove(&self.run.repo) {
            self.note(&e, &job.id)?;
        }
        self.run.jobs[i].stage = Stage::Done;
        self.set_task(&job, State::Done, "cortex", &format!("fusionnée dans {}", self.run.branch))?;
        self.note(&format!("« {} » est dans la branche du projet.", job.title), &job.id)?;
        Ok(true)
    }

    fn cwd(&self, job: &Job) -> PathBuf {
        job.tree.as_ref().or(self.run.tree.as_ref()).map(|t| t.path.clone()).unwrap_or_else(|| self.run.repo.clone())
    }

    // ---- les livrables -------------------------------------------------------------------------------------------

    fn work_dir(&mut self) -> Option<PathBuf> {
        let (f, w) = (self.run.folder.clone(), self.run.work.clone());
        self.desk.memory().file_of(&f, &w)
    }

    /// Les livrables, par leur nom.
    fn files(&mut self) -> Vec<String> {
        self.work_dir().map(|d| files_under(&d)).unwrap_or_default()
    }

    fn put(&mut self, by: &Role, name: &str, text: &str) -> Result<(), String> {
        let bytes = if name.ends_with(".md") {
            let mut n = Note::parse(text);
            n.front.set_text("type", "deliverable");
            if n.front.text("title").is_empty() {
                let t = n.title(name);
                n.front.set_text("title", &t);
            }
            n.front.set_text("run", &self.run.id);
            n.front.set_text("author", &by.id);
            n.front.set_text("updated", &cortex_core::date::iso(cortex_core::date::today()));
            n.render().into_bytes()
        } else {
            text.as_bytes().to_vec()
        };
        self.put_bytes(by, name, bytes)
    }

    fn put_bytes(&mut self, by: &Role, name: &str, bytes: Vec<u8>) -> Result<(), String> {
        let (f, p) = (self.run.folder.clone(), format!("{}/{name}", self.run.work));
        let msg = format!("work : {} · {name} ({})", self.run.title, by.id);
        self.desk.memory().write_files(&f, &[(p, Some(bytes))], &msg, &by.id).map_err(|e| e.to_string())
    }

    // ---- un tour d'agent -------------------------------------------------------------------------------------------

    /// Un rôle appelé dans la branche du projet, pour répondre ou trancher (ni écriture, ni commande).
    fn team_turn(&mut self, role: &Role, job: Option<&Job>, prompt: &str, calls: bool) -> Res<Turn> {
        self.run.now = format!("{} répond", role.title);
        let tree = self.run.tree.clone();
        let cwd = tree.as_ref().map(|t| t.path.clone()).unwrap_or_else(|| self.run.repo.clone());
        let resume = self.run.sessions.get(&role.id).cloned();
        self.turn(Speaker { role, job, cwd, writes: false, builds: false, resume, asks: false, calls, tree: tree.as_ref() }, prompt)
    }

    fn turn(&mut self, sp: Speaker<'_>, prompt: &str) -> Res<Turn> {
        if let Some(what) = self.run.used.over(&self.run.limits) {
            return Err(Halt::Limit(what));
        }
        let agent = prep::agent(&sp.role.engine).ok_or_else(|| format!("moteur inconnu : {}", sp.role.engine))?;
        let session = cortex_agents::new_id();
        let level = match sp.role.tools {
            Tools::None => Level::None,
            Tools::Build if sp.builds => Level::Build,
            Tools::Edit | Tools::Build if sp.writes => Level::Edit,
            _ => Level::Read,
        };
        let commands: Vec<String> = if level == Level::Build { self.run.commands.iter().chain(&sp.role.commands).cloned().collect() } else { vec![] };
        let tools = self.offer(&sp);
        let env = Envelope {
            level,
            web: sp.role.web,
            commands: commands.clone(),
            own_tree: sp.writes,
            unattended: true,
            max_turns: Some(TURN_STEPS),
            mcp: tools.iter().filter_map(|t| t["name"].as_str()).map(|t| (prep::TEAM_SERVER.to_string(), t.to_string())).collect(),
            closed: false,
        };
        let brief = self
            .desk
            .memory()
            .brief(&BriefRequest { cwd: Some(self.run.repo.clone()), agent: agent.id.into(), local: false, budget: None })
            .map_err(|e| e.to_string())?;
        let rules = prompts::team(&self.run, sp.role, &self.roles, &commands, sp.writes);
        let n = self.run.used.turns + 1;
        let turns = self.store.dir(&self.run.id).join("turns");
        let pipe = self.store.desk().join("desk").join(format!("{}-{n}", self.run.id));
        let desk = Desk::open(&pipe, "Les outils de l'équipe et de la mémoire de l'utilisateur (Cortex).", &tools)?;
        let plan = Plan {
            agent,
            cwd: sp.cwd.clone(),
            session: session.clone(),
            resume: sp.resume.clone(),
            brief: Some(format!("{}\n{rules}\n{}", prompts::role(sp.role), brief.text)),
            brief_file: pipe.join("brief.md"),
            memory_tools: true,
            cortex: self.cortex.clone(),
            model: sp.role.model.clone(),
            envelope: Some(env.clone()),
            mcp_args: vec!["--pipe".into(), pipe.to_string_lossy().into_owned()],
            servers: vec![],
        };
        let mut spec = prep::spec(&plan, &self.sys)?;
        if !self.run.unconfined {
            wall::confine(&mut spec, &self.sys, &self.cortex, &self.store)?;
        }
        self.desk.who = Who { agent: Some(agent.id.into()), local: false, session: Some(session.clone()), role: Some(sp.role.clone()), task: None };
        self.run.used.turns = n;
        self.save()?;
        self.say(&format!("tour {n} : {} ({})", self.run.now, agent.label));
        let start = Instant::now();
        let a = Agent::spawn(spec, None).map_err(|e| format!("{} ne se lance pas : {e}", agent.label))?;
        let mut log = format!("# {n} · {}\n\n{}\n\n", self.run.now, prompts::quote(prompt));
        let r = self.talk(&a, &desk, &sp, &env, prompt, start, &mut log);
        a.stop();
        self.run.used.secs += start.elapsed().as_secs();
        let _ = std::fs::create_dir_all(&turns);
        let _ = std::fs::write(turns.join(format!("{n:04}.md")), &log);
        self.save()?;
        r
    }

    #[allow(clippy::too_many_arguments)]
    fn talk(&mut self, a: &Agent, desk: &Desk, sp: &Speaker<'_>, env: &Envelope, prompt: &str, start: Instant, log: &mut String) -> Res<Turn> {
        let mut fx = Effects::default();
        let mut text = String::new();
        let mut error: Option<String> = None;
        let mut limited: Option<Option<i64>> = None;
        let (mut cost, mut ended) = (0.0, false);
        a.send(prompt, &[])?;
        'turn: loop {
            for e in a.recv_timeout(Duration::from_millis(40)).into_iter().chain(a.poll()) {
                match e {
                    Event::Ready { session, .. } => self.opened(sp, session),
                    Event::Text(t) => text.push_str(&t),
                    Event::Thinking(_) => {}
                    Event::Tool(t) => {
                        if matches!(t.status, ToolStatus::Done | ToolStatus::Failed) {
                            log.push_str(&format!("- {}{}\n", t.title, if t.status == ToolStatus::Failed { format!(" : {}", short(&t.output, 200)) } else { String::new() }));
                            // (ce qui a été dit avant un outil n'est pas le compte rendu)
                            text.clear();
                        }
                    }
                    Event::Permission(p) => {
                        let why = match env.judge(&p) {
                            envelope::Verdict::Deny(m) => m,
                            envelope::Verdict::Ask => "refusé".into(),
                        };
                        log.push_str(&format!("- refusé : {}\n", p.tool.title));
                        let _ = a.answer(&p.request, envelope::refusal(&p).unwrap_or("deny"), Some(&why));
                    }
                    Event::TurnEnd { usage, .. } => {
                        if let Some(u) = usage {
                            self.run.used.input += u.input;
                            self.run.used.output += u.output;
                            cost = u.cost_usd.unwrap_or(0.0);
                        }
                        ended = true;
                        break 'turn;
                    }
                    Event::Limited { until } => limited = Some(until),
                    Event::Error(m) => error = Some(m),
                    Event::Exited { code, tail } => {
                        let last = tail.lines().rev().find(|l| !l.trim().is_empty()).unwrap_or("").to_string();
                        error.get_or_insert(format!("l'agent s'est arrêté (code {}) {last}", code.map_or("?".into(), |c| c.to_string())));
                        break 'turn;
                    }
                }
            }
            for (id, name, args) in desk.take() {
                let r = self.tool(sp, &mut fx, &name, &args);
                desk.reply(&id, r);
            }
            self.pulse();
            self.orders()?;
            if self.pause {
                // (le tour sera refait : ce que l'agent a écrit reste dans sa branche)
                return Err(Halt::Paused);
            }
            if start.elapsed() > TURN_MAX {
                error = Some(format!("le tour a duré plus de {} min : arrêté", TURN_MAX.as_secs() / 60));
                break;
            }
        }
        // (un appel d'outil arrivé avec la fin du tour)
        for (id, name, args) in desk.take() {
            let r = self.tool(sp, &mut fx, &name, &args);
            desk.reply(&id, r);
        }
        self.run.used.cost += cost;
        let text = text.trim().to_string();
        log.push_str(&format!("\n{text}\n"));
        if let Some(m) = &error {
            log.push_str(&format!("\nErreur : {m}\n"));
            if let Some(id) = sp.resume.as_ref().filter(|_| m.contains("No conversation found") || m.contains("séance introuvable")) {
                self.run.sessions.retain(|_, s| s != id);
                self.run.jobs.iter_mut().for_each(|j| j.sessions.retain(|_, s| s != id));
                return Err(Halt::Lost);
            }
            if limited.is_some() || quota(m) {
                let t = limited.flatten().filter(|t| *t > now()).unwrap_or_else(|| now() + QUOTA_RETRY);
                return Err(Halt::Quota(t));
            }
            // (trop d'allers-retours : ce qui est fait est fait, l'auteur est repris ou jugé là-dessus)
            if !(ended && m.contains("max_turns")) {
                return Err(Halt::Trouble(short(m, 400)));
            }
        }
        Ok(Turn { text, fx })
    }

    /// La séance est ouverte : on saura la reprendre.
    fn opened(&mut self, sp: &Speaker<'_>, session: String) {
        if session.is_empty() {
            return;
        }
        match sp.job {
            Some(j) => {
                if let Some(x) = self.run.jobs.iter_mut().find(|x| x.id == j.id) {
                    x.sessions.insert(sp.role.id.clone(), session.clone());
                }
                // (un juge juge à neuf ; un auteur de la branche du projet peut être interrogé plus tard)
                if !j.task && sp.writes == (sp.role.tools == Tools::Edit) && j.role == sp.role.id {
                    self.run.sessions.insert(sp.role.id.clone(), session);
                }
            }
            None => {
                self.run.sessions.insert(sp.role.id.clone(), session);
            }
        }
        let _ = self.save();
    }

    // ---- les outils de l'équipe --------------------------------------------------------------------------------------

    fn offer(&self, sp: &Speaker<'_>) -> Vec<Value> {
        let all = team_tools();
        let mut v: Vec<Value> = mcp::memory_tools().into_iter().filter(|t| MEMORY_TOOLS.contains(&t["name"].as_str().unwrap_or(""))).collect();
        v.extend(mcp::task_tools().into_iter().filter(|t| t["name"] != "task_update"));
        v.extend(all.into_iter().filter(|t| match t["name"].as_str().unwrap_or("") {
            "team_ask" => sp.asks,
            "team_escalate" => sp.calls,
            "team_verdict" => !sp.asks && sp.job.is_some(),
            "team_deliver" | "team_capture" => sp.asks,
            _ => true,
        }));
        v
    }

    fn tool(&mut self, sp: &Speaker<'_>, fx: &mut Effects, name: &str, args: &Value) -> Result<String, String> {
        if !self.offer(sp).iter().any(|t| t["name"] == name) {
            return Err(format!("{name} n'est pas à toi dans ce tour"));
        }
        let need = |k: &str| s(args, k).ok_or_else(|| format!("{name} : « {k} » manque"));
        let me = sp.role.id.clone();
        let job = sp.job.map(|j| j.id.clone()).unwrap_or_default();
        match name {
            "team_read" => {
                let mut out = format!("Livrables : {}\n", self.files().join(", "));
                if let Some(d) = self.work_dir().and_then(|d| std::fs::read_to_string(d.join("decisions.md")).ok()) {
                    out.push_str(&format!("\n{}\n", Note::parse(&d).body.trim()));
                }
                let t = self.store.thread(&self.run.id);
                out.push_str("\n## Le fil\n\n");
                for e in t.iter().rev().filter(|e| e.kind != "note").take(30).collect::<Vec<_>>().into_iter().rev() {
                    let to = if e.to.is_empty() { String::new() } else { format!(" → {}", e.to) };
                    out.push_str(&format!("- {}{to} ({}) : {}\n", e.from, e.kind, short(&e.text, 500)));
                }
                Ok(out)
            }
            "team_post" => {
                let to = s(args, "to").unwrap_or_default();
                self.entry(Entry { from: me, to, kind: "post".into(), text: need("text")?, job, ..Default::default() })?;
                Ok("dit à l'équipe".into())
            }
            "team_ask" => {
                let (to, text) = (need("to")?, need("question")?);
                if to == "user" {
                    return Err("pour l'utilisateur : team_escalate".into());
                }
                if to == me || !self.roles.iter().any(|r| r.id == to) {
                    let ids: Vec<&str> = self.roles.iter().filter(|r| r.id != me).map(|r| r.id.as_str()).collect();
                    return Err(format!("pas de rôle « {to} » à qui demander. Il y a : {}", ids.join(", ")));
                }
                let n = self.entry(Entry { from: me, to: to.clone(), kind: "ask".into(), text: text.clone(), job, ..Default::default() })?;
                fx.asks.push((to, text, n));
                Ok("Question posée. Termine ton tour maintenant : tu seras repris avec la réponse.".into())
            }
            "team_escalate" => {
                let c = Call {
                    from: me,
                    job,
                    kind: "question".into(),
                    text: need("question")?,
                    choices: list(args, "choices"),
                    advice: s(args, "advice").unwrap_or_default(),
                    ..Default::default()
                };
                fx.calls.push(c);
                Ok("Noté. Termine ton tour maintenant : tu seras repris avec la réponse.".into())
            }
            "team_decide" => {
                let (what, why) = (need("what")?, need("why")?);
                let (rejected, hard) = (s(args, "rejected").unwrap_or_default(), args["reversible"] == false);
                self.decide(sp.role, &job, &what, &why, &rejected, hard)?;
                Ok("décision notée (decisions.md)".into())
            }
            "team_verdict" => {
                let Some(ok) = args["ok"].as_bool() else { return Err("team_verdict : « ok » : true ou false".into()) };
                let text = s(args, "text").unwrap_or_default();
                if !ok && text.is_empty() {
                    return Err("un refus dit ce qui ne va pas (text)".into());
                }
                fx.verdict = Some((ok, text));
                Ok("avis rendu".into())
            }
            "team_file" => {
                let n = need("name")?;
                let p = self.work_dir().filter(|_| cortex_core::fsutil::safe_rel(&n)).map(|d| cortex_core::fsutil::from_slash(&d, &n));
                match p.map(std::fs::read_to_string) {
                    Some(Ok(t)) => Ok(if n.ends_with(".md") { Note::parse(&t).body } else { t }),
                    _ => Err(format!("pas de livrable « {n} ». Il y a : {}", self.files().join(", "))),
                }
            }
            "team_deliver" => {
                let (n, text) = (need("name")?, args["text"].as_str().unwrap_or("").to_string());
                let ext = n.rsplit_once('.').map(|(_, e)| e).unwrap_or("");
                if !cortex_core::fsutil::safe_rel(&n) || n.contains('\\') || !["md", "html", "svg", "txt", "json", "css"].contains(&ext) || n.len() > 120 {
                    return Err("le nom : un chemin simple en .md, .html, .svg, .css, .json ou .txt".into());
                }
                if n == "decisions.md" {
                    return Err("decisions.md s'écrit avec team_decide".into());
                }
                if text.trim().is_empty() || text.len() > FILE_MAX {
                    return Err("le texte du livrable est vide, ou dépasse 1 Mo".into());
                }
                if let Some(why) = cortex_core::secrets::find(&text) {
                    return Err(format!("le livrable contient ce qui ressemble à un secret ({why}) : retire-le"));
                }
                self.put(sp.role, &n, &text)?;
                self.delivered(sp, fx, job, n)
            }
            "team_capture" => {
                let (path, n) = (need("path")?, need("name")?);
                let src = image_in(&sp.cwd, &path)?;
                let ext = src.extension().and_then(|e| e.to_str()).unwrap_or("png").to_lowercase();
                let n = format!("captures/{}.{ext}", cortex_core::note::slug(n.trim_end_matches(&format!(".{ext}"))));
                let bytes = std::fs::read(&src).map_err(|e| e.to_string())?;
                self.put_bytes(sp.role, &n, bytes)?;
                self.delivered(sp, fx, job, n)
            }
            "team_diff" => {
                let Some(t) = sp.tree else { return Err("pas de branche dans ce tour".into()) };
                let d = t.diff(None)?;
                let want = s(args, "file");
                let mut out: String = d.files.iter().map(|(p, a, r)| format!("{p} (+{a} -{r})\n")).collect();
                if out.is_empty() {
                    return Ok("aucun changement".into());
                }
                out.push('\n');
                let parts = split_patch(&d.patch);
                let max = 60_000;
                for (f, text) in &parts {
                    if want.as_ref().is_some_and(|w| w != f) {
                        continue;
                    }
                    if out.len() + text.len() > max && want.is_none() {
                        out.push_str(&format!("… {f} et la suite : team_diff avec « file »\n"));
                        break;
                    }
                    out.push_str(text);
                }
                Ok(out)
            }
            "task_add" => {
                let t = Task {
                    title: need("title")?,
                    body: need("text")?,
                    project: self.run.project.clone(),
                    space: self.run.space.clone(),
                    role: s(args, "role").filter(|r| self.roles.iter().any(|x| x.id == *r)).unwrap_or_default(),
                    after: list(args, "after"),
                    run: self.run.id.clone(),
                    author: me.clone(),
                    ..Default::default()
                };
                let t = self.desk.memory().add_task(t).map_err(|e| e.to_string())?;
                fx.added.push(t.id.clone());
                self.entry(Entry { from: me, kind: "post".into(), text: format!("Nouvelle tâche {} : {}", t.id, t.title), job, ..Default::default() })?;
                Ok(format!("créée : {} « {} »", t.id, t.title))
            }
            "task_list" => {
                let v: Vec<Value> = self
                    .tasks()
                    .unwrap_or_default()
                    .iter()
                    .map(|t| json!({"id": t.id, "title": t.title, "state": t.state.id(), "role": t.role, "after": t.after}))
                    .collect();
                Ok(if v.is_empty() { "aucune tâche dans ce projet".into() } else { serde_json::to_string_pretty(&v).unwrap_or_default() })
            }
            "task_read" => {
                let id = need("id")?;
                let t = self.tasks().unwrap_or_default().into_iter().find(|t| t.id == id).ok_or_else(|| format!("pas de tâche {id} dans ce projet"))?;
                Ok(mcp::task_text(&t))
            }
            _ => self.desk.tool(name, args).map_err(|e| match e {
                CallError::Tool(m) | CallError::Rpc(_, m) => m,
            }),
        }
    }

    fn delivered(&mut self, sp: &Speaker<'_>, fx: &mut Effects, job: String, n: String) -> Result<String, String> {
        self.entry(Entry { from: sp.role.id.clone(), kind: "deliver".into(), text: n.clone(), job, ..Default::default() })?;
        fx.delivered.push(n.clone());
        Ok(format!("rendu : {n}"))
    }

    fn decide(&mut self, by: &Role, job: &str, what: &str, why: &str, rejected: &str, hard: bool) -> Result<(), String> {
        let n = self.entry(Entry { from: by.id.clone(), kind: "decide".into(), text: format!("{what}\n{why}"), job: job.into(), ..Default::default() })?;
        let old = self.work_dir().and_then(|d| std::fs::read_to_string(d.join("decisions.md")).ok()).map(|t| Note::parse(&t).body).unwrap_or_else(|| "# Décisions\n".into());
        let mut text = format!("{}\n\n## {}. {}\n\n- pourquoi : {}\n", old.trim_end(), n, short(what, 200), why.trim());
        if !rejected.is_empty() {
            text.push_str(&format!("- écarté : {rejected}\n"));
        }
        text.push_str(&format!("- par : {}, le {}{}\n", by.title, cortex_core::date::iso(cortex_core::date::today()), if hard { " (**difficile à changer**)" } else { "" }));
        self.put(by, "decisions.md", &text)
    }
}

fn quota(m: &str) -> bool {
    let m = m.to_lowercase();
    m.contains("usage limit reached") || m.contains("hit your") && m.contains("limit")
}

/// Une image que le Testeur montre : dans sa branche, une vraie image, pas trop grosse.
fn image_in(cwd: &Path, path: &str) -> Result<PathBuf, String> {
    let p = Path::new(path);
    let p = if p.is_absolute() { p.to_path_buf() } else { cwd.join(p) };
    let (p, root) = (p.canonicalize().map_err(|e| format!("{path} : {e}"))?, cwd.canonicalize().map_err(|e| e.to_string())?);
    if !p.starts_with(&root) {
        return Err("l'image doit être dans ton dossier de travail".into());
    }
    let ext = p.extension().and_then(|e| e.to_str()).unwrap_or("").to_lowercase();
    let m = std::fs::metadata(&p).map_err(|e| e.to_string())?;
    if !["png", "jpg", "jpeg", "webp"].contains(&ext.as_str()) || !m.is_file() || m.len() > IMAGE_MAX {
        return Err("une image PNG, JPEG ou WebP de 8 Mo au plus".into());
    }
    Ok(p)
}

/// Les fichiers d'un dossier de livrables, par leur chemin.
pub fn files_under(dir: &Path) -> Vec<String> {
    let mut out = Vec::new();
    let mut todo = vec![dir.to_path_buf()];
    while let Some(d) = todo.pop() {
        for e in std::fs::read_dir(&d).into_iter().flatten().flatten() {
            let p = e.path();
            if p.is_dir() {
                todo.push(p);
            } else if let Some(r) = cortex_core::fsutil::rel_slash(dir, &p).filter(|r| !r.rsplit('/').next().unwrap_or("").starts_with('.')) {
                out.push(r);
            }
        }
    }
    out.sort();
    out
}

/// Un diff, fichier par fichier.
pub fn split_patch(patch: &str) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = Vec::new();
    for line in patch.split_inclusive('\n') {
        if let Some(r) = line.strip_prefix("diff --git ") {
            let name = r.trim_end().rsplit_once(" b/").map(|(_, n)| n).unwrap_or(r).trim_end_matches('"').to_string();
            out.push((name, String::new()));
        }
        if let Some(l) = out.last_mut() {
            l.1.push_str(line);
        }
    }
    out
}

/// « 2 h 10, 1,40 $ ».
pub fn used_text(u: &Used) -> String {
    let m = u.secs / 60;
    let t = if m >= 60 { format!("{} h {:02}", m / 60, m % 60) } else { format!("{m} min") };
    if u.cost > 0.005 { format!("{t}, {} $", format!("{:.2}", u.cost).replace('.', ",")) } else { t }
}

/// `14:30 UTC`.
fn clock(t: i64) -> String {
    let s = t.rem_euclid(86400);
    format!("{:02}:{:02} UTC", s / 3600, s % 3600 / 60)
}

/// Les outils `team_*`.
pub fn team_tools() -> Vec<Value> {
    let ro = json!({"readOnlyHint": true, "destructiveHint": false, "idempotentHint": true, "openWorldHint": false});
    let rw = json!({"readOnlyHint": false, "destructiveHint": false, "idempotentHint": false, "openWorldHint": false});
    let st = |d: &str| json!({"type": "string", "description": d});
    let tool = |name: &str, title: &str, desc: &str, props: Value, req: &[&str], a: &Value| {
        json!({"name": name, "title": title, "description": desc, "inputSchema": {"type": "object", "properties": props, "required": req}, "annotations": a})
    };
    vec![
        tool("team_read", "Lire le fil", "Les livrables, les décisions et les derniers messages de l'équipe.", json!({}), &[], &ro),
        tool("team_file", "Lire un livrable", "Le texte d'un livrable du projet (brief.md, functional.md, plan.md…).", json!({"name": st("son nom, tel que team_read le donne")}), &["name"], &ro),
        tool("team_diff", "Voir les changements", "Ce qui a changé dans la branche de ce travail : les fichiers, puis le diff.", json!({"file": st("un seul fichier")}), &[], &ro),
        tool("team_post", "Dire à l'équipe", "Un message utile aux autres (un défaut trouvé à côté, une chose apprise). N'attend pas de réponse.",
            json!({"text": st("le message"), "to": st("un rôle, s'il lui est destiné")}), &["text"], &rw),
        tool("team_ask", "Demander à un rôle", "Une question qui te bloque, à un autre rôle. Termine ton tour ensuite : tu seras repris avec la réponse.",
            json!({"to": st("le rôle (functional-analyst, technical-analyst, ux-designer…)"), "question": st("la question, avec ce qu'il faut pour y répondre")}), &["to", "question"], &rw),
        tool("team_decide", "Noter une décision", "Écrit une décision de ton domaine dans decisions.md.",
            json!({"what": st("ce qui est décidé, en une phrase"), "why": st("pourquoi"), "rejected": st("ce qui a été écarté, et pourquoi"),
                "reversible": {"type": "boolean", "description": "false si c'est difficile à changer ensuite"}}), &["what", "why"], &rw),
        tool("team_escalate", "Appeler l'utilisateur", "Seulement pour sortir du cadrage, pour une action irréversible ou vers l'extérieur, pour ce que lui seul a, ou si tu es bloqué. \
Une question par appel. Termine ton tour ensuite.",
            json!({"question": st("la question, comprise sans lire le reste"), "choices": {"type": "array", "items": {"type": "string"}, "description": "les choix possibles"},
                "advice": st("ce que tu conseilles, et pourquoi")}), &["question"], &rw),
        tool("team_deliver", "Rendre un livrable", "Écrit un livrable du projet (ou le remplace en entier).",
            json!({"name": st("son nom : functional.md, mockups/accueil.html…"), "text": st("tout son texte")}), &["name", "text"], &rw),
        tool("team_capture", "Joindre une capture", "Joint une image de ton dossier de travail aux livrables (captures/) : la preuve d'un essai à l'écran.",
            json!({"path": st("l'image (PNG, JPEG, WebP)"), "name": st("ce qu'elle montre, en quelques mots")}), &["path", "name"], &rw),
        tool("team_verdict", "Rendre ton avis", "Accepte le travail que tu juges, ou le refuse en disant chaque défaut qui compte.",
            json!({"ok": {"type": "boolean"}, "text": st("les défauts (fichier, ligne, ce qui arrive) ; ou les remarques, si c'est accepté")}), &["ok"], &rw),
    ]
}
