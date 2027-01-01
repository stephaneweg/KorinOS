//! L'app : la fenêtre de Cortex (docs/DESIGN-CORTEX.md §3) : la bande du haut (rail, retour, espaces, recherche,
//! état de l'index, À relire), le rail (la mémoire en arbre), le contenu, le panneau de droite, la barre d'état. Les
//! écrans sont dans `views`.

use std::cell::RefCell;
use std::collections::{HashMap, HashSet};
use std::rc::Rc;
use std::time::{Duration, Instant};

use egui::{pos2, vec2, Align2, CornerRadius, Frame, Key, Margin, Modifiers, Rect, Sense, Stroke, StrokeKind, Ui};

use cortex_core::{Config, Facets, Memory, Meta, Places, ReviewItem, Viewer};

use crate::icons::{self, Icon};
use crate::model::{self, Cat};
use crate::theme::{self, Desktop, Tokens};
use crate::views::{brief, capture, category, dbview, folders, graph, import, note, palette, review, seance, snippets, tags, work};
use crate::widgets::{self, Row};

/// Où l'on est.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Route {
    /// l'Accueil : ce qui attend l'utilisateur, ce qui tourne, ce qui vient de finir
    Work,
    /// rien de choisi : les notes récentes
    Home,
    Note { folder: String, path: String },
    /// une catégorie (`domains/dev`), ou une racine (`domains`)
    Cat(String),
    Review,
    Snippets,
    /// toutes les étiquettes, ou les notes d'une étiquette
    Tags(Option<String>),
    /// l'espace Séances : une séance, ou aucune de choisie
    Session(Option<String>),
    /// le graphe, autour d'une note ou de toute la mémoire
    Graph(Option<(String, String)>),
    /// « Ce que l'agent saura » d'un projet (`projects/korin`)
    Brief(String),
}

/// Sans sonde, l'index est relu toutes les 3 s ; avec, à chaque changement, et toutes les minutes par prudence (un
/// partage réseau ne prévient pas toujours).
const REFRESH_POLL: Duration = Duration::from_secs(3);
const REFRESH_SAFETY: Duration = Duration::from_secs(60);

/// Ce que l'index donne à l'interface, relu quand il change.
#[derive(Default)]
pub struct Data {
    pub all: Vec<Meta>,
    pub tree: Vec<Cat>,
    pub review: Vec<ReviewItem>,
    pub snippets: Vec<(String, Vec<Meta>)>,
    pub tags: Vec<(String, i64)>,
    /// les domaines, projets et étiquettes de chaque note (dossier, chemin)
    pub facets: HashMap<(String, String), Facets>,
    /// les liens `[[…]]` : dossier et chemin de la note, cible en minuscules
    pub links: Vec<(String, String, String)>,
    /// le nombre de séances qui se sont servies de chaque note
    pub usage: HashMap<(String, String), i64>,
    /// les fichiers que les vues ont lus depuis le chargement (vidé avec `Data` : pas de lecture du disque à chaque image)
    pub read: Read,
}

type Snippet = Rc<Result<(String, String), String>>;
/// (dossier, chemin)
type FileKey = (String, String);

/// Ce que les vues ont lu des fichiers : le texte brut des notes, les bouts de code (langue, code, ou l'erreur).
#[derive(Default)]
pub struct Read {
    raw: RefCell<HashMap<FileKey, Option<Rc<str>>>>,
    snips: RefCell<HashMap<FileKey, Snippet>>,
}

impl Data {
    pub fn load(mem: &Memory) -> Data {
        let mut all = mem.list(&Viewer::User, "").unwrap_or_default();
        // une copie en conflit d'un service de synchronisation ne se voit que dans « À relire »
        all.retain(|m| m.conflict_of.is_empty());
        let tree = model::tree(&all);
        let snippets = model::snippets(&all);
        let review = mem.review().unwrap_or_default();
        let tags = mem.vocabulary(&Viewer::User).map(|v| v.tags).unwrap_or_default();
        let facets = mem.index().facets(&Viewer::User).unwrap_or_default();
        let links = mem.index().all_links(&Viewer::User).unwrap_or_default();
        let usage = mem.index().usage_counts().unwrap_or_default();
        Data { all, tree, review, snippets, tags, facets, links, usage, ..Data::default() }
    }

    /// Le texte brut d'une note, lu une fois par chargement.
    pub fn raw(&self, mem: &Memory, folder: &str, path: &str) -> Option<Rc<str>> {
        let key = (folder.to_string(), path.to_string());
        self.read.raw.borrow_mut().entry(key).or_insert_with(|| mem.read_raw(folder, path).ok().map(Rc::from)).clone()
    }

    /// Le code d'un bout de code (`Memory::snippet`), lu une fois par chargement.
    pub fn snippet(&self, mem: &Memory, folder: &str, path: &str) -> Snippet {
        let key = (folder.to_string(), path.to_string());
        self.read.snips.borrow_mut().entry(key).or_insert_with(|| Rc::new(mem.snippet(&format!("{folder}:{path}"), &Viewer::User).map_err(|e| e.to_string()))).clone()
    }

    pub fn meta(&self, folder: &str, path: &str) -> Option<&Meta> {
        self.all.iter().find(|m| m.folder == folder && m.path == path)
    }

    /// Une note par son nom (`[[Titre]]`, `chemin`, `dossier:chemin`) : le titre d'abord, puis le nom du fichier.
    pub fn find(&self, name: &str) -> Option<&Meta> {
        let n = name.trim();
        if let Some((f, p)) = n.split_once(':') {
            if let Some(m) = self.meta(f, p) {
                return Some(m);
            }
        }
        let folded = cortex_core::note::fold(n);
        let stem = |p: &str| p.rsplit('/').next().unwrap_or(p).trim_end_matches(".md").to_string();
        self.all
            .iter()
            .filter(|m| !model::hidden(&m.path))
            .find(|m| cortex_core::note::fold(&m.title) == folded)
            .or_else(|| self.all.iter().find(|m| m.path == n || m.path == format!("{n}.md")))
            .or_else(|| self.all.iter().find(|m| cortex_core::note::fold(&stem(&m.path)) == cortex_core::note::fold(&cortex_core::note::slug(n))))
    }
}

/// Ce que les écrans reçoivent.
pub struct Cx<'a> {
    pub t: Tokens,
    pub mem: &'a mut Memory,
    pub data: &'a Data,
    /// aller ailleurs (après la passe)
    pub go: &'a mut Option<Route>,
    /// un message bref en bas de la fenêtre
    pub toast: &'a mut Option<String>,
    /// l'index a changé : relire `Data`
    pub reload: &'a mut bool,
}

impl Cx<'_> {
    pub fn go(&mut self, r: Route) {
        *self.go = Some(r);
    }

    pub fn say(&mut self, s: impl Into<String>) {
        *self.toast = Some(s.into());
    }
}

pub struct App {
    pub t: Tokens,
    dark: Box<dyn Fn() -> bool>,
    /// le thème choisi dans l'app (sinon celui du système)
    pub theme_choice: Option<bool>,
    mem: Option<Memory>,
    problem: Option<String>,
    data: Data,
    route: Route,
    back: Vec<Route>,
    fwd: Vec<Route>,
    /// les catégories dépliées du rail
    open: HashSet<String>,
    pub rail: bool,
    pub panel: bool,
    /// le cadre est dessiné par l'app (Windows, cadre B : la bande sert de barre de titre, le menu dans ☰, les trois
    /// boutons de Windows à droite) ; sinon celui du système (Linux) ou d'Elegant (Korin)
    pub custom_frame: bool,
    pub editor: Option<note::Editor>,
    review: review::View,
    snippets: snippets::View,
    pub palette: palette::Palette,
    toast: Option<(String, f64)>,
    last_refresh: Instant,
    /// la sonde des dossiers de mémoire, et les dossiers pour lesquels elle a été posée
    probe: Option<crate::probe::Probe>,
    probe_roots: Vec<std::path::PathBuf>,
    styled: Option<Tokens>,
    /// la source des jetons du bureau, et les derniers jetons lus avec les couleurs qui en ont été tirées
    desktop: Option<DesktopSource>,
    /// les séances avec les agents
    pub sessions: seance::Sessions,
    /// les vues des catégories (tableau, cartes, par type)
    views: dbview::Views,
    /// le graphe (ses places, ses filtres)
    graph: graph::Graph,
    /// « Ce que l'agent saura »
    brief: brief::BriefView,
    /// la consolidation demandée par l'écran (après la passe)
    consolidate: Option<String>,
    /// la capture rapide
    pub capture: capture::Capture,
    /// « Importer dans la mémoire… »
    pub import: import::Import,
    /// « Dossiers de mémoire… »
    pub folders: folders::Folders,
}

type DesktopSource = (Box<dyn Fn() -> Desktop>, Option<(Desktop, Tokens)>);

impl App {
    /// L'app sur la mémoire des réglages (`Places::detect` : `CORTEX_HOME`, sinon les dossiers du système).
    pub fn new(ctx: &egui::Context, dark: Box<dyn Fn() -> bool>) -> App {
        let places = Places::detect();
        let opened = Config::load(&places).and_then(|c| Memory::open(places, c).map_err(|e| e.to_string()));
        let (mem, problem) = match opened {
            Ok(m) => (Some(m), None),
            Err(e) => (None, Some(e)),
        };
        App::with(ctx, mem, problem, dark)
    }

    pub fn with(ctx: &egui::Context, mem: Option<Memory>, problem: Option<String>, dark: Box<dyn Fn() -> bool>) -> App {
        theme::install_fonts(ctx);
        let t = Tokens::for_dark(dark());
        let data = mem.as_ref().map(Data::load).unwrap_or_default();
        let sessions = seance::Sessions::new(mem.as_ref().map(|m| m.places.data_dir.as_path()));
        let mut open: HashSet<String> = ["domains", "projects"].iter().map(|s| s.to_string()).collect();
        // les domaines du premier niveau, dépliés
        if let Some(d) = data.tree.iter().find(|c| c.path == "domains") {
            if d.children.len() <= 6 {
                open.extend(d.children.iter().map(|c| c.path.clone()));
            }
        }
        App {
            t,
            dark,
            theme_choice: None,
            mem,
            problem,
            data,
            route: Route::Work,
            back: Vec::new(),
            fwd: Vec::new(),
            open,
            rail: true,
            panel: true,
            custom_frame: false,
            editor: None,
            review: review::View::default(),
            snippets: snippets::View::default(),
            palette: palette::Palette::default(),
            toast: None,
            last_refresh: Instant::now(),
            probe: None,
            probe_roots: Vec::new(),
            styled: None,
            desktop: None,
            sessions,
            views: dbview::Views::default(),
            graph: graph::Graph::default(),
            brief: brief::BriefView::default(),
            consolidate: None,
            capture: capture::Capture::default(),
            import: import::Import::default(),
            folders: folders::Folders::default(),
        }
    }

    pub fn route(&self) -> &Route {
        &self.route
    }

    /// Va ailleurs (l'historique retour et avance suit).
    pub fn navigate(&mut self, r: Route) {
        if r == self.route {
            return;
        }
        crate::trace(|| format!("aller à {r:?}"));
        self.leave();
        let prev = std::mem::replace(&mut self.route, r);
        self.back.push(prev);
        self.fwd.clear();
        self.enter();
    }

    /// Une mémoire est ouverte.
    pub fn has_memory(&self) -> bool {
        self.mem.is_some()
    }

    pub fn can_go_back(&self) -> bool {
        !self.back.is_empty()
    }

    pub fn can_go_forward(&self) -> bool {
        !self.fwd.is_empty()
    }

    fn go_back(&mut self) {
        if let Some(r) = self.back.pop() {
            self.leave();
            let cur = std::mem::replace(&mut self.route, r);
            self.fwd.push(cur);
            self.enter();
        }
    }

    fn go_forward(&mut self) {
        if let Some(r) = self.fwd.pop() {
            self.leave();
            let cur = std::mem::replace(&mut self.route, r);
            self.back.push(cur);
            self.enter();
        }
    }

    /// En quittant une note : ce qui reste à écrire, puis le commit.
    fn leave(&mut self) {
        if let (Some(ed), Some(mem)) = (self.editor.as_mut(), self.mem.as_mut()) {
            if let Err(e) = ed.finish(mem) {
                crate::trace(|| format!("quitter la note : {e}"));
                self.toast = Some((e, 0.0));
            }
        }
        crate::trace(|| "note quittée".into());
    }

    fn enter(&mut self) {
        let title = match &self.route {
            Route::Note { folder, path } => {
                if let Some(mem) = self.mem.as_mut() {
                    if self.editor.as_ref().is_none_or(|e| !e.is(folder, path)) {
                        self.editor = Some(note::Editor::open(mem, folder, path));
                    }
                }
                self.editor.as_ref().map(|e| e.title.clone()).unwrap_or_default()
            }
            Route::Cat(c) => self.data.tree.iter().find_map(|r| r.find(c)).map(|c| c.label.clone()).unwrap_or_default(),
            Route::Review => "À relire".into(),
            Route::Snippets => "Bouts de code".into(),
            Route::Tags(None) => "Étiquettes".into(),
            Route::Tags(Some(t)) => format!("#{t}"),
            Route::Session(Some(id)) => self.sessions.title_of(id).filter(|t| !t.is_empty()).unwrap_or_else(|| "Séance".into()),
            Route::Session(None) => "Séances".into(),
            Route::Graph(_) => "Graphe".into(),
            Route::Brief(_) => "Ce que l'agent saura".into(),
            Route::Work => "Accueil".into(),
            Route::Home => String::new(),
        };
        crate::trace(|| format!("entré : {title}"));
        crate::host::set_title(&if title.is_empty() { "Cortex".to_string() } else { format!("{title} — Cortex") });
        // le rail montre où l'on est
        if let Route::Note { path, .. } = &self.route {
            let mut acc = String::new();
            for part in model::dir_of(path).split('/') {
                if !acc.is_empty() {
                    acc.push('/');
                }
                acc.push_str(part);
                self.open.insert(acc.clone());
            }
        }
    }

    /// À la fermeture : ce qui reste à écrire.
    pub fn shutdown(&mut self) {
        self.leave();
        self.sessions.shutdown();
    }

    /// La séance affichée.
    pub fn current_session(&self) -> Option<&str> {
        match &self.route {
            Route::Session(Some(id)) => Some(id),
            _ => None,
        }
    }

    fn reload(&mut self) {
        if let Some(mem) = &self.mem {
            self.data = Data::load(mem);
        }
        self.graph.invalidate();
        self.brief.invalidate();
    }

    /// Ce que d'autres ont écrit (agents, synchronisation, un autre éditeur) : l'index relu quand la sonde voit un
    /// changement (et toutes les minutes par prudence) ; sans sonde (Korin), toutes les 3 s.
    fn refresh(&mut self, ctx: &egui::Context) {
        let Some(mem) = self.mem.as_mut() else { return };
        if !mem.folders.iter().map(|f| &f.root).eq(self.probe_roots.iter()) {
            self.probe_roots = mem.folders.iter().map(|f| f.root.clone()).collect();
            self.probe = crate::probe::Probe::new(self.probe_roots.clone(), vec![mem.places.index_file()], ctx);
            crate::trace(|| format!("sonde : {}", if self.probe.is_some() { "posée" } else { "aucune" }));
        }
        let due = match &self.probe {
            Some(p) => p.take(ctx) || self.last_refresh.elapsed() >= REFRESH_SAFETY,
            None => self.last_refresh.elapsed() >= REFRESH_POLL,
        };
        if !due {
            return;
        }
        self.last_refresh = Instant::now();
        let r = mem.refresh();
        if r.as_ref().map_or(true, |r| r.added + r.updated + r.removed > 0) {
            crate::trace(|| format!("index relu : {:?}", r.as_ref().map(|r| (r.added, r.updated, r.removed))));
        }
        match r {
            Ok(r) if r.added + r.updated + r.removed > 0 => {
                self.data = Data::load(mem);
                if let Some(ed) = self.editor.as_mut() {
                    ed.external_change(mem);
                }
            }
            _ => {}
        }
    }

    /// Les jetons du thème du bureau (Korin) : l'app les suit tant que le thème n'est pas choisi dans l'app.
    pub fn set_desktop(&mut self, source: Box<dyn Fn() -> Desktop>) {
        self.desktop = Some((source, None));
    }

    fn style(&mut self, ctx: &egui::Context) {
        let t = match (&mut self.desktop, self.theme_choice) {
            (Some((source, last)), None) => {
                let d = source();
                match last {
                    Some((ld, lt)) if *ld == d => *lt,
                    _ => {
                        let t = Tokens::from_desktop(&d);
                        *last = Some((d, t));
                        t
                    }
                }
            }
            (_, choice) => Tokens::for_dark(choice.unwrap_or_else(|| (self.dark)())),
        };
        if self.styled != Some(t) {
            self.t = t;
            theme::apply(ctx, &t);
            self.styled = Some(t);
        }
    }

    /// Les raccourcis (§6).
    fn shortcuts(&mut self, ctx: &egui::Context) {
        let cmd = Modifiers::COMMAND;
        let mut todo = Vec::new();
        ctx.input_mut(|i| {
            for (m, k, what) in [
                (cmd, Key::O, "open"),
                (cmd, Key::P, "commands"),
                (cmd, Key::R, "review"),
                (cmd, Key::Backslash, "panel"),
                (cmd | Modifiers::SHIFT, Key::E, "source"),
                (cmd, Key::E, "reading"),
                (cmd | Modifiers::ALT, Key::N, "new"),
                (cmd | Modifiers::SHIFT, Key::N, "capture"),
                (cmd, Key::N, "new-session"),
                (cmd, Key::Num1, "work"),
                (cmd, Key::Num2, "memory"),
                (Modifiers::ALT, Key::ArrowLeft, "back"),
                (Modifiers::ALT, Key::ArrowRight, "forward"),
                (Modifiers::NONE, Key::F5, "sync"),
            ] {
                if i.consume_key(m, k) {
                    todo.push(what);
                }
            }
        });
        for what in todo {
            self.command(what);
        }
    }

    /// Une commande (raccourci, palette Ctrl+P, menu de l'hôte).
    pub fn command(&mut self, what: &str) {
        match what {
            "open" => self.palette.open(false),
            "commands" => self.palette.open(true),
            "review" => self.navigate(Route::Review),
            "snippets" => self.navigate(Route::Snippets),
            "tags" => self.navigate(Route::Tags(None)),
            "graph" => self.navigate(Route::Graph(None)),
            "brief" => {
                if let Some(p) = brief::project_of(&self.route, &self.data) {
                    self.navigate(Route::Brief(p));
                }
            }
            "capture" => {
                let dest = match &self.route {
                    Route::Cat(c) => Some(c.clone()),
                    Route::Note { path, .. } => Some(model::dir_of(path).to_string()),
                    _ => None,
                };
                self.capture.show_for(dest);
            }
            "import" | "import-notes" => {
                if let Some(mem) = &self.mem {
                    self.import.show(mem, if what == "import" { import::Tab::Skills } else { import::Tab::Notes });
                }
            }
            "folders" => {
                if self.mem.is_some() {
                    self.folders.show();
                }
            }
            "consolidate" => {
                if let Some(p) = brief::project_of(&self.route, &self.data) {
                    self.consolidate = Some(p);
                }
            }
            "note-graph" => {
                let focus = match &self.route {
                    Route::Note { folder, path } => Some((folder.clone(), path.clone())),
                    _ => None,
                };
                self.navigate(Route::Graph(focus));
            }
            "panel" => self.panel = !self.panel,
            "rail" => self.rail = !self.rail,
            "reading" => {
                if let Some(e) = self.editor.as_mut() {
                    e.toggle(crate::md::Mode::Reading);
                }
            }
            "source" => {
                if let Some(e) = self.editor.as_mut() {
                    e.toggle(crate::md::Mode::Source);
                }
            }
            "new" => self.new_note(None),
            "work" => self.navigate(Route::Work),
            "memory" => self.navigate(Route::Home),
            "new-session" => {
                if let Some(mem) = &self.mem {
                    self.sessions.open_new(mem);
                }
            }
            "sessions" => {
                if !matches!(self.route, Route::Session(_)) {
                    let id = self.sessions.last();
                    self.navigate(Route::Session(id));
                }
            }
            "close-session" => {
                if let Some(id) = self.current_session().map(str::to_string) {
                    self.sessions.close(&id);
                }
            }
            "delete-session" => {
                if let Some(id) = self.current_session().map(str::to_string) {
                    self.sessions.ask_delete(&id);
                }
            }
            "back" => self.go_back(),
            "forward" => self.go_forward(),
            "theme" => {
                let dark = !self.t.dark;
                self.theme_choice = Some(dark);
            }
            "sync" => self.sync(),
            "reindex" => {
                if let Some(mem) = self.mem.as_mut() {
                    match mem.reindex() {
                        Ok(r) => self.toast = Some((format!("Index refait : {} notes", r.added + r.updated), 0.0)),
                        Err(e) => self.toast = Some((e.to_string(), 0.0)),
                    }
                }
                self.reload();
            }
            _ => {}
        }
    }

    /// Une note neuve dans la catégorie en cours (sinon `inbox/`… non : `domains/`), ouverte.
    pub fn new_note(&mut self, dir: Option<String>) {
        let dir = dir.unwrap_or_else(|| match &self.route {
            Route::Cat(c) if !c.is_empty() => c.clone(),
            Route::Note { path, .. } => model::dir_of(path).to_string(),
            _ => "domains".to_string(),
        });
        let Some(mem) = self.mem.as_mut() else { return };
        let Some(folder) = mem.folders.iter().find(|f| f.cfg.write && f.problem.is_none()).map(|f| f.cfg.name.clone()) else {
            self.toast = Some(("Aucun dossier de mémoire où écrire".into(), 0.0));
            return;
        };
        match mem.create(&folder, &dir, "Sans titre", "note", "", "@user") {
            Ok(path) => {
                self.reload();
                self.navigate(Route::Note { folder, path });
                if let Some(e) = self.editor.as_mut() {
                    e.focus_title = true;
                }
            }
            Err(e) => self.toast = Some((e.to_string(), 0.0)),
        }
    }

    fn sync(&mut self) {
        let Some(mem) = self.mem.as_mut() else { return };
        let names: Vec<String> = mem.folders.iter().filter(|f| f.repo.is_some() && f.cfg.git.is_some()).map(|f| f.cfg.name.clone()).collect();
        if names.is_empty() {
            self.toast = Some(("Aucun dépôt git à synchroniser".into(), 0.0));
            return;
        }
        let mut msgs = Vec::new();
        for n in names {
            match mem.sync(&n) {
                Ok(_) => msgs.push(format!("{n} : synchronisé")),
                Err(e) => msgs.push(format!("{n} : {e}")),
            }
        }
        self.toast = Some((msgs.join(" · "), 0.0));
        self.reload();
    }

    /// Une passe de l'interface.
    pub fn ui(&mut self, ui: &mut Ui) {
        let ctx = ui.ctx().clone();
        let clicked = ctx.input(|i| i.pointer.any_pressed());
        if clicked {
            crate::trace(|| format!("clic en {:?}", ctx.input(|i| i.pointer.interact_pos())));
        }
        self.style(&ctx);
        self.refresh(&ctx);
        self.sessions.pump();
        if !self.sessions.dialog_open() {
            self.shortcuts(&ctx);
        }
        ctx.request_repaint_after(if self.probe.is_some() { REFRESH_SAFETY } else { REFRESH_POLL });
        let t = self.t;
        if self.mem.is_none() {
            egui::CentralPanel::default().frame(Frame::new().fill(t.surface)).show(ui, |ui| self.no_memory(ui));
            return;
        }
        let mut go: Option<Route> = None;
        let mut toast: Option<String> = None;
        let mut reload = false;
        let mut cmd: Option<&'static str> = None;

        egui::Panel::top("band")
            .exact_size(theme::BAND)
            .frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line)).inner_margin(Margin { left: 10, right: if cfg!(target_os = "korin") { 112 } else if self.custom_frame { 0 } else { 12 }, top: 0, bottom: 0 }))
            .show(ui, |ui| self.band(ui, &mut cmd));
        egui::Panel::bottom("status").exact_size(theme::STATUS).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line)).inner_margin(Margin::symmetric(12, 0))).show(ui, |ui| self.status(ui));
        if self.rail {
            egui::Panel::left("rail")
                .exact_size(theme::RAIL)
                .resizable(false)
                .frame(Frame::new().fill(t.sunken).stroke(Stroke::new(1.0, t.line)))
                .show(ui, |ui| self.rail_ui(ui, &mut go, &mut cmd));
        }
        let note_route = matches!(self.route, Route::Note { .. });
        if let (true, Route::Session(Some(id))) = (self.panel, self.route.clone()) {
            egui::Panel::right("panel").exact_size(theme::PANEL).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
                let mem = self.mem.as_mut().unwrap();
                let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
                seance::panel(ui, &mut cx, &mut self.sessions, &id);
            });
        }
        // (dans une petite fenêtre, la place va aux demandes d'accord)
        if self.panel && self.route == Route::Work && ui.available_width() > theme::PANEL + 560.0 {
            egui::Panel::right("panel").exact_size(theme::PANEL).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
                let mem = self.mem.as_mut().unwrap();
                let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
                work::panel(ui, &mut cx, &self.sessions);
            });
        }
        if let (true, Route::Brief(_)) = (self.panel, &self.route) {
            egui::Panel::right("panel").exact_size(theme::PANEL).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
                let mem = self.mem.as_mut().unwrap();
                let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
                brief::panel(ui, &mut cx, &self.brief);
            });
        }
        if self.panel && matches!(self.route, Route::Graph(_)) {
            egui::Panel::right("panel").exact_size(theme::PANEL).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
                graph::panel(ui, &t, &mut self.graph);
            });
        }
        if self.panel && note_route {
            egui::Panel::right("panel").exact_size(theme::PANEL).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
                if let (Some(ed), Some(mem)) = (self.editor.as_mut(), self.mem.as_mut()) {
                    let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
                    note::panel(ui, &mut cx, ed);
                }
            });
        }
        egui::CentralPanel::default().frame(Frame::new().fill(t.surface)).show(ui, |ui| {
            let mem = self.mem.as_mut().unwrap();
            let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
            match self.route.clone() {
                Route::Work => cmd = work::show(ui, &mut cx, &mut self.sessions).or(cmd),
                Route::Home => category::home(ui, &mut cx),
                Route::Cat(c) => category::show(ui, &mut cx, &c, &mut self.views),
                Route::Note { .. } => match self.editor.as_mut() {
                    Some(ed) => note::show(ui, &mut cx, ed),
                    None => {
                        ui.label("Note introuvable");
                    }
                },
                Route::Review => self.review.show(ui, &mut cx),
                Route::Snippets => self.snippets.show(ui, &mut cx),
                Route::Tags(tag) => tags::show(ui, &mut cx, tag.as_deref()),
                Route::Session(id) => seance::show(ui, &mut cx, &mut self.sessions, id.as_deref()),
                Route::Graph(focus) => {
                    if self.graph.focus != focus {
                        self.graph.focus = focus;
                    }
                    graph::show(ui, &mut cx, &mut self.graph)
                }
                Route::Brief(p) => {
                    if let Some(brief::Action::Consolidate(p)) = brief::show(ui, &mut cx, &mut self.brief, &p) {
                        self.consolidate = Some(p);
                    }
                }
            }
        });
        if let (Some(p), Some(mem)) = (self.consolidate.take(), self.mem.as_ref()) {
            let summary = format!("{p}/_summary.md");
            match self.data.all.iter().find(|m| m.path == summary) {
                Some(m) => {
                    let cwd = brief::project_dir(mem, &self.data, &p);
                    self.sessions.open_consolidate(mem, &format!("{}:{}", m.folder, m.path), &m.title, cwd);
                }
                None => toast = Some(format!("{p} n'a pas de résumé (_summary.md) : rien à consolider")),
            }
        }
        {
            let mem = self.mem.as_mut().unwrap();
            let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
            seance::dialogs(&ctx, &mut cx, &mut self.sessions);
            capture::dialog(&ctx, &mut cx, &mut self.capture);
            import::dialog(&ctx, &mut cx, &mut self.import);
            folders::dialog(&ctx, &mut cx, &mut self.folders);
        }
        if self.palette.is_open() {
            let mem = self.mem.as_mut().unwrap();
            let mut cx = Cx { t, mem, data: &self.data, go: &mut go, toast: &mut toast, reload: &mut reload };
            if let Some(c) = self.palette.show(&ctx, &mut cx) {
                cmd = Some(c);
            }
        }
        if self.custom_frame {
            resize_edges(&ctx);
        }
        self.toast_ui(&ctx);
        if let Some(s) = toast {
            self.toast = Some((s, ctx.input(|i| i.time)));
        }
        if reload {
            self.reload();
        }
        if let Some(c) = cmd {
            self.command(c);
        }
        if let Some(r) = go {
            if let Route::Note { folder, path } = &r {
                // la même note rouverte (après « Accepter »…) : relue
                if self.route == r {
                    if let Some(mem) = self.mem.as_mut() {
                        self.editor = Some(note::Editor::open(mem, folder, path));
                    }
                }
            }
            self.navigate(r);
        }
    }

    fn no_memory(&mut self, ui: &mut Ui) {
        let t = self.t;
        ui.add_space(120.0);
        ui.vertical_centered(|ui| {
            widgets::text(ui, "La mémoire ne s'ouvre pas", theme::bold(theme::H2), t.text1);
            ui.add_space(8.0);
            widgets::wrapped(ui, self.problem.as_deref().unwrap_or(""), theme::body(theme::TEXT), t.text2);
            ui.add_space(8.0);
            widgets::wrapped(ui, "Les réglages sont dans config.toml (cortex folders dit où).", theme::body(theme::SMALL), t.text3);
        });
    }

    /// La bande du haut : rail, retour, avance ; Travail / Mémoire ; la recherche ; l'état ; À relire.
    fn band(&mut self, ui: &mut Ui, cmd: &mut Option<&'static str>) {
        let t = self.t;
        if self.custom_frame {
            // la bande sert de barre de titre : glisser, double-clic (les boutons dessus passent avant)
            let r = ui.interact(ui.max_rect(), ui.scope_id().with("title-drag"), Sense::click_and_drag());
            if r.double_clicked() {
                crate::host::window(crate::host::WindowCmd::ToggleMaximize);
            } else if r.drag_started() {
                crate::host::window(crate::host::WindowCmd::Drag);
            }
        }
        ui.horizontal_centered(|ui| {
            ui.spacing_mut().item_spacing.x = 6.0;
            if self.custom_frame {
                let m = widgets::icon_button(ui, &t, Icon::Menu, "Menu", false);
                egui::Popup::menu(&m).show(|ui| {
                    ui.set_min_width(300.0);
                    for (c, label, key) in palette::COMMANDS {
                        if ui.add(egui::Button::new(*label).shortcut_text(*key)).clicked() {
                            *cmd = Some(c);
                        }
                    }
                    ui.separator();
                    if ui.add(egui::Button::new("Fermer").shortcut_text("Alt+F4")).clicked() {
                        crate::host::window(crate::host::WindowCmd::Close);
                    }
                });
            }
            if widgets::icon_button(ui, &t, Icon::Sidebar, "Rail", false).clicked() {
                *cmd = Some("rail");
            }
            let b = widgets::icon_button(ui, &t, Icon::Back, "Retour (Alt+←)", false);
            if b.clicked() && !self.back.is_empty() {
                *cmd = Some("back");
            }
            let f = widgets::icon_button(ui, &t, Icon::Forward, "Avance (Alt+→)", false);
            if f.clicked() && !self.fwd.is_empty() {
                *cmd = Some("forward");
            }
            ui.add_space(8.0);
            if let Some(c) = segmented(ui, &t, matches!(self.route, Route::Work | Route::Session(_))) {
                *cmd = Some(c);
            }
            ui.add_space(12.0);
            // la recherche : ouvre la palette
            // (elle rétrécit dans une petite fenêtre : à droite, l'index, « pour toi », À relire, les boutons de Windows)
            let side = if self.custom_frame { 400.0 } else { 260.0 };
            let (rect, resp) = ui.allocate_exact_size(vec2((ui.available_width() - side).clamp(40.0, 440.0), theme::CONTROL), Sense::click());
            let p = ui.painter();
            p.rect(rect, CornerRadius::same(theme::RADIUS), t.surface, Stroke::new(1.0, if resp.hovered() { t.accent } else { t.line_strong }), StrokeKind::Inside);
            icons::paint(p, Rect::from_center_size(pos2(rect.min.x + 19.0, rect.center().y), vec2(14.0, 14.0)), Icon::Search, t.text2);
            if rect.width() > 300.0 {
                p.text(pos2(rect.min.x + 38.0, rect.center().y), Align2::LEFT_CENTER, "Rechercher dans la mémoire", theme::body(theme::SMALL), t.text3);
            }
            let k = p.layout_no_wrap("Ctrl+O".into(), theme::body(theme::CAPTION), t.text2);
            let kr = Rect::from_min_size(pos2(rect.max.x - k.size().x - 20.0, rect.center().y - 9.0), vec2(k.size().x + 10.0, 18.0));
            if rect.width() > 110.0 {
                p.rect(kr, CornerRadius::same(4), t.face, Stroke::new(1.0, t.line_strong), StrokeKind::Inside);
                p.galley(pos2(kr.min.x + 5.0, kr.center().y - k.size().y / 2.0), k, t.text2);
            }
            if resp.on_hover_cursor(egui::CursorIcon::Text).clicked() {
                *cmd = Some("open");
            }
            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                if self.custom_frame {
                    ui.spacing_mut().item_spacing.x = 0.0;
                    window_buttons(ui, &t);
                    ui.spacing_mut().item_spacing.x = 6.0;
                    ui.add_space(6.0);
                }
                let n = self.data.review.len();
                let r = widgets::icon_button(ui, &t, Icon::Inbox, &format!("À relire ({n})"), self.route == Route::Review);
                if n > 0 {
                    ui.painter().circle_filled(r.rect.right_top() + vec2(-5.0, 5.0), 4.0, t.accent);
                }
                if r.clicked() {
                    *cmd = Some("review");
                }
                // ce qui attend l'utilisateur, d'où qu'il soit
                let n = self.sessions.waiting();
                if n > 0 && widgets::pill(ui, &format!("{n} pour toi"), Some(Icon::Clock), t.accent, t.on_accent, None).on_hover_text("Ctrl+1").on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                    *cmd = Some("work");
                }
                ui.add_space(6.0);
                // l'état des dépôts et de l'index
                let mem = self.mem.as_ref().unwrap();
                for f in mem.folders.iter().filter(|f| f.cfg.git.is_some()) {
                    let (text, fill, ink) = match &f.problem {
                        Some(_) => (format!("{} : hors ligne", f.cfg.name), t.sunken, t.warning_text),
                        None => (format!("{} : dépôt", f.cfg.name), t.sunken, t.text2),
                    };
                    let r = widgets::pill(ui, &text, Some(Icon::Branch), fill, ink, None);
                    if let Some(p) = &f.problem {
                        r.on_hover_text(p.as_str());
                    }
                }
                let problems = mem.folders.iter().filter(|f| f.problem.is_some()).count();
                if problems > 0 {
                    widgets::pill(ui, &format!("{problems} dossier(s) en défaut"), Some(Icon::Warning), t.sunken, t.warning_text, None);
                } else {
                    widgets::pill(ui, "Index à jour", Some(Icon::Check), t.sunken, t.success_text, None);
                }
            });
        });
    }

    /// Le rail : la mémoire en arbre, puis les dossiers de mémoire.
    fn rail_ui(&mut self, ui: &mut Ui, go: &mut Option<Route>, cmd: &mut Option<&'static str>) {
        let t = self.t;
        // le pied : les dossiers de mémoire et leur état
        let full = ui.max_rect();
        let mem = self.mem.as_ref().unwrap();
        let foot_h = 14.0 + 22.0 * mem.folders.len() as f32;
        let foot = Rect::from_min_max(pos2(full.min.x, full.max.y - foot_h), full.max);
        ui.painter().line_segment([foot.left_top(), foot.right_top()], Stroke::new(1.0, t.line));
        for (i, f) in mem.folders.iter().enumerate() {
            let state = if f.problem.is_some() {
                "en défaut"
            } else if !f.cfg.write {
                "lecture seule"
            } else if f.repo.is_some() {
                "git"
            } else {
                "local"
            };
            let row = Rect::from_min_size(pos2(foot.min.x + 14.0, foot.min.y + 7.0 + 22.0 * i as f32), vec2(foot.width() - 26.0, 22.0));
            icons::paint(ui.painter(), Rect::from_center_size(pos2(row.min.x + 6.0, row.center().y), vec2(12.0, 12.0)), if f.repo.is_some() { Icon::Branch } else { Icon::Folder }, t.text2);
            let ink = if f.problem.is_some() { t.warning_text } else { t.text2 };
            ui.painter().text(pos2(row.min.x + 20.0, row.center().y), Align2::LEFT_CENTER, format!("{} · {state}", f.cfg.name), theme::body(theme::CAPTION), ink);
            let tip = match &f.problem {
                Some(p) => format!("{}\n{p}", f.root.display()),
                None => f.root.display().to_string(),
            };
            ui.interact(row, ui.scope_id().with(("folder", i)), Sense::hover()).on_hover_text(tip);
        }
        egui::ScrollArea::vertical().id_salt("rail").max_height(full.height() - foot_h).auto_shrink([false, false]).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 0.0;
            if matches!(self.route, Route::Work | Route::Session(_)) {
                // l'espace Travail : l'Accueil et les séances au-dessus de la mémoire (un seul rail)
                let cur = self.current_session().map(str::to_string);
                seance::rail(ui, &t, &mut self.sessions, self.route == Route::Work, cur.as_deref(), go, cmd);
                ui.add_space(8.0);
            } else {
                ui.add_space(12.0);
                ui.horizontal(|ui| {
                    ui.add_space(14.0);
                    let w = ui.available_width() - 14.0;
                    ui.allocate_ui(vec2(w, theme::CONTROL), |ui| {
                        if widgets::button(ui, &t, Some(Icon::Plus), "Nouvelle note", widgets::Kind::Primary, true).on_hover_text("Ctrl+Alt+N").clicked() {
                            *cmd = Some("new");
                        }
                    });
                });
                ui.add_space(4.0);
            }
            widgets::section(ui, &t, "Mémoire", None);
            let n = self.data.review.len();
            let mut row = Row::new("À relire");
            row.icon = Some(Icon::Inbox);
            row.count = (n > 0).then(|| n.to_string());
            row.selected = self.route == Route::Review;
            if row.show(ui, &t).0.clicked() {
                *go = Some(Route::Review);
            }
            let tree = std::mem::take(&mut self.data.tree);
            for root in &tree {
                let icon = match root.path.as_str() {
                    "me" => Icon::User,
                    "personal" => Icon::Lock,
                    "skills" => Icon::Skill,
                    _ => Icon::Folder,
                };
                self.cat_row(ui, root, 0, Some(icon), go);
            }
            self.data.tree = tree;
            let mut row = Row::new("Bouts de code");
            row.icon = Some(Icon::Code);
            let ns: usize = self.data.snippets.iter().map(|(_, v)| v.len()).sum();
            row.count = Some(ns.to_string());
            row.selected = self.route == Route::Snippets;
            if row.show(ui, &t).0.clicked() {
                *go = Some(Route::Snippets);
            }
            let mut row = Row::new("Étiquettes");
            row.icon = Some(Icon::Tag);
            row.count = Some(self.data.tags.len().to_string());
            row.selected = matches!(self.route, Route::Tags(_));
            if row.show(ui, &t).0.clicked() {
                *go = Some(Route::Tags(None));
            }
            let mut row = Row::new("Graphe");
            row.icon = Some(Icon::Graph);
            row.selected = matches!(self.route, Route::Graph(_));
            if row.show(ui, &t).0.clicked() {
                *go = Some(Route::Graph(None));
            }
            ui.add_space(12.0);
        });
    }

    fn cat_row(&mut self, ui: &mut Ui, c: &Cat, depth: usize, icon: Option<Icon>, go: &mut Option<Route>) {
        let t = self.t;
        let open = self.open.contains(&c.path);
        let mut row = Row::new(&c.label);
        row.icon = icon;
        row.count = Some(c.count.to_string());
        if depth > 0 {
            row.indent = 8.0 + 14.0 * (depth - 1) as f32;
            if c.children.is_empty() {
                row.indent += 18.0;
                row.dot = Some(t.domain_color(c.name()));
            } else {
                row.chevron = Some(open);
            }
            if depth == 1 && c.path.starts_with("projects/") {
                row.chevron = None;
                row.dot = Some(t.domain_color(c.name()));
            }
        }
        let here = match &self.route {
            Route::Cat(p) => *p == c.path,
            Route::Note { path, .. } => model::dir_of(path) == c.path && !(c.path.matches('/').count() == 0 && depth == 0),
            _ => false,
        };
        row.selected = here;
        let (resp, chev) = row.show(ui, &t);
        if chev {
            if open {
                self.open.remove(&c.path);
            } else {
                self.open.insert(c.path.clone());
            }
        } else if resp.clicked() {
            *go = Some(Route::Cat(c.path.clone()));
            if !c.children.is_empty() && !open {
                self.open.insert(c.path.clone());
            }
        }
        let show_children = (depth == 0 && (c.path == "domains" || c.path == "projects" || c.path == "skills" || c.path.is_empty()) && open) || (depth > 0 && open);
        if show_children && !(depth == 1 && c.path.starts_with("projects/")) {
            for ch in &c.children {
                self.cat_row(ui, ch, depth + 1, None, go);
            }
        }
    }

    /// La barre d'état : l'enregistrement, le chemin, les mots.
    fn status(&mut self, ui: &mut Ui) {
        let t = self.t;
        ui.horizontal_centered(|ui| {
            ui.spacing_mut().item_spacing.x = 16.0;
            match (&self.route, &self.editor) {
                (Route::Note { .. }, Some(ed)) => {
                    widgets::text(ui, &ed.state_text(), theme::body(theme::CAPTION), t.text2);
                    widgets::text(ui, &format!("{}:{}", ed.folder, ed.path), theme::body(theme::CAPTION), t.text2);
                    widgets::text(ui, &format!("{} mots", crate::md::words(&ed.body)), theme::body(theme::CAPTION), t.text2);
                    widgets::text(ui, ed.mode_text(), theme::body(theme::CAPTION), t.text3);
                }
                (Route::Work | Route::Session(_), _) => {
                    let n = self.sessions.list.len();
                    widgets::text(ui, &format!("{n} séance{}", if n > 1 { "s" } else { "" }), theme::body(theme::CAPTION), t.text2);
                    match self.sessions.working() {
                        0 => {}
                        1 => drop(widgets::text(ui, "un agent travaille", theme::body(theme::CAPTION), t.text2)),
                        n => drop(widgets::text(ui, &format!("{n} agents travaillent"), theme::body(theme::CAPTION), t.text2)),
                    }
                }
                (Route::Brief(_), _) => {
                    let home = self.mem.as_ref().and_then(|m| m.places.home.clone());
                    widgets::text(ui, &self.brief.status(home.as_deref()).unwrap_or_default(), theme::body(theme::CAPTION), t.text2);
                }
                (Route::Graph(_), _) => {
                    widgets::text(ui, "Glisser pour déplacer · molette pour zoomer · clic pour ouvrir", theme::body(theme::CAPTION), t.text2);
                }
                (Route::Cat(_), _) if self.views.saved.is_some() => {
                    widgets::text(ui, self.views.saved.as_deref().unwrap_or(""), theme::body(theme::CAPTION), t.text2);
                }
                _ => {
                    let n = self.data.all.iter().filter(|m| !model::hidden(&m.path)).count();
                    widgets::text(ui, &format!("{n} notes"), theme::body(theme::CAPTION), t.text2);
                }
            }
        });
    }

    fn toast_ui(&mut self, ctx: &egui::Context) {
        let now = ctx.input(|i| i.time);
        if let Some((_, at)) = &mut self.toast {
            if *at == 0.0 {
                *at = now;
            }
        }
        let Some((text, at)) = self.toast.clone() else { return };
        if now - at > 4.0 {
            self.toast = None;
            return;
        }
        ctx.request_repaint_after(Duration::from_millis(500));
        let t = self.t;
        egui::Area::new(egui::Id::unique("toast")).anchor(Align2::CENTER_BOTTOM, [0.0, -40.0]).order(egui::Order::Tooltip).show(ctx, |ui| {
            Frame::new().fill(t.menu).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(14, 8)).show(ui, |ui| {
                widgets::text(ui, &text, theme::body(theme::SMALL), t.text1);
            });
        });
    }
}

/// Travail / Mémoire : les deux espaces ; rend la commande de celui qu'on choisit.
fn segmented(ui: &mut Ui, t: &Tokens, work: bool) -> Option<&'static str> {
    let (rect, _) = ui.allocate_exact_size(vec2(220.0, theme::CONTROL), Sense::hover());
    let p = ui.painter();
    p.rect(rect, CornerRadius::same(theme::RADIUS), t.raised, Stroke::new(1.0, t.line_strong), StrokeKind::Inside);
    let left = Rect::from_min_max(rect.min, pos2(rect.center().x, rect.max.y)).shrink(1.0);
    let right = Rect::from_min_max(pos2(rect.center().x, rect.min.y), rect.max).shrink(1.0);
    let mut out = None;
    for (r, label, on, corners, cmd, key) in [
        (left, "Travail", work, CornerRadius { nw: 7, sw: 7, ne: 0, se: 0 }, "work", "Ctrl+1"),
        (right, "Mémoire", !work, CornerRadius { nw: 0, sw: 0, ne: 7, se: 7 }, "memory", "Ctrl+2"),
    ] {
        let resp = ui.interact(r, ui.scope_id().with(("space", label)), Sense::click());
        let p = ui.painter();
        if on {
            p.rect_filled(r, corners, t.accent);
        } else if resp.hovered() {
            p.rect_filled(r, corners, t.hover);
        }
        p.text(r.center(), Align2::CENTER_CENTER, label, theme::body(theme::SMALL), if on { t.on_accent } else { t.text2 });
        if resp.on_hover_text(key).on_hover_cursor(egui::CursorIcon::PointingHand).clicked() && !on {
            out = Some(cmd);
        }
    }
    out
}

/// Les trois boutons de Windows (46 px de large, la hauteur de la bande) : réduire, agrandir ou rétablir, fermer.
fn window_buttons(ui: &mut Ui, t: &Tokens) {
    use crate::host::{window, WindowCmd};
    let maximized = ui.ctx().input(|i| i.viewport().maximized.unwrap_or(false));
    // (de droite à gauche)
    for which in [WindowCmd::Close, WindowCmd::ToggleMaximize, WindowCmd::Minimize] {
        let (rect, resp) = ui.allocate_exact_size(vec2(46.0, theme::BAND), Sense::click());
        let p = ui.painter();
        let close = which == WindowCmd::Close;
        if resp.hovered() {
            p.rect_filled(rect, 0.0, if close { t.danger } else { t.hover });
        }
        let ink = if close && resp.hovered() { t.on_accent } else { t.text1 };
        let s = Stroke::new(1.0, ink);
        let c = rect.center();
        match which {
            WindowCmd::Minimize => {
                p.line_segment([c + vec2(-5.0, 0.5), c + vec2(5.0, 0.5)], s);
            }
            WindowCmd::ToggleMaximize if maximized => {
                p.rect_stroke(Rect::from_center_size(c + vec2(-1.0, 1.0), vec2(8.0, 8.0)), 1.0, s, StrokeKind::Inside);
                p.line_segment([c + vec2(-3.0, -5.0), c + vec2(5.0, -5.0)], s);
                p.line_segment([c + vec2(5.0, -5.0), c + vec2(5.0, 3.0)], s);
            }
            WindowCmd::ToggleMaximize => {
                p.rect_stroke(Rect::from_center_size(c, vec2(10.0, 10.0)), 1.0, s, StrokeKind::Inside);
            }
            _ => {
                p.line_segment([c + vec2(-5.0, -5.0), c + vec2(5.0, 5.0)], s);
                p.line_segment([c + vec2(-5.0, 5.0), c + vec2(5.0, -5.0)], s);
            }
        }
        let tip = match which {
            WindowCmd::Minimize => "Réduire",
            WindowCmd::ToggleMaximize if maximized => "Niveau inférieur",
            WindowCmd::ToggleMaximize => "Agrandir",
            _ => "Fermer",
        };
        if resp.on_hover_text(tip).clicked() {
            window(which);
        }
    }
}

/// Sans cadre du système : les bords et les coins (5 px) se tirent pour changer la taille.
fn resize_edges(ctx: &egui::Context) {
    use egui::viewport::ResizeDirection as D;
    if ctx.input(|i| i.viewport().maximized.unwrap_or(false)) {
        return;
    }
    let Some(pos) = ctx.input(|i| i.pointer.hover_pos()) else { return };
    let r = ctx.content_rect();
    let e = 5.0;
    let (l, rt, tp, b) = (pos.x - r.min.x < e, r.max.x - pos.x < e, pos.y - r.min.y < e, r.max.y - pos.y < e);
    let dir = match (l, rt, tp, b) {
        (true, _, true, _) => D::NorthWest,
        (_, true, true, _) => D::NorthEast,
        (true, _, _, true) => D::SouthWest,
        (_, true, _, true) => D::SouthEast,
        (true, ..) => D::West,
        (_, true, ..) => D::East,
        (_, _, true, _) => D::North,
        (.., true) => D::South,
        _ => return,
    };
    ctx.set_cursor_icon(match dir {
        D::NorthWest | D::SouthEast => egui::CursorIcon::ResizeNwSe,
        D::NorthEast | D::SouthWest => egui::CursorIcon::ResizeNeSw,
        D::West | D::East => egui::CursorIcon::ResizeHorizontal,
        _ => egui::CursorIcon::ResizeVertical,
    });
    if ctx.input(|i| i.pointer.primary_pressed()) {
        crate::host::window(crate::host::WindowCmd::Resize(dir));
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::session::{Live, Phase, Stored};
    use cortex_agents::{PermKind, PermOption, Permission, ToolCall};

    fn pass(ctx: &egui::Context, app: &mut App, keys: &[(Key, bool)]) {
        let events = keys.iter().map(|&(key, pressed)| egui::Event::Key { key, physical_key: None, pressed, repeat: false, modifiers: Modifiers::NONE }).collect();
        let screen = Rect::from_min_size(pos2(0.0, 0.0), vec2(1280.0, 800.0));
        let mut out = ctx.run_ui(egui::RawInput { screen_rect: Some(screen), events, focused: true, ..Default::default() }, |ui| app.ui(ui));
        out.textures_delta.clear();
        let _ = crate::host::take();
    }

    /// Une séance affichée, dont l'agent attend un accord.
    fn asking(name: &str) -> (std::path::PathBuf, egui::Context, App) {
        let dir = std::env::temp_dir().join(format!("cortex-keys-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let places = Places { home: Some(dir.clone()), public: None, config_dir: dir.join("c"), data_dir: dir.join("d"), default_memory: dir.join("m").to_string_lossy().into_owned() };
        let config = Config::load(&places).unwrap();
        let mem = Memory::open(places, config).unwrap();
        let ctx = egui::Context::default();
        let mut app = App::with(&ctx, Some(mem), None, Box::new(|| false));
        let mut s = Stored::default();
        s.meta.id = "s1".into();
        s.meta.title = "Pousser".into();
        s.meta.agent = "claude-code".into();
        let mut live = Live::open(&dir.join("d/sessions"), s);
        live.phase = Phase::Asking(Box::new(Permission {
            request: "r1".into(),
            tool: ToolCall { title: "Bash : git push".into(), ..Default::default() },
            options: vec![
                PermOption { id: "allow".into(), label: "Oui".into(), kind: PermKind::AllowOnce },
                PermOption { id: "deny".into(), label: "Non".into(), kind: PermKind::RejectOnce },
            ],
        }));
        app.sessions.put(live);
        app.navigate(Route::Session(Some("s1".into())));
        pass(&ctx, &mut app, &[]);
        (dir, ctx, app)
    }

    /// Entrée et Échap dans une boîte ouverte au-dessus d'une séance ne répondent pas à sa demande d'accord.
    #[test]
    fn keys_of_a_dialog_do_not_answer_the_agent() {
        let waits = |app: &App| matches!(app.sessions.phase("s1"), Some(Phase::Asking(_)));
        for (i, what) in ["new-session", "commands", "capture", "folders", "import"].iter().enumerate() {
            for key in [Key::Enter, Key::Escape] {
                let (dir, ctx, mut app) = asking(&format!("{i}{key:?}"));
                app.command(what);
                pass(&ctx, &mut app, &[]);
                pass(&ctx, &mut app, &[(key, true)]);
                // (la touche reste enfoncée pendant que la boîte se ferme)
                for _ in 0..3 {
                    pass(&ctx, &mut app, &[(key, true)]);
                }
                assert!(waits(&app), "{what} : {key:?} a répondu à l'agent");
                let _ = std::fs::remove_dir_all(&dir);
            }
        }
        // sans boîte, la touche répond
        let (dir, ctx, mut app) = asking("plain");
        assert_eq!(app.sessions.waiting(), 1);
        pass(&ctx, &mut app, &[(Key::Enter, true)]);
        assert!(!waits(&app));
        // dans l'Accueil, Entrée n'accorde rien
        let (dir2, ctx, mut app) = asking("work");
        app.navigate(Route::Work);
        pass(&ctx, &mut app, &[]);
        pass(&ctx, &mut app, &[(Key::Enter, true)]);
        assert!(waits(&app));
        let _ = (std::fs::remove_dir_all(&dir), std::fs::remove_dir_all(&dir2));
    }
}
