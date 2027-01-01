//! L'espace Séance (écrans b, c, m de docs/maquettes/cortex) : le fil d'une séance avec un agent (ses messages, ses
//! appels d'outils, ceux de la mémoire teintés, les changements de fichiers, la demande d'accord), le composeur
//! (`@` joint une note), le panneau « Ce que l'agent sait » (le briefing reçu par parties, les notes lues et
//! proposées pendant la séance), « Nouvelle séance » (Ctrl+N) et « Clore » (l'agent propose les notes à garder).
//! La logique est dans session.rs.

use std::collections::{HashMap, HashSet};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use egui::{pos2, vec2, Align, Align2, Color32, CornerRadius, Frame, Key, Layout, Margin, Modifiers, Rect, Sense, Stroke, StrokeKind, Ui};

use cortex_agents::prep::{self, agents, AgentDef, System};
use cortex_agents::vault::{self, Vault};
use cortex_agents::vibe;
use cortex_agents::{Attachment, Engine, PermKind};
use cortex_core::{Brief, Memory, Proposal, Viewer};

use crate::app::{Cx, Route};
use crate::host;
use crate::icons::{self, Icon};
use crate::model;
use crate::session::{self, Candidate, Item, Live, Meta, NewSession, Phase, Stored, Tool};
use crate::theme::{self, Tokens};
use crate::views::work;
use crate::widgets::{self, Kind, Row};

/// Le texte du composeur d'une séance et les notes jointes (`dossier:chemin`, titre).
#[derive(Default)]
struct Composer {
    text: String,
    notes: Vec<(String, String)>,
    focus: bool,
    /// le choix dans la liste de `@`
    sel: usize,
}

/// La boîte « Nouvelle séance ».
struct NewDialog {
    agent: usize,
    cwd: String,
    memory_tools: bool,
    propose_at_end: bool,
    /// le briefing de l'agent et du dossier choisis (refait quand ils changent)
    brief: Option<Result<Brief, String>>,
    for_: (usize, String),
    project: Option<String>,
    show_brief: bool,
    error: Option<String>,
    /// Vibe ou l'agent intégré : leurs modèles (lus quand on choisit l'agent), celui de la séance (None : celui de
    /// Vibe ; l'agent intégré a toujours le sien)
    vibe: Option<vibe::Config>,
    vibe_model: Option<String>,
    /// « Ajouter un point d'accès compatible OpenAI »
    endpoint: Option<EndpointForm>,
    /// (Vibe sous Korin) le coffre à secrets de Cortex, lu avec les modèles, et fermé ; la clé tapée quand elle manque
    vault: Option<Vault>,
    vault_locked: bool,
    key: String,
    key_error: Option<String>,
    /// une consolidation (§7.3) : le résumé du projet (`dossier:chemin`) et son titre ; sa consigne part au démarrage
    consolidate: Option<(String, String)>,
}

/// Un point d'accès compatible OpenAI à ajouter à Vibe.
#[derive(Default)]
struct EndpointForm {
    url: String,
    name: String,
    /// le nom a été tapé (sinon il suit l'adresse)
    named: bool,
    key: String,
    model: String,
    error: Option<String>,
}

/// Les séances : la liste gardée, celles qui sont ouvertes, les boîtes.
pub struct Sessions {
    dir: Option<PathBuf>,
    pub list: Vec<Meta>,
    lives: HashMap<String, Live>,
    composers: HashMap<String, Composer>,
    new: Option<NewDialog>,
    /// les parties du briefing dépliées dans le panneau
    open_parts: HashSet<String>,
    /// les appels d'outils dépliés
    open_tools: HashSet<String>,
    show_all: bool,
    sys: System,
    listed: Instant,
    /// la séance en cours de clôture
    closing: Option<String>,
    /// la séance à supprimer (la boîte qui le demande)
    deleting: Option<String>,
    /// la dernière réponse donnée depuis l'Accueil
    pub answered: Option<Instant>,
    /// le dernier mot de l'agent des séances gardées (celui de leur dernier signe), pour l'Accueil
    said: HashMap<String, (i64, String)>,
}

impl Sessions {
    pub fn new(data_dir: Option<&Path>) -> Sessions {
        let dir = data_dir.map(session::dir);
        let list = dir.as_deref().map(Stored::list).unwrap_or_default();
        Sessions {
            dir,
            list,
            lives: HashMap::new(),
            composers: HashMap::new(),
            new: None,
            open_parts: HashSet::new(),
            open_tools: HashSet::new(),
            show_all: false,
            sys: System::detect(),
            listed: Instant::now(),
            closing: None,
            deleting: None,
            answered: None,
            said: HashMap::new(),
        }
    }

    /// La dernière séance (pour « Séances » sans séance choisie).
    pub fn last(&self) -> Option<String> {
        self.list.first().map(|m| m.id.clone())
    }

    pub fn title_of(&self, id: &str) -> Option<String> {
        self.lives.get(id).map(|l| l.s.meta.title.clone()).or_else(|| self.list.iter().find(|m| m.id == id).map(|m| m.title.clone()))
    }

    /// Un agent tourne (la fermeture de l'app l'arrête).
    pub fn running(&self) -> bool {
        self.lives.values().any(Live::running)
    }

    /// Les séances rangées pour l'Accueil.
    pub fn board(&mut self, today: i64) -> work::Board {
        let mut entries = Vec::new();
        for m in &self.list {
            let live = self.lives.get(&m.id);
            let recent = m.updated.div_euclid(86400) >= today - 1;
            if live.is_none() && !recent || m.title.is_empty() {
                continue;
            }
            let said = match live {
                Some(l) => work::plain(l.s.last_agent_text()),
                None => match (self.said.get(&m.id), &self.dir) {
                    (Some((at, s)), _) if *at == m.updated => s.clone(),
                    (_, Some(dir)) => {
                        let s = Stored::load(dir, &m.id).map(|s| work::plain(s.last_agent_text())).unwrap_or_default();
                        self.said.insert(m.id.clone(), (m.updated, s.clone()));
                        s
                    }
                    _ => String::new(),
                },
            };
            entries.push(work::entry(live.map_or(m, |l| &l.s.meta), live, &said));
        }
        work::Board::of(entries, today)
    }

    /// Ce qui attend l'utilisateur.
    pub fn waiting(&self) -> usize {
        self.lives.values().filter(|l| work::state(l).waits()).count()
    }

    /// Les agents qui travaillent (un agent au repos tourne encore, mais ne fait rien).
    pub fn working(&self) -> usize {
        self.lives.values().filter(|l| work::state(l) == work::State::Running).count()
    }

    #[cfg(test)]
    pub fn put(&mut self, l: Live) {
        self.list.insert(0, l.s.meta.clone());
        self.lives.insert(l.s.meta.id.clone(), l);
    }

    pub fn phase(&self, id: &str) -> Option<&Phase> {
        self.lives.get(id).map(|l| &l.phase)
    }

    /// Une réponse à la demande d'accord d'une séance, depuis l'Accueil.
    pub fn answer(&mut self, id: &str, option: &str, label: &str) {
        if let Some(l) = self.lives.get_mut(id) {
            l.answer(option, label, None);
        }
    }

    /// Ouvre la boîte « Nouvelle séance ».
    pub fn open_new(&mut self, mem: &Memory) {
        let last = self.list.first();
        let agent = last.and_then(|m| agents().iter().position(|a| a.id == m.agent)).unwrap_or(0);
        // (l'agent intégré : le modèle de la dernière séance)
        let model = last.filter(|m| m.agent == "openai").and_then(|m| m.chosen_model.clone());
        let cwd = last.map(|m| m.cwd.clone()).unwrap_or_else(|| {
            mem.places.home.as_ref().map(|h| h.to_string_lossy().into_owned()).unwrap_or_else(|| self.sys.home.to_string_lossy().into_owned())
        });
        self.new = Some(NewDialog {
            agent,
            cwd,
            memory_tools: true,
            propose_at_end: true,
            brief: None,
            for_: (usize::MAX, String::new()),
            project: None,
            show_brief: false,
            error: None,
            vibe: None,
            vibe_model: model,
            endpoint: None,
            vault: None,
            vault_locked: false,
            key: String::new(),
            key_error: None,
            consolidate: None,
        });
    }

    /// Ouvre « Nouvelle séance » pour consolider un projet : l'agent des réglages, le dossier du projet, la consigne
    /// préparée (envoyée au démarrage).
    pub fn open_consolidate(&mut self, mem: &Memory, summary: &str, title: &str, cwd: Option<PathBuf>) {
        self.open_new(mem);
        if let Some(d) = self.new.as_mut() {
            let id = mem.config.consolidate.agent();
            d.agent = agents().iter().position(|a| a.id == id).unwrap_or(0);
            d.vibe_model = None;
            if let Some(c) = cwd {
                d.cwd = c.to_string_lossy().into_owned();
            }
            d.propose_at_end = false;
            d.consolidate = Some((summary.to_string(), title.to_string()));
        }
    }

    pub fn dialog_open(&self) -> bool {
        self.new.is_some() || self.closing.is_some() || self.deleting.is_some()
    }

    /// « Supprimer la séance… » : la boîte qui le demande.
    pub fn ask_delete(&mut self, id: &str) {
        if self.list.iter().any(|m| m.id == id) || self.lives.contains_key(id) {
            self.deleting = Some(id.to_string());
        }
    }

    /// Supprime une séance : l'agent arrêté, son fil, son briefing et sa conversation effacés. La mémoire ne change
    /// pas (ce que l'agent a proposé reste dans « À relire »).
    pub fn delete(&mut self, id: &str) -> Result<(), String> {
        if let Some(mut l) = self.lives.remove(id) {
            l.stop();
        }
        self.composers.remove(id);
        let prefix = format!("{id}/");
        self.open_parts.retain(|k| !k.starts_with(&prefix));
        if let Some(dir) = &self.dir {
            for name in [format!("{id}.json"), format!("{id}.json.tmp"), format!("{id}.brief.md"), format!("{id}.chat.json")] {
                match std::fs::remove_file(dir.join(&name)) {
                    Ok(()) => {}
                    Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
                    Err(e) => return Err(format!("{name} : {e}")),
                }
            }
        }
        self.relist();
        Ok(())
    }

    /// Le menu « Séance » : supprimer possible.
    pub fn can_delete(&self, id: Option<&str>) -> bool {
        id.is_some_and(|i| self.lives.contains_key(i) || self.list.iter().any(|m| m.id == i))
    }

    /// « Clore » la séance.
    pub fn close(&mut self, id: &str) {
        if let Some(l) = self.lives.get_mut(id) {
            l.close();
            self.closing = Some(id.to_string());
        } else if let Some(dir) = &self.dir {
            // (sans agent : rien à demander, la séance est close)
            if let Ok(mut s) = Stored::load(dir, id) {
                s.meta.closed = true;
                let _ = s.save(dir);
            }
            self.relist();
        }
    }

    fn relist(&mut self) {
        if let Some(d) = &self.dir {
            self.list = Stored::list(d);
            // (les séances ouvertes : leur état à jour, même avant d'être écrites)
            for m in self.list.iter_mut() {
                if let Some(l) = self.lives.get(&m.id) {
                    *m = l.s.meta.clone();
                }
            }
        }
        self.listed = Instant::now();
    }

    /// Les événements des agents ; la liste relue quand elle a changé.
    pub fn pump(&mut self) {
        let mut changed = false;
        for l in self.lives.values_mut() {
            changed |= l.pump();
        }
        if changed || self.listed.elapsed() > Duration::from_secs(10) {
            self.relist();
        }
    }

    /// À la fermeture de l'app : les agents arrêtés, les séances écrites.
    pub fn shutdown(&mut self) {
        for l in self.lives.values_mut() {
            l.stop();
            l.save();
        }
    }

    fn cortex(&self) -> String {
        let beside = std::env::current_exe().ok().and_then(|p| p.parent().map(Path::to_path_buf));
        self.sys.cortex(beside.as_deref())
    }

    /// La séance ouverte (lue du disque au besoin).
    fn live(&mut self, id: &str) -> Option<&mut Live> {
        if !self.lives.contains_key(id) {
            let dir = self.dir.clone()?;
            let s = Stored::load(&dir, id).ok()?;
            self.lives.insert(id.to_string(), Live::open(&dir, s));
        }
        self.lives.get_mut(id)
    }

    /// Le menu « Séance » : (nouvelle, clore) possibles.
    pub fn can_close(&self, id: Option<&str>) -> bool {
        id.is_some_and(|i| self.lives.get(i).is_some_and(|l| !l.s.meta.closed) || self.list.iter().any(|m| m.id == i && !m.closed))
    }
}

// ---- le rail ---------------------------------------------------------------------------------------------------

/// Le haut du rail dans l'espace Séances : « Nouvelle séance », les séances récentes.
pub fn rail(ui: &mut Ui, t: &Tokens, ss: &mut Sessions, home: bool, current: Option<&str>, go: &mut Option<Route>, cmd: &mut Option<&'static str>) {
    ui.add_space(12.0);
    ui.horizontal(|ui| {
        ui.add_space(14.0);
        let w = ui.available_width() - 14.0;
        ui.allocate_ui(vec2(w, theme::CONTROL), |ui| {
            if widgets::button(ui, t, Some(Icon::Plus), "Nouvelle séance", Kind::Primary, true).on_hover_text("Ctrl+N").clicked() {
                *cmd = Some("new-session");
            }
        });
    });
    ui.add_space(4.0);
    let n = ss.waiting();
    let mut row = Row::new("Accueil");
    row.icon = Some(Icon::Home);
    row.count = (n > 0).then(|| n.to_string());
    row.selected = home;
    if row.show(ui, t).0.clicked() {
        *go = Some(Route::Work);
    }
    // « Séances » et « tout voir »
    let w = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(vec2(w, 30.0), Sense::hover());
    ui.painter().text(pos2(rect.min.x + 14.0, rect.max.y - 9.0), Align2::LEFT_BOTTOM, "Séances", theme::body(theme::CAPTION), t.text3);
    if ss.list.len() > 5 {
        let label = if ss.show_all { "moins" } else { "tout voir" };
        let g = ui.painter().layout_no_wrap(label.into(), theme::body(theme::CAPTION), t.text2);
        let r = Rect::from_min_size(pos2(rect.max.x - 12.0 - g.size().x, rect.max.y - 9.0 - g.size().y), g.size());
        let resp = ui.interact(r, ui.scope_id().with("all"), Sense::click());
        ui.painter().galley(r.min, g, if resp.hovered() { t.accent_text } else { t.text2 });
        if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
            ss.show_all = !ss.show_all;
        }
    }
    if ss.list.is_empty() {
        ui.horizontal(|ui| {
            ui.add_space(14.0);
            widgets::text(ui, "Aucune séance encore", theme::body(theme::SMALL), t.text3);
        });
    }
    let today = cortex_core::date::today();
    let n = if ss.show_all { ss.list.len() } else { ss.list.len().min(5) };
    let mut ask: Option<(&str, String)> = None;
    for m in ss.list.iter().take(n) {
        let now = ss.lives.get(&m.id).map(work::state);
        let agent = prep::agent(&m.agent).map(|a| a.label).unwrap_or("agent");
        let place = m.project_title.clone().unwrap_or_else(|| short_dir(&m.cwd));
        let state = match now {
            Some(s) if s.waits() => "t'attend".to_string(),
            Some(work::State::Running) => "en cours".to_string(),
            _ => session::when(m.updated, today),
        };
        let sub = format!("{place} · {agent} · {state}");
        let title = if m.title.is_empty() { "Séance sans message".to_string() } else { m.title.clone() };
        let mut row = Row::new(&title);
        row.dot = Some(t.agent_color(&m.agent));
        row.sub = Some(&sub);
        row.selected = current == Some(m.id.as_str());
        let resp = row.show(ui, t).0;
        if resp.clicked() {
            *go = Some(Route::Session(Some(m.id.clone())));
        }
        // le menu du clic droit
        resp.context_menu(|ui| {
            ui.set_min_width(200.0);
            if ui.button("Ouvrir").clicked() {
                *go = Some(Route::Session(Some(m.id.clone())));
            }
            if !m.closed && ui.button("Clore la séance…").clicked() {
                *go = Some(Route::Session(Some(m.id.clone())));
                ask = Some(("close", m.id.clone()));
            }
            ui.separator();
            if ui.button(egui::RichText::new("Supprimer la séance…").color(t.danger_text)).clicked() {
                ask = Some(("delete", m.id.clone()));
            }
        });
    }
    match ask {
        Some(("close", id)) => ss.close(&id),
        Some((_, id)) => ss.ask_delete(&id),
        None => {}
    }
}

pub fn short_dir(p: &str) -> String {
    let p = p.trim_end_matches(['/', '\\']);
    p.rsplit(['/', '\\']).next().unwrap_or(p).to_string()
}

/// Un chemin montré : `HOME:/…` pour le dossier personnel.
pub fn show_path(cwd: &str, home: Option<&Path>) -> String {
    if let Some(h) = home {
        let h = h.to_string_lossy();
        let h = h.trim_end_matches(['/', '\\']);
        if !h.is_empty() && cwd.starts_with(h) {
            return format!("HOME:/{}", cwd[h.len()..].trim_start_matches(['/', '\\']).replace('\\', "/"));
        }
    }
    cwd.to_string()
}

// ---- la séance -------------------------------------------------------------------------------------------------

/// Le contenu : la séance choisie, ou l'invitation à en commencer une.
pub fn show(ui: &mut Ui, cx: &mut Cx, ss: &mut Sessions, id: Option<&str>) {
    let t = cx.t;
    let Some(id) = id.filter(|i| ss.live(i).is_some()) else {
        empty(ui, cx, ss);
        return;
    };
    let home = cx.mem.places.home.clone();
    let waker = session::waker(ui.ctx());
    let cortex = ss.cortex();
    let sys = ss.sys.clone();
    let live = ss.lives.get_mut(id).unwrap();
    let composer = ss.composers.entry(id.to_string()).or_insert_with(|| Composer { focus: true, ..Default::default() });
    let full = ui.max_rect();

    // l'en-tête
    let head = Rect::from_min_size(full.min, vec2(full.width(), theme::BAR));
    {
        let p = ui.painter();
        p.rect_filled(head, 0.0, t.surface);
        p.line_segment([head.left_bottom(), head.right_bottom()], Stroke::new(1.0, t.line));
        let m = &live.s.meta;
        p.circle_filled(pos2(head.min.x + 24.0, head.center().y), 4.0, t.agent_color(&m.agent));
        let title = if m.title.is_empty() { "Nouvelle séance".to_string() } else { m.title.clone() };
        let g = p.layout_no_wrap(widgets::ellipsis(ui, &title, &theme::bold(theme::TEXT), head.width() * 0.45), theme::bold(theme::TEXT), t.text1);
        let x = head.min.x + 38.0;
        let tw = g.size().x;
        p.galley(pos2(x, head.center().y - g.size().y / 2.0), g, t.text1);
        let place = format!("{}{}", m.project_title.as_ref().map(|p| format!("{p} · ")).unwrap_or_default(), show_path(&m.cwd, home.as_deref()));
        p.text(pos2(x + tw + 10.0, head.center().y), Align2::LEFT_CENTER, place, theme::body(theme::SMALL), t.text2);
    }
    let mut action: Option<&'static str> = None;
    ui.scope_builder(egui::UiBuilder::new().max_rect(head.shrink2(vec2(12.0, 0.0))), |ui| {
        ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
            let m = ui.add(egui::Button::new(egui::RichText::new("···").color(t.text2)).frame(false));
            egui::Popup::menu(&m).show(|ui| {
                ui.set_min_width(220.0);
                if !live.running() && ui.button("Reprendre la séance").clicked() {
                    action = Some("resume");
                }
                if live.running() && ui.button("Arrêter l'agent").clicked() {
                    action = Some("stop");
                }
                if !live.s.meta.closed && ui.button("Clore la séance…").clicked() {
                    action = Some("close");
                }
                ui.separator();
                if ui.button(egui::RichText::new("Supprimer la séance…").color(t.danger_text)).clicked() {
                    action = Some("delete");
                }
            });
            ui.add_space(6.0);
            let badge = live.badge();
            match &live.phase {
                Phase::Asking(_) => {
                    widgets::pill(ui, &badge, Some(Icon::Clock), t.sunken, t.warning_text, None);
                }
                _ if live.s.meta.closed => {
                    widgets::pill(ui, "Séance close", Some(Icon::Check), t.sunken, t.text2, None);
                }
                _ => {
                    widgets::pill(ui, &badge, None, t.sunken, t.text2, None);
                }
            }
        });
    });

    // le composeur, en bas
    let comp_h = 96.0 + if composer.notes.is_empty() { 0.0 } else { 34.0 };
    let comp = Rect::from_min_max(pos2(full.min.x, full.max.y - comp_h), full.max);
    let body = Rect::from_min_max(pos2(full.min.x, head.max.y), pos2(full.max.x, comp.min.y));
    let width = (body.width() - 64.0).clamp(300.0, 900.0);

    // le fil
    let mut keep: Option<String> = None;
    let mut open_note: Option<String> = None;
    ui.scope_builder(egui::UiBuilder::new().max_rect(body), |ui| {
        egui::ScrollArea::vertical().id_salt(("thread", id)).auto_shrink([false, false]).stick_to_bottom(true).show(ui, |ui| {
            ui.add_space(20.0);
            let left = ((ui.available_width() - width) / 2.0).max(16.0);
            ui.horizontal(|ui| {
                ui.add_space(left);
                ui.vertical(|ui| {
                    ui.set_width(width);
                    ui.spacing_mut().item_spacing.y = 10.0;
                    if live.s.items.is_empty() {
                        intro(ui, &t, live);
                    }
                    for (i, item) in live.s.items.iter().enumerate() {
                        match item {
                            Item::User { text, notes } => user_bubble(ui, &t, text, notes, width),
                            Item::Agent { text } => {
                                if agent_text(ui, &t, ui.scope_id().with(("msg", i)), text, width) {
                                    keep = Some(text.clone());
                                }
                            }
                            Item::Thinking { text } => thinking(ui, &t, text, &mut ss.open_tools, i),
                            Item::Tool(tool) => {
                                if let Some(n) = tool_card(ui, &t, tool, width, &mut ss.open_tools) {
                                    open_note = Some(n);
                                }
                            }
                            Item::Asked { title, answer } => {
                                widgets::text(ui, &format!("{answer} · {title}"), theme::body(theme::CAPTION), t.text3);
                            }
                            Item::Notice { text, error } => {
                                Frame::new().fill(t.sunken).corner_radius(CornerRadius::same(6)).inner_margin(Margin::symmetric(12, 8)).show(ui, |ui| {
                                    ui.set_width(width - 24.0);
                                    widgets::wrapped(ui, text, theme::body(theme::SMALL), if *error { t.danger_text } else { t.text2 });
                                });
                            }
                        }
                    }
                    if let Phase::Asking(p) = live.phase.clone() {
                        if let Some((opt, label, msg)) = permission_card(ui, &t, &live.s.meta.agent, &p, width, Some(&composer.text)) {
                            live.answer(&opt, &label, msg.as_deref());
                            if msg.is_some() {
                                composer.text.clear();
                            }
                        }
                    }
                    if matches!(live.phase, Phase::Working) {
                        ui.horizontal(|ui| {
                            ui.add(egui::Spinner::new().size(14.0).color(t.text2));
                            let who = prep::agent(&live.s.meta.agent).map(|a| a.label).unwrap_or("L'agent");
                            widgets::text(ui, &format!("{who} travaille…"), theme::body(theme::SMALL), t.text2);
                            if widgets::button(ui, &t, Some(Icon::Stop), "Arrêter", Kind::Quiet, true).on_hover_text("Échap").clicked() {
                                live.interrupt();
                            }
                        });
                    }
                    if !live.queue.is_empty() {
                        widgets::text(ui, &format!("{} message(s) en attente de la fin du tour", live.queue.len()), theme::body(theme::CAPTION), t.text3);
                    }
                    ui.add_space(16.0);
                });
            });
        });
    });

    // le composeur
    let sent = composer_ui(ui, cx, composer, live, comp, width);
    if let Some((text, notes)) = sent {
        let attachments: Vec<Attachment> = notes
            .iter()
            .filter_map(|(name, _)| {
                let (f, p) = name.split_once(':')?;
                let raw = cx.mem.read_raw(f, p).ok()?;
                Some(Attachment { name: name.clone(), uri: format!("cortex://{f}/{p}"), text: raw })
            })
            .collect();
        if !live.running() {
            if let Err(e) = live.launch(&sys, cortex.clone(), None, Some(waker.clone())) {
                cx.say(e);
            }
            live.s.meta.closed = false;
        }
        live.send(&text, attachments);
    }

    // les touches : pas celles d'une boîte ouverte au-dessus (Entrée y accorderait une demande qu'on ne voit pas), ni
    // une touche restée enfoncée depuis
    let boxed = ui.ctx().memory(|m| m.top_modal_layer().is_some());
    let (esc, enter, shift_enter) = ui.ctx().input(|i| {
        let fresh = |k: Key| !boxed && i.events.iter().any(|e| matches!(e, egui::Event::Key { key, pressed: true, repeat: false, .. } if *key == k));
        (fresh(Key::Escape), fresh(Key::Enter) && i.modifiers.is_none(), fresh(Key::Enter) && i.modifiers.shift_only())
    });
    if esc && !ss_dialog_open(&live.phase) {
        match &live.phase {
            Phase::Asking(p) => {
                if let Some(o) = p.options.iter().find(|o| !o.kind.allows()) {
                    let (id, label) = (o.id.clone(), o.label.clone());
                    live.answer(&id, &label, None);
                }
            }
            Phase::Working => live.interrupt(),
            _ => {}
        }
    }
    if let Phase::Asking(p) = &live.phase {
        if composer.text.trim().is_empty() && (enter || shift_enter) {
            let want = if shift_enter { PermKind::AllowAlways } else { PermKind::AllowOnce };
            if let Some(o) = p.options.iter().find(|o| o.kind == want) {
                let (id, label) = (o.id.clone(), o.label.clone());
                live.answer(&id, &label, None);
            }
        }
    }

    match action {
        Some("resume") => {
            live.s.meta.closed = false;
            if let Err(e) = live.launch(&sys, cortex, None, Some(waker)) {
                cx.say(e);
            }
        }
        Some("stop") => live.stop(),
        Some("close") => {
            let id = id.to_string();
            ss.close(&id);
        }
        Some("delete") => ss.ask_delete(id),
        _ => {}
    }
    if let Some(text) = keep {
        keep_in_memory(cx, ss, id, &text);
    }
    if let Some(n) = open_note {
        if let Some((f, p)) = n.split_once(':') {
            cx.go(Route::Note { folder: f.into(), path: p.into() });
        }
    }
}

fn ss_dialog_open(phase: &Phase) -> bool {
    matches!(phase, Phase::Closing | Phase::Proposals(_))
}

/// Avant le premier message : ce que l'agent saura.
fn intro(ui: &mut Ui, t: &Tokens, live: &Live) {
    let m = &live.s.meta;
    let agent = prep::agent(&m.agent).map(|a| a.label).unwrap_or("L'agent");
    widgets::text(ui, &format!("{agent} est prêt."), theme::bold(theme::H3), t.text1);
    let brief = if m.brief_words > 0 {
        format!("Il a reçu un briefing de {} mots sur {} (à droite : ce qu'il contient).", fmt_n(m.brief_words), fmt_n(m.brief_budget))
    } else {
        "Il n'a pas reçu de briefing.".into()
    };
    widgets::wrapped(ui, &brief, theme::body(theme::TEXT), t.text2);
    let tools = if m.memory_tools { "Il peut chercher, lire et proposer des notes (outils memory_*)." } else { "Il n'a pas les outils de la mémoire." };
    widgets::wrapped(ui, tools, theme::body(theme::TEXT), t.text2);
}

/// `5 840`
pub fn fmt_n(n: usize) -> String {
    let s = n.to_string();
    let mut out = String::new();
    for (i, c) in s.chars().enumerate() {
        if i > 0 && (s.len() - i).is_multiple_of(3) {
            out.push('\u{202f}');
        }
        out.push(c);
    }
    out
}

fn user_bubble(ui: &mut Ui, t: &Tokens, text: &str, notes: &[String], width: f32) {
    ui.with_layout(Layout::top_down(Align::Max), |ui| {
        Frame::new().fill(t.sunken).corner_radius(CornerRadius::same(10)).inner_margin(Margin::symmetric(14, 9)).show(ui, |ui| {
            ui.set_max_width(width * 0.8);
            if !notes.is_empty() {
                ui.horizontal_wrapped(|ui| {
                    for n in notes {
                        widgets::pill(ui, n, Some(Icon::Doc), t.accent_light, t.accent_text, None);
                    }
                });
            }
            ui.add(egui::Label::new(egui::RichText::new(text).font(theme::body(theme::PROSE)).color(t.text1)).wrap());
        });
    });
}

/// Un message de l'agent ; rend vrai pour « Garder dans la mémoire ».
fn agent_text(ui: &mut Ui, t: &Tokens, id: egui::Id, text: &str, width: f32) -> bool {
    let top = ui.cursor().min;
    let _ = crate::views::note::markdown(ui, t, id, text.trim(), width);
    let r = Rect::from_min_max(top, pos2(top.x + width, ui.cursor().min.y));
    let hovered = ui.rect_contains_pointer(r.expand(6.0));
    let mut keep = false;
    // l'action au survol, sous le message
    let (rect, resp) = ui.allocate_exact_size(vec2(width, 18.0), Sense::click());
    if hovered || resp.hovered() {
        let p = ui.painter();
        let label = "Garder dans la mémoire";
        icons::paint(p, Rect::from_min_size(pos2(rect.min.x, rect.center().y - 6.0), vec2(12.0, 12.0)), Icon::Inbox, t.text2);
        p.text(pos2(rect.min.x + 17.0, rect.center().y), Align2::LEFT_CENTER, label, theme::body(theme::CAPTION), if resp.hovered() { t.accent_text } else { t.text2 });
        keep = resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked();
    }
    keep
}

fn thinking(ui: &mut Ui, t: &Tokens, text: &str, open: &mut HashSet<String>, i: usize) {
    let key = format!("think{i}");
    let is_open = open.contains(&key);
    let r = widgets::link(ui, t, if is_open { "Réflexion ▾" } else { "Réflexion ▸" }, theme::body(theme::CAPTION));
    if r.clicked() {
        if is_open {
            open.remove(&key);
        } else {
            open.insert(key);
        }
    }
    if is_open {
        widgets::wrapped(ui, text.trim(), theme::body(theme::SMALL), t.text3);
    }
}

/// L'icône d'un outil.
fn tool_icon(tool: &Tool) -> Icon {
    if tool.memory.is_some() {
        return Icon::Sparkle;
    }
    match tool.kind.as_str() {
        "execute" => Icon::Terminal,
        "edit" => Icon::Pencil,
        "read" => Icon::Doc,
        "search" => Icon::Search,
        "fetch" => Icon::Link,
        _ => Icon::Skill,
    }
}

/// Le verbe et l'objet d'un outil (« Lire » `src/…`, « bash » `git status`).
fn tool_label(tool: &Tool) -> (String, String) {
    if let Some(m) = &tool.memory {
        return (m.clone(), tool.memory_subject());
    }
    let s = |k: &str| tool.input.get(k).and_then(|v| v.as_str()).unwrap_or("").to_string();
    match tool.name.as_str() {
        "Read" => ("Lire".into(), s("file_path")),
        "Write" => ("Écrire".into(), s("file_path")),
        "Edit" | "MultiEdit" => ("Modifier".into(), s("file_path")),
        "Bash" => ("bash".into(), s("command").lines().next().unwrap_or("").to_string()),
        "Glob" => ("Glob".into(), s("pattern")),
        "Grep" => ("Grep".into(), s("pattern")),
        "WebFetch" => ("Web".into(), s("url")),
        _ => match tool.title.split_once(" : ").or_else(|| tool.title.split_once(": ")) {
            Some((a, b)) => (a.to_string(), b.to_string()),
            None => (tool.title.clone(), String::new()),
        },
    }
}

/// Une ligne d'appel d'outil (déroulable), ou la carte d'un changement de fichier ; rend la note à ouvrir.
fn tool_card(ui: &mut Ui, t: &Tokens, tool: &Tool, width: f32, open: &mut HashSet<String>) -> Option<String> {
    if let Some((path, old, new)) = &tool.diff {
        diff_card(ui, t, path, old, new, width);
        return None;
    }
    let mem = tool.memory.is_some();
    let (fill, stroke) = if mem { (t.ai_bg, Stroke::NONE) } else { (t.surface, Stroke::new(1.0, t.line)) };
    let (rect, resp) = ui.allocate_exact_size(vec2(width, 32.0), Sense::click());
    let p = ui.painter();
    p.rect(rect, CornerRadius::same(6), if resp.hovered() { theme::mix(fill, t.hover, 0.5) } else { fill }, stroke, StrokeKind::Inside);
    let cy = rect.center().y;
    icons::paint(p, Rect::from_center_size(pos2(rect.min.x + 20.0, cy), vec2(14.0, 14.0)), tool_icon(tool), if mem { t.ai_ink } else { t.text2 });
    let (verb, subject) = tool_label(tool);
    let g = p.layout_no_wrap(verb, theme::body(theme::SMALL), if mem { t.accent_text } else { t.text1 });
    let mut x = rect.min.x + 38.0;
    let vw = g.size().x;
    p.galley(pos2(x, cy - g.size().y / 2.0), g, t.text1);
    x += vw + 8.0;
    let summary = tool.result_summary();
    let sg = p.layout_no_wrap(summary, theme::body(theme::CAPTION), if tool.status == "failed" { t.danger_text } else { t.text2 });
    let sw = sg.size().x;
    p.galley(pos2(rect.max.x - 10.0 - sw, cy - sg.size().y / 2.0), sg, t.text2);
    let font = if mem { theme::body(theme::SMALL) } else { theme::mono(theme::CODE) };
    let subj = widgets::ellipsis(ui, &subject, &font, (rect.max.x - 20.0 - sw - x).max(20.0));
    ui.painter().text(pos2(x, cy), Align2::LEFT_CENTER, subj, font, if mem { t.text1 } else { t.text2 });
    let key = tool.id.clone();
    if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
        if open.contains(&key) {
            open.remove(&key);
        } else {
            open.insert(key.clone());
        }
    }
    let mut go = None;
    if open.contains(&key) {
        Frame::new().fill(t.sunken).corner_radius(CornerRadius::same(6)).inner_margin(Margin::symmetric(12, 8)).show(ui, |ui| {
            ui.set_width(width - 24.0);
            if tool.memory.as_deref() == Some("memory_propose") || tool.memory.as_deref() == Some("memory_read") {
                if let Some(n) = note_in(&tool.output) {
                    if widgets::link(ui, t, &format!("Ouvrir {n}"), theme::body(theme::SMALL)).clicked() {
                        go = Some(n);
                    }
                }
            }
            let out: String = tool.output.lines().take(40).collect::<Vec<_>>().join("\n");
            let shown = if out.is_empty() { serde_json::to_string_pretty(&tool.input).unwrap_or_default() } else { out };
            egui::ScrollArea::vertical().id_salt(("out", &tool.id)).max_height(260.0).show(ui, |ui| {
                ui.add(egui::Label::new(egui::RichText::new(shown).font(theme::mono(theme::CAPTION)).color(t.text2)).wrap());
            });
        });
    }
    go
}

/// La première note `dossier:chemin.md` d'un texte.
fn note_in(s: &str) -> Option<String> {
    s.split(|c: char| c.is_whitespace() || c == '(' || c == ')' || c == ',')
        .find(|w| w.contains(':') && w.ends_with(".md") && !w.contains("://"))
        .map(str::to_string)
}

/// Les lignes d'un changement : le début et la fin communs, puis ce qui part et ce qui vient.
pub fn diff_lines(old: &str, new: &str) -> Vec<(char, String)> {
    let a: Vec<&str> = old.lines().collect();
    let b: Vec<&str> = new.lines().collect();
    let pre = a.iter().zip(&b).take_while(|(x, y)| x == y).count();
    let suf = a[pre..].iter().rev().zip(b[pre..].iter().rev()).take_while(|(x, y)| x == y).count();
    let mut out = Vec::new();
    for l in &a[pre.saturating_sub(2)..pre] {
        out.push((' ', l.to_string()));
    }
    for l in &a[pre..a.len() - suf] {
        out.push(('-', l.to_string()));
    }
    for l in &b[pre..b.len() - suf] {
        out.push(('+', l.to_string()));
    }
    for l in a[a.len() - suf..].iter().take(2) {
        out.push((' ', l.to_string()));
    }
    out
}

fn diff_card(ui: &mut Ui, t: &Tokens, path: &str, old: &str, new: &str, width: f32) {
    let lines = diff_lines(old, new);
    let adds = lines.iter().filter(|l| l.0 == '+').count();
    let dels = lines.iter().filter(|l| l.0 == '-').count();
    Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(6)).show(ui, |ui| {
        ui.set_width(width);
        ui.spacing_mut().item_spacing.y = 0.0;
        let (rect, _) = ui.allocate_exact_size(vec2(width, 34.0), Sense::hover());
        let p = ui.painter();
        icons::paint(p, Rect::from_center_size(pos2(rect.min.x + 20.0, rect.center().y), vec2(14.0, 14.0)), Icon::Pencil, t.text2);
        p.text(pos2(rect.min.x + 38.0, rect.center().y), Align2::LEFT_CENTER, path, theme::mono(theme::CODE), t.text1);
        let del = p.layout_no_wrap(format!("−{dels}"), theme::body(theme::CAPTION), t.danger_text);
        let dw = del.size().x;
        p.galley(pos2(rect.max.x - 10.0 - dw, rect.center().y - del.size().y / 2.0), del, t.danger_text);
        p.text(pos2(rect.max.x - 14.0 - dw, rect.center().y), Align2::RIGHT_CENTER, format!("+{adds}"), theme::body(theme::CAPTION), t.success_text);
        p.line_segment([rect.left_bottom(), rect.right_bottom()], Stroke::new(1.0, t.line));
        for (mark, l) in lines.iter().take(60) {
            let (rect, _) = ui.allocate_exact_size(vec2(width, 20.0), Sense::hover());
            let p = ui.painter();
            let (bg, ink) = match mark {
                '+' => (t.add_bg, t.add_mark),
                '-' => (t.del_bg, t.del_mark),
                _ => (Color32::TRANSPARENT, t.text3),
            };
            p.rect_filled(rect, 0.0, bg);
            if *mark != ' ' {
                p.text(pos2(rect.min.x + 16.0, rect.center().y), Align2::LEFT_CENTER, mark.to_string(), theme::mono(theme::CODE), ink);
            }
            p.text(pos2(rect.min.x + 44.0, rect.center().y), Align2::LEFT_CENTER, l, theme::mono(theme::CODE), t.text1);
        }
        if lines.len() > 60 {
            ui.add_space(4.0);
            ui.horizontal(|ui| {
                ui.add_space(44.0);
                widgets::text(ui, &format!("… {} lignes de plus", lines.len() - 60), theme::body(theme::CAPTION), t.text3);
            });
            ui.add_space(4.0);
        }
    });
}

/// La demande d'accord : (option, libellé, message pour un refus) quand l'utilisateur répond. `typed` : ce qui est
/// écrit dans le composeur de la séance (None dans l'Accueil, où les touches ne répondent pas).
pub fn permission_card(ui: &mut Ui, t: &Tokens, agent: &str, p: &cortex_agents::Permission, width: f32, typed: Option<&str>) -> Option<(String, String, Option<String>)> {
    let keys = typed.is_some();
    let typed = typed.unwrap_or("");
    let who = match agent {
        "claude-code" => "Claude",
        "vibe" => "Vibe",
        "openai" => "Le modèle",
        _ => "L'agent",
    };
    let tool = &p.tool;
    let s = |k: &str| tool.input.get(k).and_then(|v| v.as_str()).unwrap_or("").to_string();
    let (icon, what, detail) = match (tool.memory_tool(), tool.kind.as_str()) {
        (Some("memory_propose"), _) => (Icon::Sparkle, "proposer une note".to_string(), s("title")),
        (Some(m), _) => (Icon::Sparkle, format!("utiliser {m}"), tool.title.clone()),
        (_, "execute") => (Icon::Terminal, "lancer une commande".into(), if s("command").is_empty() { tool.title.clone() } else { s("command") }),
        (_, "edit") => (Icon::Pencil, "modifier un fichier".into(), tool.diff.as_ref().map(|d| d.path.clone()).unwrap_or_else(|| s("file_path"))),
        (_, "read") => (Icon::Doc, "lire".into(), if s("file_path").is_empty() { tool.title.clone() } else { s("file_path") }),
        (_, "fetch") => (Icon::Link, "aller sur le web".into(), if s("url").is_empty() { tool.title.clone() } else { s("url") }),
        _ => (Icon::Skill, format!("utiliser {}", tool.title), compact(&tool.input)),
    };
    let mut out = None;
    Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.accent)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(16)).show(ui, |ui| {
        ui.set_width(width - 34.0);
        ui.horizontal(|ui| {
            widgets::icon(ui, icon, t.text1, 16.0);
            widgets::text(ui, &format!("{who} veut {what}"), theme::bold(theme::TEXT), t.text1);
        });
        ui.add_space(8.0);
        if !detail.is_empty() {
            Frame::new().fill(t.sunken).corner_radius(CornerRadius::same(6)).inner_margin(Margin::symmetric(14, 10)).show(ui, |ui| {
                ui.set_width(width - 62.0);
                ui.add(egui::Label::new(egui::RichText::new(&detail).font(theme::mono(theme::CODE)).color(t.text1)).wrap());
            });
        }
        if let Some(d) = &tool.diff {
            ui.add_space(6.0);
            diff_card(ui, t, &d.path, &d.old, &d.new, width - 34.0);
        }
        ui.add_space(10.0);
        // (une petite fenêtre : les réponses passent à la ligne, aucune ne sort de la carte)
        let hint = "Entrée · Maj+Entrée · Échap";
        let small = theme::body(theme::SMALL);
        let need: f32 = p.options.iter().map(|o| widgets::text_width(ui, &o.label, small.clone()) + 40.0).sum();
        let hint = (keys && need + widgets::text_width(ui, hint, theme::body(theme::CAPTION)) < width - 34.0).then_some(hint);
        let row = if need < width - 34.0 { Layout::left_to_right(Align::Center) } else { Layout::left_to_right(Align::Center).with_main_wrap(true) };
        ui.allocate_ui_with_layout(vec2(width - 34.0, theme::CONTROL), row, |ui| {
            for (i, o) in p.options.iter().enumerate() {
                let kind = if i == 0 && o.kind.allows() { Kind::Primary } else { Kind::Secondary };
                if widgets::button(ui, t, None, &o.label, kind, true).clicked() {
                    let msg = (!o.kind.allows()).then(|| typed.trim().to_string()).filter(|m| !m.is_empty());
                    out = Some((o.id.clone(), o.label.clone(), msg));
                }
            }
            if let Some(h) = hint {
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    widgets::text(ui, h, theme::body(theme::CAPTION), t.text2);
                });
            }
        });
        if !typed.trim().is_empty() {
            ui.add_space(4.0);
            widgets::text(ui, "« Non » enverra ce qui est écrit dans le composeur.", theme::body(theme::CAPTION), t.text3);
        }
    });
    out
}

fn compact(v: &serde_json::Value) -> String {
    let s = v.to_string();
    if s.chars().count() > 300 {
        s.chars().take(300).collect::<String>() + "…"
    } else if s == "null" || s == "{}" {
        String::new()
    } else {
        s
    }
}

/// Le texte après le dernier `@` qui commence un mot (ce qu'on cherche), et sa place.
pub fn at_query(text: &str) -> Option<(usize, &str)> {
    let i = text.rfind('@')?;
    if i > 0 && !text[..i].ends_with(char::is_whitespace) {
        return None;
    }
    let q = &text[i + 1..];
    if q.contains('\n') || q.len() > 40 {
        return None;
    }
    Some((i, q))
}

/// Le composeur ; rend le message envoyé (texte, notes jointes).
fn composer_ui(ui: &mut Ui, cx: &mut Cx, c: &mut Composer, live: &Live, area: Rect, width: f32) -> Option<(String, Vec<(String, String)>)> {
    let t = cx.t;
    ui.painter().line_segment([area.left_top(), area.right_top()], Stroke::new(1.0, t.line));
    let left = area.min.x + ((area.width() - width) / 2.0).max(16.0);
    let boxr = Rect::from_min_size(pos2(left, area.min.y + 12.0), vec2(width, area.height() - 24.0));
    let mut sent = None;
    // les notes que propose `@`
    let picks: Vec<(String, String)> = match at_query(&c.text) {
        Some((_, q)) => {
            let f = cortex_core::note::fold(q);
            cx.data
                .all
                .iter()
                .filter(|m| !model::hidden(&m.path) && (f.is_empty() || cortex_core::note::fold(&m.title).contains(&f) || m.path.contains(q)))
                .take(8)
                .map(|m| (format!("{}:{}", m.folder, m.path), m.title.clone()))
                .collect()
        }
        None => Vec::new(),
    };
    if c.sel >= picks.len() {
        c.sel = 0;
    }
    let mut chosen: Option<usize> = None;
    let mut enter_taken = false;
    if !picks.is_empty() {
        let (up, down, enter, tab) = ui.ctx().input_mut(|i| {
            (i.consume_key(Modifiers::NONE, Key::ArrowUp), i.consume_key(Modifiers::NONE, Key::ArrowDown), i.consume_key(Modifiers::NONE, Key::Enter), i.consume_key(Modifiers::NONE, Key::Tab))
        });
        if up && c.sel > 0 {
            c.sel -= 1;
        }
        if down && c.sel + 1 < picks.len() {
            c.sel += 1;
        }
        if enter || tab {
            chosen = Some(c.sel);
            enter_taken = true;
        }
        egui::Area::new(ui.scope_id().with("at-picks")).fixed_pos(pos2(boxr.min.x, boxr.min.y - 8.0 - 32.0 * picks.len() as f32 - 8.0)).order(egui::Order::Foreground).show(ui.ctx(), |ui| {
            Frame::new().fill(t.menu).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(4)).show(ui, |ui| {
                ui.set_width(420.0);
                ui.spacing_mut().item_spacing.y = 0.0;
                for (i, (name, title)) in picks.iter().enumerate() {
                    let (r, resp) = ui.allocate_exact_size(vec2(412.0, 32.0), Sense::click());
                    let p = ui.painter();
                    if i == c.sel || resp.hovered() {
                        p.rect_filled(r, 6.0, t.accent_light);
                    }
                    icons::paint(p, Rect::from_center_size(pos2(r.min.x + 16.0, r.center().y), vec2(14.0, 14.0)), Icon::Doc, t.text2);
                    p.text(pos2(r.min.x + 32.0, r.center().y), Align2::LEFT_CENTER, title, theme::body(theme::SMALL), t.text1);
                    p.text(pos2(r.max.x - 8.0, r.center().y), Align2::RIGHT_CENTER, name.split_once(':').map(|x| x.1).unwrap_or(name), theme::body(theme::CAPTION), t.text3);
                    if resp.clicked() {
                        chosen = Some(i);
                    }
                }
            });
        });
    }
    if let Some(i) = chosen {
        if let Some((at, _)) = at_query(&c.text) {
            c.text.truncate(at);
        }
        if !c.notes.iter().any(|n| n.0 == picks[i].0) {
            c.notes.push(picks[i].clone());
        }
        c.focus = true;
    }
    let closed = live.s.meta.closed && !live.running();
    ui.scope_builder(egui::UiBuilder::new().max_rect(boxr), |ui| {
        Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::symmetric(12, 8)).show(ui, |ui| {
            ui.set_width(width - 24.0);
            if !c.notes.is_empty() {
                let mut remove = None;
                ui.horizontal(|ui| {
                    for (i, (_, title)) in c.notes.iter().enumerate() {
                        if widgets::pill(ui, &format!("{title}  ×"), Some(Icon::Doc), t.accent_light, t.accent_text, None).on_hover_text("Retirer").clicked() {
                            remove = Some(i);
                        }
                    }
                });
                if let Some(i) = remove {
                    c.notes.remove(i);
                }
                ui.add_space(6.0);
            }
            ui.horizontal(|ui| {
                let hint = if closed { "Séance close : écrire la reprend" } else { "Répondre… (@ joint une note)" };
                let r = ui.add(
                    egui::TextEdit::multiline(&mut c.text)
                        .id(ui.scope_id().with("composer"))
                        .frame(Frame::NONE)
                        .margin(Margin::ZERO)
                        .font(theme::body(theme::TEXT))
                        .desired_rows(2)
                        .desired_width(width - 24.0 - 44.0)
                        .hint_text(hint)
                        .return_key(Some(egui::KeyboardShortcut::new(Modifiers::SHIFT, Key::Enter))),
                );
                if c.focus {
                    r.request_focus();
                    c.focus = false;
                }
                let enter = !enter_taken && r.has_focus() && ui.input(|i| i.key_pressed(Key::Enter) && i.modifiers.is_none());
                let asking = matches!(live.phase, Phase::Asking(_));
                let can = !c.text.trim().is_empty() && !asking;
                let send = widgets::button(ui, &t, Some(Icon::Send), "", Kind::Primary, can).on_hover_text("Envoyer (Entrée)");
                if can && (enter || send.clicked()) {
                    let text = std::mem::take(&mut c.text);
                    sent = Some((text.trim().to_string(), std::mem::take(&mut c.notes)));
                    c.focus = true;
                }
            });
        });
    });
    sent
}

/// « Garder dans la mémoire » : le message devient une proposition de l'utilisateur, ouverte pour la corriger.
fn keep_in_memory(cx: &mut Cx, ss: &Sessions, id: &str, text: &str) {
    let title = session::title_of(text.lines().find(|l| !l.trim().is_empty()).unwrap_or("Séance").trim_start_matches('#').trim());
    let p = Proposal {
        title,
        body: text.trim().to_string(),
        kind: None,
        domains: Vec::new(),
        projects: Vec::new(),
        tags: Vec::new(),
        lang: None,
        replaces: None,
        session: Some(id.to_string()),
    };
    let _ = ss;
    match cx.mem.propose(&p, "@user") {
        Ok(r) => {
            *cx.reload = true;
            cx.say("Gardé dans « À relire »");
            cx.go(Route::Note { folder: r.folder, path: r.path });
        }
        Err(e) => cx.say(e.to_string()),
    }
}

/// Sans séance choisie.
fn empty(ui: &mut Ui, cx: &mut Cx, ss: &mut Sessions) {
    let t = cx.t;
    ui.add_space(120.0);
    ui.vertical_centered(|ui| {
        widgets::icon(ui, Icon::Terminal, t.text3, 28.0);
        ui.add_space(10.0);
        widgets::text(ui, "Une séance avec un agent", theme::bold(theme::H2), t.text1);
        ui.add_space(6.0);
        widgets::wrapped(ui, "L'agent reçoit ce que la mémoire sait de toi et du projet, la cherche pendant la séance, et propose à la fin ce qui vaut d'être gardé.", theme::body(theme::TEXT), t.text2);
        ui.add_space(16.0);
        if widgets::button(ui, &t, Some(Icon::Plus), "Nouvelle séance", Kind::Primary, true).on_hover_text("Ctrl+N").clicked() {
            ss.open_new(cx.mem);
        }
    });
}

// ---- le panneau « Ce que l'agent sait » ------------------------------------------------------------------------

pub fn panel(ui: &mut Ui, cx: &mut Cx, ss: &mut Sessions, id: &str) {
    let t = cx.t;
    let Some(live) = ss.live(id) else { return };
    let m = live.s.meta.clone();
    let mut go: Option<String> = None;
    egui::ScrollArea::vertical().id_salt("knows").auto_shrink([false, false]).show(ui, |ui| {
        ui.spacing_mut().item_spacing.y = 0.0;
        Frame::new().inner_margin(Margin { left: 14, right: 12, top: 14, bottom: 6 }).show(ui, |ui| {
            widgets::text(ui, "Ce que l'agent sait", theme::bold(theme::H3), t.text1);
            ui.add_space(4.0);
            if m.brief_words == 0 {
                widgets::wrapped(ui, "Aucun briefing au démarrage.", theme::body(theme::CAPTION), t.text2);
            } else {
                let mut job = egui::text::LayoutJob::default();
                let f = |c| egui::text::TextFormat { font_id: theme::body(theme::CAPTION), color: c, ..Default::default() };
                job.append("Briefing reçu au démarrage : ", 0.0, f(t.text2));
                job.append(&fmt_n(m.brief_words), 0.0, egui::text::TextFormat { font_id: theme::bold(theme::CAPTION), color: t.text1, ..Default::default() });
                job.append(&format!(" mots sur {}", fmt_n(m.brief_budget)), 0.0, f(t.text2));
                ui.add(egui::Label::new(job).wrap());
                ui.add_space(6.0);
                let w = ui.available_width();
                let (r, _) = ui.allocate_exact_size(vec2(w, 6.0), Sense::hover());
                ui.painter().rect_filled(r, 3.0, t.sunken);
                let k = (m.brief_words as f32 / m.brief_budget.max(1) as f32).min(1.0);
                ui.painter().rect_filled(Rect::from_min_size(r.min, vec2(w * k, 6.0)), 3.0, t.accent);
            }
        });
        // chaque partie se déplie : les notes qu'elle cite, sinon son texte (le catalogue, le mode d'emploi…)
        for part in &m.brief_parts {
            let key = format!("{id}/{}", part.name);
            let can = !part.notes.is_empty() || !part.text.is_empty();
            let open = can && ss.open_parts.contains(&key);
            let mut row = Row::new(&part.name);
            row.chevron = can.then_some(open);
            row.count = Some(format!("{} mots", fmt_n(part.words)));
            let (resp, chev) = row.show(ui, &t);
            let resp = resp.on_hover_text(if can { "Les mots de cette partie du briefing ; cliquez pour voir ce qu'elle contient" } else { "Les mots de cette partie du briefing" });
            if can && (chev || resp.clicked()) {
                if open {
                    ss.open_parts.remove(&key);
                } else {
                    ss.open_parts.insert(key.clone());
                }
            }
            if open && !part.notes.is_empty() {
                for (note, title) in &part.notes {
                    let mut r = Row::new(title);
                    r.icon = Some(Icon::Doc);
                    r.indent = 18.0;
                    if r.show(ui, &t).0.on_hover_text(note).clicked() {
                        go = Some(note.clone());
                    }
                }
            } else if open {
                Frame::new().inner_margin(Margin { left: 32, right: 12, top: 2, bottom: 8 }).show(ui, |ui| {
                    ui.spacing_mut().item_spacing.y = 2.0;
                    for line in part.text.lines().filter(|l| !l.trim().is_empty()) {
                        widgets::wrapped(ui, &line.replace("**", ""), theme::body(theme::CAPTION), t.text2);
                    }
                });
            }
        }
        if !m.brief_cut.is_empty() {
            Frame::new().inner_margin(Margin { left: 14, right: 12, top: 4, bottom: 4 }).show(ui, |ui| {
                widgets::wrapped(ui, &format!("Coupé pour ce modèle : {}.", m.brief_cut.join(", ")), theme::body(theme::CAPTION), t.text2);
            });
        }
        ui.add_space(8.0);
        section2(ui, &t, "Pendant la séance", "lu par l'agent");
        if m.read.is_empty() {
            note_line(ui, &t, "Aucune note lue encore.");
        }
        for r in &m.read {
            let title = if r.title.is_empty() { r.note.clone() } else { r.title.clone() };
            let mut row = Row::new(&title);
            row.icon = Some(Icon::Doc);
            row.count = Some(session::hhmm(r.at));
            if row.show(ui, &t).0.on_hover_text(&r.note).clicked() {
                go = Some(r.note.clone());
            }
        }
        ui.add_space(8.0);
        widgets::section(ui, &t, "Proposé par l'agent", Some(m.proposed.len()));
        if m.proposed.is_empty() {
            note_line(ui, &t, "Rien encore : ce qu'il propose va dans « À relire ».");
        }
        for p in &m.proposed {
            Frame::new().inner_margin(Margin { left: 14, right: 12, top: 4, bottom: 4 }).show(ui, |ui| {
                let r = Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(12)).show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    ui.spacing_mut().item_spacing.y = 4.0;
                    widgets::wrapped(ui, &p.title, theme::bold(theme::SMALL), t.text1);
                    if !p.excerpt.is_empty() {
                        widgets::wrapped(ui, &p.excerpt, theme::body(theme::CAPTION), t.text2);
                    }
                    ui.horizontal_wrapped(|ui| {
                        let where_ = if p.accepted { "acceptée" } else { "dans À relire" };
                        widgets::pill(ui, where_, Some(Icon::Inbox), t.sunken, t.text2, None);
                        for tag in &p.tags {
                            widgets::tag(ui, &t, tag);
                        }
                    });
                });
                let resp = ui.interact(r.response.rect, ui.scope_id().with(("prop", &p.note)), Sense::click());
                if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                    go = Some(p.note.clone());
                }
            });
        }
    });
    if let Some(n) = go {
        if let Some((f, p)) = n.split_once(':') {
            cx.go(Route::Note { folder: f.into(), path: p.into() });
        }
    }
}

fn section2(ui: &mut Ui, t: &Tokens, left: &str, right: &str) {
    let w = ui.available_width();
    let (rect, _) = ui.allocate_exact_size(vec2(w, 30.0), Sense::hover());
    let p = ui.painter();
    p.text(pos2(rect.min.x + 14.0, rect.max.y - 9.0), Align2::LEFT_BOTTOM, left, theme::body(theme::CAPTION), t.text3);
    p.text(pos2(rect.max.x - 12.0, rect.max.y - 9.0), Align2::RIGHT_BOTTOM, right, theme::body(theme::CAPTION), t.text3);
}

fn note_line(ui: &mut Ui, t: &Tokens, s: &str) {
    Frame::new().inner_margin(Margin { left: 14, right: 12, top: 2, bottom: 4 }).show(ui, |ui| {
        widgets::wrapped(ui, s, theme::body(theme::CAPTION), t.text3);
    });
}

// ---- les boîtes ------------------------------------------------------------------------------------------------

pub fn modal_frame(t: &Tokens) -> Frame {
    Frame::new()
        .fill(t.menu)
        .stroke(Stroke::new(1.0, t.line_strong))
        .corner_radius(CornerRadius::same(12))
        .inner_margin(Margin::ZERO)
        .shadow(egui::Shadow { offset: [0, 12], blur: 32, spread: 0, color: t.scrim })
}

/// Les boîtes : « Nouvelle séance », « Clore ».
pub fn dialogs(ctx: &egui::Context, cx: &mut Cx, ss: &mut Sessions) {
    if ss.new.is_some() {
        new_dialog(ctx, cx, ss);
    }
    if let Some(id) = ss.closing.clone() {
        close_dialog(ctx, cx, ss, &id);
    }
    if let Some(id) = ss.deleting.clone() {
        delete_dialog(ctx, cx, ss, &id);
    }
}

/// « Supprimer la séance ? »
fn delete_dialog(ctx: &egui::Context, cx: &mut Cx, ss: &mut Sessions, id: &str) {
    let t = cx.t;
    let meta = ss.lives.get(id).map(|l| l.s.meta.clone()).or_else(|| ss.list.iter().find(|m| m.id == id).cloned());
    let Some(meta) = meta else {
        ss.deleting = None;
        return;
    };
    let title = if meta.title.is_empty() { "cette séance".to_string() } else { format!("« {} »", meta.title) };
    let running = ss.lives.get(id).is_some_and(Live::running);
    let (mut delete, mut cancel) = (false, false);
    let modal = egui::Modal::new(egui::Id::unique("delete-session")).backdrop_color(t.scrim).frame(modal_frame(&t));
    let resp = modal.show(ctx, |ui| {
        ui.set_width(520.0);
        Frame::new().inner_margin(Margin { left: 24, right: 24, top: 20, bottom: 16 }).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 8.0;
            widgets::text(ui, &format!("Supprimer {title} ?"), theme::bold(theme::H2), t.text1);
            let mut what = String::from("Son fil, son briefing et sa conversation sont effacés de cet ordinateur. La mémoire ne change pas : ce que l'agent a proposé reste dans « À relire ».");
            if running {
                what.push_str(" L'agent, qui travaille encore, est arrêté.");
            }
            widgets::wrapped(ui, &what, theme::body(theme::SMALL), t.text2);
            ui.add_space(8.0);
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                if widgets::button(ui, &t, Some(Icon::Trash), "Supprimer", Kind::Danger, true).clicked() {
                    delete = true;
                }
                if widgets::button(ui, &t, None, "Annuler", Kind::Secondary, true).clicked() {
                    cancel = true;
                }
            });
        });
    });
    if cancel || resp.should_close() && !delete {
        ss.deleting = None;
        return;
    }
    if delete {
        ss.deleting = None;
        match ss.delete(id) {
            Ok(()) => {
                crate::trace(|| format!("séance {id} supprimée"));
                cx.say("Séance supprimée");
                cx.go(Route::Session(None));
            }
            Err(e) => cx.say(format!("Supprimer la séance : {e}")),
        }
    }
}

/// Les dossiers à proposer : ceux des projets (`paths:` de leurs résumés) et des séances passées.
fn known_dirs(mem: &Memory, ss: &Sessions) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = Vec::new();
    for m in mem.list(&Viewer::User, "projects/").unwrap_or_default() {
        if !m.path.ends_with("/_summary.md") {
            continue;
        }
        let Ok(raw) = mem.read_raw(&m.folder, &m.path) else { continue };
        for p in cortex_core::Note::parse(&raw).front.list("paths") {
            let d = mem.places.expand(&p).to_string_lossy().into_owned();
            if !out.iter().any(|x| x.0 == d) {
                out.push((d, m.title.clone()));
            }
        }
    }
    for s in &ss.list {
        if !out.iter().any(|x| x.0 == s.cwd) {
            out.push((s.cwd.clone(), "séance passée".into()));
        }
    }
    out
}

fn new_dialog(ctx: &egui::Context, cx: &mut Cx, ss: &mut Sessions) {
    let t = cx.t;
    let dirs = known_dirs(cx.mem, ss);
    let home = cx.mem.places.home.clone();
    let Some(d) = ss.new.as_mut() else { return };
    // le briefing de l'agent et du dossier choisis
    if d.for_ != (d.agent, d.cwd.clone()) {
        d.for_ = (d.agent, d.cwd.clone());
        let cwd = cx.mem.places.expand(&d.cwd);
        d.brief = Some(session::brief_for(cx.mem, agents()[d.agent].id, &cwd));
        d.project = cx.mem.project_for(&cwd, &Viewer::User).ok().flatten().map(|(m, _)| m.title);
    }
    let mut start = false;
    let mut cancel = false;
    let id = egui::Id::unique("new-session");
    let modal = egui::Modal::new(id).backdrop_color(t.scrim).frame(modal_frame(&t));
    let resp = modal.show(ctx, |ui| {
        ui.set_width(720.0);
        Frame::new().inner_margin(Margin { left: 24, right: 24, top: 20, bottom: 16 }).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 6.0;
            match &d.consolidate {
                Some((_, title)) => {
                    widgets::text(ui, &format!("Consolider la mémoire de « {title} »"), theme::bold(theme::H2), t.text1);
                    ui.add_space(4.0);
                    widgets::wrapped(ui, "Une séance avec une consigne préparée : l'agent relit le projet et ses domaines, puis propose de fusionner les doublons, de marquer ce qui est dépassé, de réécrire les résumés dans leur budget et de ranger les domaines et les étiquettes. Il ne change rien lui-même : tout passe par « À relire ».", theme::body(theme::SMALL), t.text2);
                }
                None => {
                    widgets::text(ui, "Nouvelle séance", theme::bold(theme::H2), t.text1);
                }
            }
            ui.add_space(10.0);
            // l'agent
            ui.horizontal(|ui| {
                ui.spacing_mut().item_spacing.x = 10.0;
                for (i, a) in agents().iter().enumerate() {
                    if agent_card(ui, &t, a, d.agent == i).clicked() && d.agent != i {
                        d.agent = i;
                        // (Vibe et l'agent intégré n'ont pas les mêmes modèles)
                        d.vibe = None;
                        d.vibe_model = None;
                        d.endpoint = None;
                    }
                }
            });
            let id = agents()[d.agent].id;
            if id == "vibe" || id == "openai" {
                ui.add_space(10.0);
                endpoint_model(ui, &t, d, &ss.sys, id == "vibe");
            }
            if id == "claude-code" {
                ui.add_space(6.0);
                let a = ss.sys.claude_account();
                let c = if matches!(a, prep::ClaudeAccount::Unknown) { t.danger_text } else { t.text2 };
                widgets::wrapped(ui, a.text(), theme::body(theme::SMALL), c);
            }
            ui.add_space(10.0);
            widgets::text(ui, "Dossier de travail", theme::body(theme::SMALL), t.text2);
            ui.horizontal(|ui| {
                ui.add(egui::TextEdit::singleline(&mut d.cwd).font(theme::body(theme::TEXT)).desired_width(560.0).margin(Margin::symmetric(10, 7)));
                // la boîte de choix d'un dossier du système (Windows, Linux, Korin), et les dossiers connus (ceux
                // des projets, ceux des séances d'avant) dans « Récents »
                if widgets::button(ui, &t, None, "Parcourir…", Kind::Secondary, true).clicked() {
                    host::pick_folder("session-cwd", "Dossier de travail de la séance", Some(d.cwd.trim()));
                }
                if !dirs.is_empty() {
                    let b = widgets::button(ui, &t, None, "Récents", Kind::Secondary, true).on_hover_text("Les dossiers des projets et des séances d'avant");
                    egui::Popup::menu(&b).show(|ui| {
                        ui.set_min_width(420.0);
                        for (dir, label) in &dirs {
                            if ui.add(egui::Button::new(show_path(dir, home.as_deref())).shortcut_text(label.as_str())).clicked() {
                                d.cwd = dir.clone();
                            }
                        }
                    });
                }
            });
            if let Some(dir) = host::picked("session-cwd") {
                d.cwd = dir;
            }
            ui.add_space(4.0);
            widgets::text(ui, "Projet", theme::body(theme::SMALL), t.text2);
            Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(6)).inner_margin(Margin::symmetric(10, 7)).show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.horizontal(|ui| {
                    match &d.project {
                        Some(p) => {
                            widgets::dot(ui, t.domain_color(&p.to_lowercase()));
                            widgets::text(ui, p, theme::body(theme::TEXT), t.text1);
                            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                                widgets::text(ui, "reconnu par son dossier", theme::body(theme::CAPTION), t.text2);
                            });
                        }
                        None => {
                            widgets::text(ui, "Aucun projet connu pour ce dossier", theme::body(theme::TEXT), t.text2);
                        }
                    };
                });
            });
            ui.add_space(8.0);
            // le briefing (replié le temps d'ajouter un point d'accès)
            if d.endpoint.is_none() {
                Frame::new().fill(t.sunken).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(14)).show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    match &d.brief {
                        Some(Ok(b)) => {
                            ui.horizontal(|ui| {
                                widgets::text(ui, "Briefing", theme::bold(theme::SMALL), t.text1);
                                widgets::text(ui, &format!("{} mots sur {}", fmt_n(b.words), fmt_n(b.budget)), theme::body(theme::SMALL), t.text2);
                                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                                    let l = if d.show_brief { "Masquer" } else { "Voir ce que l'agent saura" };
                                    if widgets::link(ui, &t, l, theme::body(theme::SMALL)).clicked() {
                                        d.show_brief = !d.show_brief;
                                    }
                                });
                            });
                            ui.add_space(4.0);
                            // la barre des parties
                            let w = ui.available_width();
                            let (r, _) = ui.allocate_exact_size(vec2(w, 8.0), Sense::hover());
                            let p = ui.painter();
                            p.rect_filled(r, 4.0, t.surface);
                            let mut x = r.min.x;
                            let colors = [t.text2, t.agents.acp, t.accent, t.agents.claude, t.agents.vibe, t.domains[3], t.domains[5], t.line_strong];
                            for (i, part) in b.parts.iter().enumerate() {
                                let pw = w * part.words as f32 / b.budget.max(1) as f32;
                                p.rect_filled(Rect::from_min_size(pos2(x, r.min.y), vec2(pw.min(r.max.x - x), 8.0)), 0.0, colors[i % colors.len()]);
                                x += pw;
                                if x >= r.max.x {
                                    break;
                                }
                            }
                            ui.add_space(4.0);
                            let names: Vec<&str> = b.parts.iter().map(|p| p.name.as_str()).filter(|n| *n != "Mode d'emploi").collect();
                            let mut line = names.join(" · ");
                            if !b.cut.is_empty() {
                                line.push_str(&format!(". Coupé : {}.", b.cut.join(", ")));
                            }
                            widgets::wrapped(ui, &line, theme::body(theme::CAPTION), t.text2);
                            if d.show_brief {
                                ui.add_space(6.0);
                                egui::ScrollArea::vertical().max_height(220.0).show(ui, |ui| {
                                    ui.add(egui::Label::new(egui::RichText::new(&b.text).font(theme::mono(theme::CAPTION)).color(t.text1)).wrap());
                                });
                            }
                        }
                        Some(Err(e)) => {
                            widgets::wrapped(ui, &format!("Le briefing ne se fait pas : {e}"), theme::body(theme::SMALL), t.danger_text);
                        }
                        None => {}
                    }
                });
            }
            ui.add_space(8.0);
            ui.checkbox(&mut d.memory_tools, "Outils de la mémoire (recherche, lecture, propositions)");
            ui.checkbox(&mut d.propose_at_end, "Me proposer des notes en fin de séance");
            if let Some(e) = &d.error {
                ui.add_space(4.0);
                widgets::wrapped(ui, e, theme::body(theme::SMALL), t.danger_text);
            }
        });
        widgets::hline(ui, &t);
        Frame::new().fill(t.face).inner_margin(Margin { left: 24, right: 24, top: 12, bottom: 12 }).corner_radius(CornerRadius { nw: 0, ne: 0, sw: 12, se: 12 }).show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.horizontal(|ui| {
                widgets::text(ui, "Entrée pour démarrer", theme::body(theme::CAPTION), t.text2);
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    if widgets::button(ui, &t, None, "Démarrer", Kind::Primary, true).clicked() {
                        start = true;
                    }
                    if widgets::button(ui, &t, None, "Annuler", Kind::Secondary, true).clicked() {
                        cancel = true;
                    }
                });
            });
        });
    });
    let (enter, esc) = ctx.input(|i| (i.key_pressed(Key::Enter) && i.modifiers.is_none(), i.key_pressed(Key::Escape)));
    let form = ss.new.as_ref().is_some_and(|d| d.endpoint.is_some());
    if enter && !form {
        start = true;
    }
    if esc && form {
        ss.new.as_mut().unwrap().endpoint = None;
        return;
    }
    if cancel || esc || resp.should_close() && !start {
        ss.new = None;
        return;
    }
    if start {
        let d = ss.new.as_ref().unwrap();
        let a = agents()[d.agent];
        let model = if a.id == "vibe" || a.id == "openai" { d.vibe_model.clone() } else { None };
        if a.id == "openai" && model.is_none() {
            ss.new.as_mut().unwrap().error = Some("Ajoutez d'abord un point d'accès (adresse, clé, modèle).".into());
            return;
        }
        if a.id == "vibe" && !d.vault_locked && d.vibe.as_ref().and_then(|c| c.missing_key(model.as_deref())).is_some() {
            ss.new.as_mut().unwrap().error = Some("Donnez d'abord la clé d'API de ce modèle (plus haut).".into());
            return;
        }
        let req = NewSession { agent: a, cwd: cx.mem.places.expand(&d.cwd), memory_tools: d.memory_tools, propose_at_end: d.propose_at_end, model };
        if !req.cwd.is_dir() {
            ss.new.as_mut().unwrap().error = Some(format!("{} n'est pas un dossier", d.cwd));
            return;
        }
        let Some(dir) = ss.dir.clone() else { return };
        let cortex = ss.cortex();
        match Live::start(cx.mem, &dir, &req, &ss.sys, cortex, Some(session::waker(ctx))) {
            Ok(mut live) => {
                let id = live.s.meta.id.clone();
                crate::trace(|| format!("séance {id} : {} dans {}", req.agent.id, req.cwd.display()));
                if let Some((summary, title)) = d.consolidate.clone() {
                    live.s.meta.title = format!("Consolidation de {title}");
                    let prompt = cortex_core::brief::consolidate_prompt(&summary, &title, live.s.meta.brief_budget);
                    live.send(&prompt, Vec::new());
                }
                ss.lives.insert(id.clone(), live);
                ss.composers.insert(id.clone(), Composer { focus: true, ..Default::default() });
                ss.new = None;
                ss.relist();
                cx.go(Route::Session(Some(id)));
            }
            Err(e) => ss.new.as_mut().unwrap().error = Some(format!("{} ne démarre pas : {e}", req.agent.label)),
        }
    }
}

/// Vibe, ou l'agent intégré : le modèle de la séance (ceux de leur config.toml), et l'ajout d'un point d'accès
/// compatible OpenAI. Les mêmes fichiers (crate `vibe`) : ceux de Vibe, ou ceux de Cortex (`agent/` dans ses réglages).
fn endpoint_model(ui: &mut Ui, t: &Tokens, d: &mut NewDialog, sys: &System, of_vibe: bool) {
    let home = if of_vibe { vibe::home(sys) } else { sys.endpoints_home() };
    if d.vibe.is_none() {
        d.vibe = Some(read_models(&home, sys, of_vibe, &mut d.vault, &mut d.vault_locked));
    }
    let cfg = d.vibe.clone().unwrap_or_default();
    if !of_vibe {
        // (l'agent intégré a toujours un modèle : le premier, s'il n'en a pas)
        if !d.vibe_model.as_ref().is_some_and(|m| cfg.models.iter().any(|x| &x.alias == m)) {
            d.vibe_model = cfg.models.first().map(|m| m.alias.clone());
        }
        if cfg.models.is_empty() && d.endpoint.is_none() {
            d.endpoint = Some(EndpointForm::default());
        }
    }
    widgets::text(ui, if of_vibe { "Modèle de Vibe" } else { "Modèle" }, theme::body(theme::SMALL), t.text2);
    ui.horizontal(|ui| {
        let label = |alias: Option<&str>| -> String {
            match alias {
                None if !of_vibe => "Aucun point d'accès".into(),
                None => match &cfg.active {
                    Some(a) => format!("Celui de Vibe ({a}) · {}", cfg.recipient(None)),
                    None => "Celui de Vibe · Mistral AI".into(),
                },
                Some(a) => format!("{a} · {}", cfg.recipient(Some(a))),
            }
        };
        let current = label(d.vibe_model.as_deref());
        egui::ComboBox::from_id_salt("vibe-model").width(420.0).height(300.0).selected_text(egui::RichText::new(current).font(theme::body(theme::TEXT)).color(t.text1)).show_ui(ui, |ui| {
            if of_vibe && ui.selectable_label(d.vibe_model.is_none(), label(None)).clicked() {
                d.vibe_model = None;
            }
            for m in &cfg.models {
                let on = d.vibe_model.as_deref() == Some(m.alias.as_str());
                if ui.selectable_label(on, label(Some(&m.alias))).clicked() {
                    d.vibe_model = Some(m.alias.clone());
                }
            }
        });
        if d.endpoint.is_none() && widgets::button(ui, t, Some(Icon::Plus), "Ajouter un point d'accès…", Kind::Secondary, true).clicked() {
            d.endpoint = Some(EndpointForm::default());
        }
    });
    // à qui part la séance
    let what = match d.vibe_model.as_deref() {
        None if !of_vibe => "Un point d'accès compatible OpenAI : Mistral (https://api.mistral.ai/v1), OpenRouter, OpenAI, ou un serveur sur cette machine (Ollama, LM Studio, llama.cpp).".to_string(),
        m => match cfg.recipient(m) {
            to if to == "cette machine" => "Rien ne sort de la machine (un serveur local).".to_string(),
            to => format!("Le briefing et la conversation partent chez {to}."),
        },
    };
    widgets::text(ui, &what, theme::body(theme::CAPTION), t.text2);
    if of_vibe && d.endpoint.is_none() && !d.vault_locked {
        if let Some(p) = cfg.missing_key(d.vibe_model.as_deref()) {
            missing_key(ui, t, d, &home, p);
        }
    }
    let Some(f) = d.endpoint.as_mut() else { return };
    let mut added = None;
    let mut cancel = false;
    Frame::new().fill(t.sunken).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(12)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.spacing_mut().item_spacing.y = 6.0;
        widgets::text(ui, "Point d'accès compatible OpenAI", theme::bold(theme::SMALL), t.text1);
        let field = |ui: &mut Ui, label: &str, text: &mut String, hint: &str, password: bool| -> egui::Response {
            ui.horizontal(|ui| {
                ui.allocate_ui_with_layout(vec2(96.0, 28.0), Layout::left_to_right(Align::Center), |ui| {
                    ui.set_min_width(96.0);
                    widgets::text(ui, label, theme::body(theme::SMALL), t.text2);
                });
                ui.add(egui::TextEdit::singleline(text).password(password).hint_text(hint).font(theme::body(theme::TEXT)).desired_width(530.0).margin(Margin::symmetric(8, 5)))
            })
            .inner
        };
        if field(ui, "Adresse", &mut f.url, "https://…/v1", false).changed() && !f.named {
            f.name = if f.url.trim().is_empty() { String::new() } else { vibe::name_from(&f.url) };
        }
        if field(ui, "Nom", &mut f.name, "minuscules, chiffres, - et _", false).changed() {
            f.named = true;
        }
        field(ui, "Clé d'API", &mut f.key, "vide pour un serveur local sans clé", true);
        field(ui, "Modèle", &mut f.model, "le nom chez le fournisseur", false);
        let keep = if of_vibe { "dans le fichier .env de Vibe (lisible par vous seul)" } else { "dans les réglages de Cortex (le fichier .env de leur dossier agent, dans votre compte)" };
        widgets::wrapped(ui, &format!("La clé est rangée {keep}, jamais dans la configuration ni dans la mémoire."), theme::body(theme::CAPTION), t.text2);
        if let Some(e) = &f.error {
            widgets::wrapped(ui, e, theme::body(theme::SMALL), t.danger_text);
        }
        ui.horizontal(|ui| {
            if widgets::button(ui, t, None, "Ajouter", Kind::Primary, !f.url.trim().is_empty() && !f.model.trim().is_empty()).clicked() {
                match vibe::add_endpoint(&home, &f.name, &f.url, &f.key, &f.model) {
                    Ok(alias) => {
                        // (sous Korin, Cortex en garde aussi une copie : l'app Vibe la retirera de .env)
                        if let (Some(v), false) = (&d.vault, f.key.trim().is_empty()) {
                            if let Some(p) = vibe::read(&home).provider(Some(&alias)).filter(|p| !p.key_env.is_empty()) {
                                let _ = v.set(&p.key_env, f.key.trim());
                            }
                        }
                        added = Some(alias)
                    }
                    Err(e) => f.error = Some(e),
                }
            }
            if widgets::button(ui, t, None, "Annuler", Kind::Secondary, true).clicked() {
                cancel = true;
            }
        });
    });
    if let Some(alias) = added {
        crate::trace(|| format!("{} : point d'accès ajouté, modèle {alias}", if of_vibe { "vibe" } else { "agent intégré" }));
        d.vibe = Some(read_models(&home, sys, of_vibe, &mut d.vault, &mut d.vault_locked));
        d.vibe_model = Some(alias);
        d.endpoint = None;
    } else if cancel {
        d.endpoint = None;
    }
}

/// Les modèles de Vibe ou de l'agent intégré ; pour Vibe, les clés que Cortex garde dans son coffre comptent (lu une
/// fois, à l'ouverture : deux appels à `secret`).
fn read_models(home: &Path, sys: &System, of_vibe: bool, v: &mut Option<Vault>, locked: &mut bool) -> vibe::Config {
    let mut cfg = vibe::read(home);
    *v = if of_vibe { Vault::of(sys) } else { None };
    *locked = false;
    if let Some(vault) = v {
        match vault.vars() {
            Some(vars) => cfg.have_keys(&vars),
            None => *locked = vault.state() == Some(vault::State::Locked),
        }
    }
    cfg
}

/// La clé du fournisseur du modèle choisi manque : la donner une fois (le coffre de Cortex, sinon le .env de Vibe).
fn missing_key(ui: &mut Ui, t: &Tokens, d: &mut NewDialog, home: &Path, p: &vibe::Provider) {
    let who = vibe::recipient(&p.api_base);
    let mut saved = false;
    Frame::new().fill(t.sunken).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(12)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.spacing_mut().item_spacing.y = 6.0;
        widgets::text(ui, &format!("Cortex n'a pas la clé de {who} ({})", p.key_env), theme::bold(theme::SMALL), t.text1);
        let why = if d.vault.is_some() {
            "L'app Vibe garde ses clés dans son coffre à secrets, que seule l'app Vibe peut lire. Collez la clé ici une fois : Cortex la range dans son propre coffre et la donne à Vibe au début de chaque séance."
        } else {
            "Elle n'est pas dans le fichier .env de Vibe. Collez-la ici : elle y sera rangée (lisible par vous seul)."
        };
        widgets::wrapped(ui, why, theme::body(theme::CAPTION), t.text2);
        ui.horizontal(|ui| {
            ui.add(egui::TextEdit::singleline(&mut d.key).password(true).hint_text("la clé d'API").font(theme::body(theme::TEXT)).desired_width(440.0).margin(Margin::symmetric(8, 5)));
            let key = d.key.trim();
            let ok = !key.is_empty() && !key.chars().any(char::is_whitespace) && key.len() <= 400;
            if widgets::button(ui, t, None, "Enregistrer la clé", Kind::Primary, ok).clicked() {
                let r = match &d.vault {
                    Some(v) => v.set(&p.key_env, key),
                    None => vibe::set_key(home, &p.key_env, key),
                };
                match r {
                    Ok(()) => saved = true,
                    Err(e) => d.key_error = Some(e),
                }
            }
        });
        if let Some(e) = &d.key_error {
            widgets::wrapped(ui, e, theme::body(theme::SMALL), t.danger_text);
        }
    });
    if saved {
        crate::trace(|| format!("vibe : clé de {} rangée", p.key_env));
        d.key.clear();
        d.key_error = None;
        d.vibe = None;
    }
}

fn agent_card(ui: &mut Ui, t: &Tokens, a: &AgentDef, on: bool) -> egui::Response {
    let (rect, resp) = ui.allocate_exact_size(vec2(216.0, 90.0), Sense::click());
    let p = ui.painter();
    p.rect(rect, CornerRadius::same(8), if on { t.accent_light } else { t.surface }, Stroke::new(if on { 2.0 } else { 1.0 }, if on { t.accent } else { t.line_strong }), StrokeKind::Inside);
    let c = pos2(rect.min.x + 24.0, rect.min.y + 24.0);
    p.circle_stroke(c, 8.0, Stroke::new(1.5, if on { t.accent } else { t.line_strong }));
    if on {
        p.circle_filled(c, 4.5, t.accent);
    }
    p.circle_filled(pos2(c.x + 22.0, c.y), 4.0, t.agent_color(a.id));
    p.text(pos2(c.x + 32.0, c.y), Align2::LEFT_CENTER, a.label, theme::bold(theme::TEXT), t.text1);
    let g = p.layout(a.blurb.to_string(), theme::body(theme::CAPTION), t.text2, rect.width() - 32.0);
    p.galley(pos2(rect.min.x + 16.0, rect.min.y + 42.0), g, t.text2);
    let _ = Engine::Acp;
    resp.on_hover_cursor(egui::CursorIcon::PointingHand)
}

fn close_dialog(ctx: &egui::Context, cx: &mut Cx, ss: &mut Sessions, id: &str) {
    let t = cx.t;
    let Some(live) = ss.lives.get_mut(id) else {
        ss.closing = None;
        return;
    };
    let title = if live.s.meta.title.is_empty() { "la séance".to_string() } else { format!("« {} »", live.s.meta.title) };
    let who = prep::agent(&live.s.meta.agent).map(|a| a.label).unwrap_or("L'agent");
    let mut finish: Option<Vec<Candidate>> = None;
    let mut cancel = false;
    let modal = egui::Modal::new(egui::Id::unique("close-session")).backdrop_color(t.scrim).frame(modal_frame(&t));
    modal.show(ctx, |ui| {
        ui.set_width(700.0);
        Frame::new().inner_margin(Margin { left: 24, right: 24, top: 20, bottom: 16 }).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 6.0;
            widgets::text(ui, &format!("Clore {title}"), theme::bold(theme::H2), t.text1);
            match &mut live.phase {
                Phase::Closing | Phase::Working | Phase::Asking(_) => {
                    widgets::wrapped(ui, "Dernier message à l'agent : « Propose les notes de ce que tu as appris ou décidé ».", theme::body(theme::SMALL), t.text2);
                    ui.add_space(60.0);
                    ui.vertical_centered(|ui| {
                        // la barre qui avance
                        let (r, _) = ui.allocate_exact_size(vec2(320.0, 8.0), Sense::hover());
                        ui.painter().rect_filled(r, 4.0, t.sunken);
                        let k = (ui.input(|i| i.time) as f32 * 0.4).fract();
                        let x0 = r.min.x + (r.width() - 140.0) * k;
                        ui.painter().rect_filled(Rect::from_min_size(pos2(x0, r.min.y), vec2(140.0, 8.0)), 4.0, t.accent);
                        ui.ctx().request_repaint_after(Duration::from_millis(50));
                        ui.add_space(12.0);
                        widgets::text(ui, &format!("{who} relit la séance et rédige ce qui vaut d'être gardé…"), theme::body(theme::SMALL), t.text2);
                        ui.add_space(8.0);
                        if widgets::button(ui, &t, None, "Annuler", Kind::Secondary, true).clicked() {
                            cancel = true;
                        }
                    });
                    ui.add_space(60.0);
                }
                Phase::Proposals(cands) => {
                    let n = cands.len();
                    let line = match (&live.close_error, n) {
                        (Some(e), _) => format!("Pas de propositions : {e}."),
                        (None, 0) => if live.s.meta.propose_at_end { format!("{who} ne propose rien à garder.") } else { "Sans propositions de fin de séance.".into() },
                        (None, 1) => format!("{who} propose 1 note. Cochée, elle va dans À relire."),
                        (None, n) => format!("{who} propose {n} notes. Les cochées vont dans À relire."),
                    };
                    widgets::wrapped(ui, &line, theme::body(theme::SMALL), if live.close_error.is_some() { t.warning_text } else { t.text2 });
                    ui.add_space(8.0);
                    egui::ScrollArea::vertical().max_height(380.0).show(ui, |ui| {
                        for c in cands.iter_mut() {
                            Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::symmetric(14, 10)).show(ui, |ui| {
                                ui.set_width(ui.available_width());
                                ui.horizontal_top(|ui| {
                                    ui.checkbox(&mut c.checked, "");
                                    ui.vertical(|ui| {
                                        widgets::wrapped(ui, &c.title, theme::bold(theme::SMALL), t.text1);
                                        widgets::wrapped(ui, &c.line(), theme::body(theme::CAPTION), t.text2);
                                    });
                                });
                            });
                            ui.add_space(6.0);
                        }
                    });
                    ui.add_space(8.0);
                }
                _ => {
                    ss.closing = None;
                }
            }
        });
        if let Phase::Proposals(cands) = &live.phase {
            widgets::hline(ui, &t);
            Frame::new().fill(t.face).inner_margin(Margin { left: 24, right: 24, top: 12, bottom: 12 }).corner_radius(CornerRadius { nw: 0, ne: 0, sw: 12, se: 12 }).show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.horizontal(|ui| {
                    let k = cands.iter().filter(|c| c.checked).count();
                    if widgets::button(ui, &t, None, if k == 0 { "Fermer la séance" } else { "Fermer sans rien garder" }, Kind::Quiet, true).clicked() {
                        finish = Some(Vec::new());
                    }
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                        if k > 0 {
                            let label = if k == 1 { "Mettre 1 note dans À relire".to_string() } else { format!("Mettre {k} notes dans À relire") };
                            if widgets::button(ui, &t, Some(Icon::Inbox), &label, Kind::Primary, true).clicked() {
                                finish = Some(cands.clone());
                            }
                        }
                        if widgets::button(ui, &t, None, "Continuer la séance", Kind::Secondary, true).clicked() {
                            cancel = true;
                        }
                    });
                });
            });
        }
    });
    if cancel {
        if live.phase == Phase::Closing {
            live.interrupt();
        }
        live.phase = if live.running() { Phase::Idle } else { Phase::Stopped };
        ss.closing = None;
        return;
    }
    if let Some(chosen) = finish {
        match live.finish(cx.mem, &chosen) {
            Ok(0) => cx.say("Séance close"),
            Ok(n) => {
                *cx.reload = true;
                cx.say(format!("Séance close : {n} note{} dans À relire", if n > 1 { "s" } else { "" }));
            }
            Err(e) => cx.say(e),
        }
        ss.closing = None;
        ss.relist();
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn at_queries() {
        assert_eq!(at_query("regarde @giv"), Some((8, "giv")));
        assert_eq!(at_query("@"), Some((0, "")));
        assert_eq!(at_query("mail@exemple"), None);
        assert_eq!(at_query("regarde @giv\nsuite"), None);
        assert_eq!(at_query("rien"), None);
    }

    #[test]
    fn diffs() {
        let d = diff_lines("a\nb\nc\nd\n", "a\nb\nX\nY\nd\n");
        assert_eq!(d, vec![(' ', "a".into()), (' ', "b".into()), ('-', "c".into()), ('+', "X".into()), ('+', "Y".into()), (' ', "d".into())]);
        assert_eq!(diff_lines("", "new"), vec![('+', "new".into())]);
    }

    #[test]
    fn small_things() {
        assert_eq!(fmt_n(5840), "5\u{202f}840");
        assert_eq!(fmt_n(80), "80");
        assert_eq!(note_in("proposée : perso:inbox/a.md"), Some("perso:inbox/a.md".into()));
        assert_eq!(note_in("# T (perso:domains/x.md, 2026-12-01)"), Some("perso:domains/x.md".into()));
        assert_eq!(show_path("/home/src/korin", Some(Path::new("/home"))), "HOME:/src/korin");
        assert_eq!(short_dir("/a/b/"), "b");
    }
}
