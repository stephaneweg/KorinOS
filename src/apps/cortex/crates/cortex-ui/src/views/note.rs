//! Une note (écran a) : la barre (chemin, visibilité, actions), le titre, les propriétés en champs (l'en-tête YAML,
//! à la Notion), puis le texte dans l'éditeur-lecteur (aperçu en direct, lecture, source : §8 bis) ; à droite, les
//! rétroliens, les liens sortants et l'historique git.
//!
//! L'écriture : le fichier est enregistré à chaque pause de la frappe (`Memory::save`, sans commit), et le commit est
//! fait en quittant la note (`commit_note`) : un commit par passage, pas par pause.

use std::cell::RefCell;
use std::sync::Arc;
use std::time::{Duration, Instant};

use egui::text::{CCursor, CCursorRange};
use egui::{pos2, vec2, Align2, CornerRadius, Frame, Galley, Margin, Rect, Sense, Shape, Stroke, StrokeKind, TextBuffer, Ui};

use cortex_core::front::Front;
use cortex_core::memory::Links;
use cortex_core::{Ai, AiOrigin, Memory, Note, Viewer};

use crate::app::{Cx, Route};
use crate::icons::{self, Icon};
use crate::md::{self, Deco, Mode, Target};
use crate::model;
use crate::theme::{self, Tokens};
use crate::widgets::{self, Row};

/// La colonne du texte : son retrait et sa largeur la plus grande.
const LEFT: f32 = 72.0;
const MAX_WIDTH: f32 = 820.0;

pub struct Editor {
    pub folder: String,
    pub path: String,
    pub title: String,
    pub front: Front,
    pub body: String,
    mode: Mode,
    /// le fichier entier, en mode Source
    source: String,
    dirty: bool,
    last_edit: Option<Instant>,
    needs_commit: bool,
    saved: bool,
    pub error: Option<String>,
    writable: bool,
    ai: Option<(Ai, AiOrigin)>,
    links: Links,
    history: Vec<(String, String, String, String)>,
    /// le texte du fichier tel qu'on l'a lu ou écrit (les changements faits ailleurs)
    disk: String,
    /// une valeur qu'on ajoute à une propriété : (clé, texte)
    adding: Option<(&'static str, String)>,
    pub focus_title: bool,
    missing: bool,
}

impl Editor {
    pub fn open(mem: &mut Memory, folder: &str, path: &str) -> Editor {
        let writable = mem.folders.iter().any(|f| f.cfg.name == folder && f.cfg.write && f.problem.is_none());
        let mut ed = Editor {
            folder: folder.into(),
            path: path.into(),
            title: String::new(),
            front: Front::default(),
            body: String::new(),
            mode: Mode::Live,
            source: String::new(),
            dirty: false,
            last_edit: None,
            needs_commit: false,
            saved: false,
            error: None,
            writable,
            ai: None,
            links: Links::default(),
            history: Vec::new(),
            disk: String::new(),
            adding: None,
            focus_title: false,
            missing: false,
        };
        ed.load(mem);
        ed
    }

    fn load(&mut self, mem: &mut Memory) {
        match mem.read_raw(&self.folder, &self.path) {
            Ok(raw) => {
                let n = Note::parse(&raw);
                let stem = self.path.rsplit('/').next().unwrap_or(&self.path).trim_end_matches(".md").to_string();
                self.title = n.title(&stem);
                self.front = n.front;
                self.body = n.body;
                self.disk = raw;
                self.missing = false;
            }
            Err(e) => {
                self.error = Some(e.to_string());
                self.missing = true;
            }
        }
        self.side(mem);
    }

    /// Ce qui vient de l'index : visibilité, liens, historique.
    fn side(&mut self, mem: &Memory) {
        self.ai = mem.ai_origin(&self.folder, &self.path).ok();
        self.links = mem.links(&format!("{}:{}", self.folder, self.path), &Viewer::User).unwrap_or_default();
        self.history = mem.history(&self.folder, &self.path, 12).unwrap_or_default();
    }

    pub fn is(&self, folder: &str, path: &str) -> bool {
        self.folder == folder && self.path == path
    }

    fn note(&self) -> Note {
        Note { front: self.front.clone(), body: self.body.clone() }
    }

    fn touch(&mut self) {
        self.dirty = true;
        self.saved = false;
        self.last_edit = Some(Instant::now());
    }

    fn save(&mut self, mem: &mut Memory) -> Result<(), String> {
        if self.mode == Mode::Source {
            let n = Note::parse(&self.source);
            self.front = n.front;
            self.body = n.body;
        }
        let today = cortex_core::date::iso(cortex_core::date::today());
        if self.front.text("updated") != today {
            self.front.set_text("updated", &today);
        }
        let note = self.note();
        match mem.save(&self.folder, &self.path, &note, "@user") {
            Ok(()) => {
                self.dirty = false;
                self.saved = true;
                self.needs_commit = true;
                self.disk = note.render();
                self.error = None;
                self.side(mem);
                Ok(())
            }
            Err(e) => {
                self.error = Some(e.to_string());
                Err(e.to_string())
            }
        }
    }

    /// En quittant la note : la dernière frappe, puis le commit.
    pub fn finish(&mut self, mem: &mut Memory) -> Result<(), String> {
        if self.dirty {
            self.save(mem)?;
        }
        if self.needs_commit {
            self.needs_commit = false;
            crate::trace(|| format!("commit de {}", self.path));
            let r = mem.commit_note(&self.folder, &self.path, &self.title, "@user").map_err(|e| e.to_string());
            crate::trace(|| format!("commit : {r:?}"));
            r?;
            // (l'éditeur reste si l'on revient à la note : son historique compte ce commit)
            self.side(mem);
        }
        Ok(())
    }

    /// L'index a changé : la note relue si on ne l'écrit pas et qu'elle a changé ailleurs.
    pub fn external_change(&mut self, mem: &mut Memory) {
        if !self.dirty {
            if let Ok(raw) = mem.read_raw(&self.folder, &self.path) {
                if raw != self.disk {
                    self.load(mem);
                    return;
                }
            }
        }
        self.side(mem);
    }

    /// Le mode d'affichage (aperçu en direct, lecture, source).
    pub fn mode(&self) -> Mode {
        self.mode
    }

    /// Passe à `m` (ou revient à l'aperçu en direct si on y est déjà).
    pub fn toggle(&mut self, m: Mode) {
        let next = if self.mode == m { Mode::Live } else { m };
        if self.mode == Mode::Source && next != Mode::Source {
            let n = Note::parse(&self.source);
            if n.render() != self.note().render() {
                self.front = n.front;
                self.body = n.body;
                self.touch();
            }
        }
        if next == Mode::Source {
            self.source = self.note().render();
        }
        self.mode = next;
    }

    pub fn state_text(&self) -> String {
        if let Some(e) = &self.error {
            return e.clone();
        }
        if !self.writable {
            "Lecture seule".into()
        } else if self.dirty {
            "Modifiée…".into()
        } else if self.saved {
            "Enregistrée".into()
        } else {
            "À jour".into()
        }
    }

    pub fn mode_text(&self) -> &'static str {
        match self.mode {
            Mode::Live => "Aperçu en direct",
            Mode::Reading => "Lecture",
            Mode::Source => "Source",
        }
    }
}

/// L'écran d'une note.
pub fn show(ui: &mut Ui, cx: &mut Cx, ed: &mut Editor) {
    let t = cx.t;
    // l'enregistrement à la pause (1,2 s sans frappe)
    if ed.dirty && ed.last_edit.is_some_and(|e| e.elapsed() > Duration::from_millis(1200)) {
        let _ = ed.save(cx.mem);
        *cx.reload = true;
    }
    if ed.dirty {
        ui.ctx().request_repaint_after(Duration::from_millis(300));
    }
    bar(ui, cx, ed);
    if ed.missing {
        ui.add_space(40.0);
        ui.vertical_centered(|ui| widgets::text(ui, &format!("Cette note n'existe plus : {}", ed.path), theme::body(theme::TEXT), t.text2));
        return;
    }
    egui::ScrollArea::vertical().id_salt(("note", &ed.folder, &ed.path)).auto_shrink([false, false]).show(ui, |ui| {
        let avail = ui.available_width();
        let left = if avail > MAX_WIDTH + 2.0 * LEFT { LEFT } else { 32.0 };
        let width = (avail - left - 32.0).clamp(240.0, MAX_WIDTH);
        ui.add_space(26.0);
        ui.horizontal(|ui| {
            ui.add_space(left);
            ui.vertical(|ui| {
                ui.set_width(width);
                if ed.mode == Mode::Source {
                    source(ui, &t, ed);
                } else {
                    title(ui, &t, ed);
                    ui.add_space(10.0);
                    properties(ui, cx, ed);
                    ui.add_space(18.0);
                    if let Some(target) = body(ui, &t, ed, width) {
                        follow(cx, ed, target);
                    }
                }
                ui.add_space(120.0);
            });
        });
    });
}

/// La barre de 44 px : le chemin, la visibilité, Copier le lien, le menu.
fn bar(ui: &mut Ui, cx: &mut Cx, ed: &mut Editor) {
    let t = cx.t;
    let (rect, _) = ui.allocate_exact_size(vec2(ui.available_width(), theme::BAR), Sense::hover());
    ui.painter().line_segment([rect.left_bottom(), rect.right_bottom()], Stroke::new(1.0, t.line));
    let mut child = ui.new_child(egui::UiBuilder::new().max_rect(rect.shrink2(vec2(20.0, 0.0))).layout(egui::Layout::left_to_right(egui::Align::Center)));
    let ui = &mut child;
    ui.spacing_mut().item_spacing.x = 6.0;
    for (path, label) in model::crumbs(model::dir_of(&ed.path)) {
        if widgets::link(ui, &t, &label, theme::body(theme::SMALL)).clicked() {
            cx.go(Route::Cat(path));
        }
        widgets::text(ui, "›", theme::body(theme::SMALL), t.text3);
    }
    let title = widgets::ellipsis(ui, &ed.title, &theme::body(theme::SMALL), 360.0);
    widgets::text(ui, &title, theme::body(theme::SMALL), t.text1);
    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
        let menu = widgets::icon_button(ui, &t, Icon::More, "Plus", false);
        egui::Popup::menu(&menu).show(|ui| {
            ui.set_min_width(220.0);
            if ui.button(format!("{}   Ctrl+E", if ed.mode == Mode::Reading { "Aperçu en direct" } else { "Lecture" })).clicked() {
                ed.toggle(Mode::Reading);
            }
            if ui.button(format!("{}   Ctrl+Maj+E", if ed.mode == Mode::Source { "Aperçu en direct" } else { "Source" })).clicked() {
                ed.toggle(Mode::Source);
            }
            if let Some(f) = cx.mem.folders.iter().find(|f| f.cfg.name == ed.folder) {
                let file = cortex_core::fsutil::from_slash(&f.root, &ed.path);
                if ui.button("Ouvrir le fichier").clicked() {
                    crate::host::open(&file.display().to_string());
                }
                if ui.button("Copier le chemin du fichier").clicked() {
                    crate::host::copy(&file.display().to_string());
                }
            }
            if ed.writable && ui.button("Retirer la note").clicked() {
                match cx.mem.delete(&ed.folder, &ed.path, "@user") {
                    Ok(()) => {
                        ed.dirty = false;
                        ed.needs_commit = false;
                        *cx.reload = true;
                        cx.say(format!("« {} » retirée (l'historique git la garde)", ed.title));
                        cx.go(Route::Cat(model::dir_of(&ed.path).to_string()));
                    }
                    Err(e) => cx.say(e.to_string()),
                }
            }
        });
        if widgets::button(ui, &t, Some(Icon::Link), "Copier le lien", widgets::Kind::Quiet, true).clicked() {
            crate::host::copy(&format!("[[{}]]", ed.title));
            cx.say("Lien copié");
        }
        if let Some((ai, _)) = &ed.ai {
            widgets::ai_badge(ui, &t, ai, false);
        }
    });
}

fn title(ui: &mut Ui, t: &Tokens, ed: &mut Editor) {
    let mut s = ed.title.clone();
    let r = ui.add(
        egui::TextEdit::singleline(&mut s)
            .font(theme::bold(theme::H1))
            .text_color(t.text1)
            .frame(Frame::NONE)
            .margin(Margin::ZERO)
            .desired_width(f32::INFINITY)
            .interactive(ed.writable && ed.mode != Mode::Reading)
            .hint_text("Titre"),
    );
    if ed.focus_title {
        ed.focus_title = false;
        r.request_focus();
        let mut st = egui::TextEdit::load_state(ui.ctx(), r.id).unwrap_or_default();
        st.cursor.set_char_range(Some(CCursorRange::two(CCursor::new(0), CCursor::new(s.chars().count()))));
        st.store(ui.ctx(), r.id);
    }
    if r.changed() {
        ed.title = s.clone();
        ed.front.set_text("title", s.trim());
        ed.touch();
    }
}

/// Une ligne de propriété : l'icône et le nom (150 px), puis la valeur.
fn prop_row(ui: &mut Ui, t: &Tokens, icon: Icon, name: &str, value: impl FnOnce(&mut Ui)) {
    ui.horizontal(|ui| {
        ui.set_min_height(26.0);
        ui.spacing_mut().item_spacing.x = 6.0;
        let (rect, _) = ui.allocate_exact_size(vec2(156.0, 22.0), Sense::hover());
        icons::paint(ui.painter(), Rect::from_min_size(pos2(rect.min.x + 2.0, rect.center().y - 7.0), vec2(14.0, 14.0)), icon, t.text2);
        ui.painter().text(pos2(rect.min.x + 28.0, rect.center().y), Align2::LEFT_CENTER, name, theme::body(theme::SMALL), t.text2);
        value(ui);
    });
}

fn properties(ui: &mut Ui, cx: &mut Cx, ed: &mut Editor) {
    let t = cx.t;
    let writable = ed.writable && ed.mode == Mode::Live;
    ui.spacing_mut().item_spacing.y = 4.0;
    // le genre
    prop_row(ui, &t, Icon::Doc, "Type", |ui| {
        let cur = ed.front.text("type");
        if writable {
            egui::ComboBox::from_id_salt("type").selected_text(egui::RichText::new(model::kind(&cur)).font(theme::body(theme::SMALL))).show_ui(ui, |ui| {
                for k in model::KINDS {
                    if ui.selectable_label(cur == *k, model::kind(k)).clicked() && cur != *k {
                        ed.front.set_text("type", k);
                        ed.touch();
                    }
                }
            });
        } else {
            widgets::text(ui, &model::kind(&cur), theme::body(theme::SMALL), t.text1);
        }
    });
    for (key, label, icon) in [("domains", "Domaines", Icon::Folder), ("projects", "Projets", Icon::Folder), ("tags", "Étiquettes", Icon::Tag)] {
        prop_row(ui, &t, icon, label, |ui| list_prop(ui, cx, ed, key, writable));
    }
    prop_row(ui, &t, Icon::User, "Auteur", |ui| {
        let a = ed.front.text("author");
        if !a.is_empty() && a != "@user" {
            widgets::dot(ui, t.agent_color(&a));
        }
        widgets::text(ui, &model::author(&a), theme::body(theme::SMALL), t.text1);
    });
    prop_row(ui, &t, Icon::Sparkle, "Vu par l'IA", |ui| {
        let Some((ai, origin)) = ed.ai.clone() else { return };
        let badge = widgets::ai_badge(ui, &t, &ai, true);
        let from = match &origin {
            AiOrigin::Own => String::new(),
            AiOrigin::Category(c) => {
                let label = model::crumbs(c).last().map(|(_, l)| l.clone()).unwrap_or_else(|| c.clone());
                format!("hérité de « {label} »")
            }
            AiOrigin::Folder => format!("réglage du dossier « {} »", ed.folder),
            AiOrigin::Default => "par défaut".into(),
        };
        if !from.is_empty() {
            widgets::text(ui, &from, theme::body(theme::SMALL), t.text2);
        }
        if writable {
            egui::Popup::menu(&badge).show(|ui| {
                ui.set_min_width(200.0);
                for (label, v) in [("Hérité de la catégorie", None), ("Oui, tous les agents", Some("yes")), ("Non, privé", Some("no")), ("Seulement un modèle local", Some("local"))] {
                    let on = match (v, &origin) {
                        (None, o) => *o != AiOrigin::Own,
                        (Some(v), AiOrigin::Own) => ai.encode() == v,
                        _ => false,
                    };
                    if ui.selectable_label(on, label).clicked() {
                        match v {
                            None => ed.front.remove("ai"),
                            Some(v) => ed.front.set_text("ai", v),
                        }
                        ed.touch();
                    }
                }
            });
        }
    });
    prop_row(ui, &t, Icon::Clock, "Modifiée", |ui| {
        let d = ed.front.text("updated");
        let d = if d.is_empty() { ed.front.text("created") } else { d };
        widgets::text(ui, &model::day(&d, true), theme::body(theme::SMALL), t.text1);
        if !ed.history.is_empty() {
            widgets::text(ui, "·", theme::body(theme::SMALL), t.text3);
            widgets::icon(ui, Icon::Branch, t.text2, 12.0);
            let n = ed.history.len();
            widgets::text(ui, &format!("{}{n} version{}", if n >= 12 { "12+ " } else { "" }, if n > 1 { "s" } else { "" }).replace("12+ 12", "12+"), theme::body(theme::SMALL), t.text1);
        }
    });
    if ed.front.get("valid").is_some_and(|v| v.as_text() == "false") {
        prop_row(ui, &t, Icon::Warning, "Valable", |ui| {
            widgets::pill(ui, "Périmée : hors du briefing", Some(Icon::Warning), t.sunken, t.warning_text, None);
            if writable && widgets::link(ui, &t, "La rétablir", theme::body(theme::SMALL)).clicked() {
                ed.front.remove("valid");
                ed.touch();
            }
        });
    }
}

/// Une propriété en liste (domaines, projets, étiquettes) : des pastilles, un « + » pour ajouter.
fn list_prop(ui: &mut Ui, cx: &mut Cx, ed: &mut Editor, key: &'static str, writable: bool) {
    let t = cx.t;
    let values = ed.front.list(key);
    let mut remove = None;
    for (i, v) in values.iter().enumerate() {
        let r = if key == "tags" {
            widgets::tag(ui, &t, v)
        } else {
            ui.horizontal(|ui| {
                ui.spacing_mut().item_spacing.x = 2.0;
                widgets::dot(ui, t.domain_color(&cortex_core::note::slug(v)));
                widgets::link(ui, &t, v, theme::body(theme::SMALL))
            })
            .inner
        };
        let r = if writable { r.on_hover_text("Clic droit : retirer") } else { r };
        if r.clicked() {
            match key {
                "domains" => cx.go(Route::Cat(format!("domains/{}", find_dir(cx, "domains", v)))),
                "projects" => cx.go(Route::Cat(format!("projects/{}", find_dir(cx, "projects", v)))),
                _ => cx.go(Route::Tags(Some(v.clone()))),
            }
        }
        if writable && r.secondary_clicked() {
            remove = Some(i);
        }
    }
    if let Some(i) = remove {
        let mut v = values.clone();
        v.remove(i);
        if v.is_empty() {
            ed.front.remove(key);
        } else {
            ed.front.set_list(key, &v);
        }
        ed.touch();
    }
    if !writable {
        if values.is_empty() {
            widgets::text(ui, "—", theme::body(theme::SMALL), t.text3);
        }
        return;
    }
    match &mut ed.adding {
        Some((k, text)) if *k == key => {
            let r = ui.add(egui::TextEdit::singleline(text).desired_width(140.0).font(theme::body(theme::SMALL)).hint_text(if key == "tags" { "étiquette" } else { "nom" }));
            r.request_focus();
            let enter = ui.input(|i| i.key_pressed(egui::Key::Enter));
            let esc = ui.input(|i| i.key_pressed(egui::Key::Escape));
            // la complétion : les noms connus qui commencent par ce qu'on tape
            let typed = text.trim().trim_start_matches('#').to_lowercase();
            let known: Vec<String> = known_values(cx, key).into_iter().filter(|k| !typed.is_empty() && k.to_lowercase().starts_with(&typed) && !values.contains(k)).take(5).collect();
            for k in &known {
                if widgets::pill(ui, k, None, t.sunken, t.text2, None).on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                    *text = k.clone();
                }
            }
            if enter || (r.lost_focus() && !esc && !text.trim().is_empty()) {
                let v = text.trim().trim_start_matches('#').to_string();
                if !v.is_empty() && !values.contains(&v) {
                    let mut all = values.clone();
                    all.push(v);
                    ed.front.set_list(key, &all);
                    ed.touch();
                }
                ed.adding = None;
            } else if esc || r.lost_focus() {
                ed.adding = None;
            }
        }
        _ => {
            if widgets::icon_button(ui, &t, Icon::Plus, "Ajouter", false).clicked() {
                ed.adding = Some((key, String::new()));
            }
            if values.is_empty() {
                widgets::text(ui, "—", theme::body(theme::SMALL), t.text3);
            }
        }
    }
}

/// Les noms déjà employés : les catégories de `domains/` et `projects/`, ou les étiquettes.
fn known_values(cx: &Cx, key: &str) -> Vec<String> {
    match key {
        "tags" => cx.data.tags.iter().map(|(t, _)| t.clone()).collect(),
        root => {
            let mut out = Vec::new();
            fn walk(c: &model::Cat, out: &mut Vec<String>) {
                for ch in &c.children {
                    out.push(ch.name().to_string());
                    walk(ch, out);
                }
            }
            if let Some(r) = cx.data.tree.iter().find(|c| c.path == root) {
                walk(r, &mut out);
            }
            out
        }
    }
}

/// Le dossier d'une catégorie d'après son nom (`fasmarm` : `dev/fasmarm`).
fn find_dir(cx: &Cx, root: &str, name: &str) -> String {
    let slug = cortex_core::note::slug(name);
    fn walk(c: &model::Cat, slug: &str, root: &str) -> Option<String> {
        for ch in &c.children {
            if ch.name() == slug {
                return Some(ch.path.trim_start_matches(&format!("{root}/")).to_string());
            }
            if let Some(p) = walk(ch, slug, root) {
                return Some(p);
            }
        }
        None
    }
    cx.data.tree.iter().find(|c| c.path == root).and_then(|r| walk(r, &slug, root)).unwrap_or(slug)
}

/// Le texte de la note dans l'éditeur-lecteur ; rend le lien cliqué.
fn body(ui: &mut Ui, t: &Tokens, ed: &mut Editor, width: f32) -> Option<Target> {
    let id = ui.scope_id().with(("body", &ed.folder, &ed.path));
    let mode = if ed.writable { ed.mode } else { Mode::Reading };
    let focused = ui.memory(|m| m.has_focus(id));
    let active = if mode == Mode::Live && focused {
        egui::TextEdit::load_state(ui.ctx(), id).and_then(|s| s.cursor.char_range()).map(|r| {
            let a = md::byte_of(&ed.body, r.primary.index.0);
            let b = md::byte_of(&ed.body, r.secondary.index.0);
            md::lines_of(&ed.body, a, b)
        })
    } else {
        None
    };
    let laid = RefCell::new(md::Layout::default());
    let tt = *t;
    let mut layouter = |ui: &Ui, buf: &dyn TextBuffer, wrap: f32| -> Arc<Galley> {
        let (job, l) = md::layout(buf.as_str(), active.clone(), mode, &tt, wrap);
        *laid.borrow_mut() = l;
        ui.ctx().fonts_mut(|f| f.layout_job(job))
    };
    // les fonds (blocs de code, citations) sous le texte
    let back = ui.painter().add(Shape::Noop);
    let before = ed.body.clone();
    let out = egui::TextEdit::multiline(&mut ed.body)
        .id(id)
        .frame(Frame::NONE)
        .margin(Margin::ZERO)
        .desired_width(width)
        .desired_rows(4)
        .lock_focus(true)
        .interactive(mode != Mode::Reading)
        .hint_text("Écrire…  (Markdown : # titre, **gras**, [[lien]], #étiquette, ```code```)")
        .layouter(&mut layouter)
        .show(ui);
    if ed.body != before {
        ed.touch();
    }
    let lay = laid.into_inner();
    let g = &out.galley;
    let origin = out.galley_pos;
    let at = |ci: usize| -> Rect { g.pos_from_cursor(CCursor::new(ci)).translate(origin.to_vec2()) };
    let p = ui.painter();
    let mut backs = Vec::new();
    let mut clicked_task: Option<(usize, bool)> = None;
    let pointer = ui.input(|i| i.pointer.interact_pos());
    // à l'appui, pas au clic : au relâchement, l'éditeur a déjà mis le curseur sur la ligne, qui montre alors son
    // Markdown (plus de case ni de lien à suivre)
    let pressed = ui.input(|i| i.pointer.primary_pressed());
    for d in &lay.decos {
        match d {
            Deco::CodeBlock { first, last } => {
                let top = at(*first).min.y - 6.0;
                let bottom = row_bottom(g, *last, origin) + 6.0;
                let r = Rect::from_min_max(pos2(origin.x - 12.0, top), pos2(origin.x + width + 12.0, bottom));
                backs.push(Shape::rect_filled(r, CornerRadius::same(6), t.sunken));
            }
            Deco::Quote { first, last, callout } => {
                let top = at(*first).min.y + 2.0;
                let bottom = row_bottom(g, *last, origin) - 2.0;
                if *callout {
                    let r = Rect::from_min_max(pos2(origin.x - 12.0, top - 6.0), pos2(origin.x + width + 12.0, bottom + 6.0));
                    backs.push(Shape::rect_filled(r, CornerRadius::same(6), t.ai_bg));
                }
                let bar = Rect::from_min_max(pos2(origin.x - 10.0, top), pos2(origin.x - 7.0, bottom));
                backs.push(Shape::rect_filled(bar, CornerRadius::same(1), if *callout { t.accent } else { t.line_strong }));
            }
            Deco::Bullet { at: ci } => {
                let r = at(*ci);
                p.circle_filled(pos2(r.min.x + 5.0, r.center().y + 1.0), 2.6, t.text1);
            }
            Deco::Task { at: ci, done, byte } => {
                let r = at(*ci);
                let b = Rect::from_center_size(pos2(r.min.x + 8.0, r.center().y + 1.0), vec2(14.0, 14.0));
                if *done {
                    p.rect_filled(b, CornerRadius::same(3), t.accent);
                    icons::paint(p, b.shrink(2.0), Icon::Check, t.on_accent);
                } else {
                    p.rect_stroke(b, CornerRadius::same(3), Stroke::new(1.2, t.line_strong), StrokeKind::Inside);
                }
                if pressed && pointer.is_some_and(|pos| b.expand(3.0).contains(pos)) && ed.writable {
                    clicked_task = Some((*byte, *done));
                }
            }
            Deco::Rule { at: ci } => {
                let r = at(*ci);
                let y = r.center().y;
                p.line_segment([pos2(origin.x, y), pos2(origin.x + width, y)], Stroke::new(1.0, t.line_strong));
            }
        }
    }
    ui.painter().set(back, Shape::Vec(backs));
    if let Some((byte, done)) = clicked_task {
        let mark = if done { "[ ]" } else { "[x]" };
        if ed.body.get(byte..byte + 3).is_some_and(|m| m.starts_with('[')) {
            ed.body.replace_range(byte..byte + 3, mark);
            ed.touch();
        }
        // cocher n'est pas écrire : la ligne reste en aperçu
        ui.memory_mut(|m| m.surrender_focus(id));
    }
    // un lien : un clic en lecture ; en aperçu, un clic hors de la ligne du curseur, ou Ctrl+clic
    let hover = out.response.hover_pos();
    if let Some(pos) = hover {
        let c = g.cursor_from_pos(pos - origin).index.0;
        if let Some((_, target)) = lay.links.iter().find(|(r, _)| r.start <= c && c < r.end) {
            let ctrl = ui.input(|i| i.modifiers.command);
            if mode == Mode::Reading || ctrl || active.is_none() {
                ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
            }
            if pressed && (mode == Mode::Reading || ctrl || !on_active_line(&ed.body, &active, c)) {
                ui.memory_mut(|m| m.surrender_focus(id));
                return Some(target.clone());
            }
        }
    }
    None
}

/// Le bas de la ligne de la galerie où est le caractère `ci`.
fn row_bottom(g: &Galley, ci: usize, origin: egui::Pos2) -> f32 {
    let r = g.pos_from_cursor(CCursor::new(ci));
    let line_end = g.rows.iter().find(|row| row.rect().min.y <= r.center().y && r.center().y <= row.rect().max.y).map_or(r.max.y, |row| row.rect().max.y);
    line_end + origin.y
}

fn on_active_line(text: &str, active: &Option<std::ops::Range<usize>>, ci: usize) -> bool {
    let b = md::byte_of(text, ci);
    active.as_ref().is_some_and(|a| a.start <= b && b <= a.end)
}

/// Le mode Source : le fichier entier, en-tête compris.
fn source(ui: &mut Ui, t: &Tokens, ed: &mut Editor) {
    let tt = *t;
    let mut layouter = |ui: &Ui, buf: &dyn TextBuffer, wrap: f32| -> Arc<Galley> {
        let (job, _) = md::layout(buf.as_str(), None, Mode::Source, &tt, wrap);
        ui.ctx().fonts_mut(|f| f.layout_job(job))
    };
    let before = ed.source.clone();
    egui::TextEdit::multiline(&mut ed.source)
        .frame(Frame::NONE)
        .margin(Margin::ZERO)
        .desired_width(f32::INFINITY)
        .desired_rows(20)
        .code_editor()
        .interactive(ed.writable)
        .layouter(&mut layouter)
        .show(ui);
    if ed.source != before {
        ed.touch();
    }
}

/// Suivre un lien : une note (créée si elle n'existe pas encore), une adresse, une étiquette.
fn follow(cx: &mut Cx, ed: &Editor, target: Target) {
    match target {
        Target::Note(name) => {
            if let Some(m) = cx.data.find(&name) {
                let r = Route::Note { folder: m.folder.clone(), path: m.path.clone() };
                cx.go(r);
            } else if ed.writable {
                match cx.mem.create(&ed.folder, model::dir_of(&ed.path), &name, "note", "", "@user") {
                    Ok(path) => {
                        *cx.reload = true;
                        cx.say(format!("« {name} » créée"));
                        cx.go(Route::Note { folder: ed.folder.clone(), path });
                    }
                    Err(e) => cx.say(e.to_string()),
                }
            }
        }
        Target::Url(u) => crate::host::open(&u),
        Target::Tag(tag) => cx.go(Route::Tags(Some(tag))),
    }
}

/// Le panneau de droite d'une note : rétroliens, liens sortants, historique.
pub fn panel(ui: &mut Ui, cx: &mut Cx, ed: &mut Editor) {
    let t = cx.t;
    egui::ScrollArea::vertical().id_salt("panel").auto_shrink([false, false]).show(ui, |ui| {
        ui.spacing_mut().item_spacing.y = 0.0;
        ui.add_space(6.0);
        widgets::section(ui, &t, "Rétroliens", Some(ed.links.back.len()));
        if ed.links.back.is_empty() {
            empty(ui, &t, "Aucune note ne mène ici");
        }
        for m in ed.links.back.clone() {
            let sub = format!("{} · {}", model::dir_of(&m.path), model::author(&m.author));
            if note_row(ui, &t, &m.title, &sub, Icon::Doc).clicked() {
                cx.go(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
            }
        }
        ui.add_space(8.0);
        widgets::section(ui, &t, "Liens sortants", Some(ed.links.out.len()));
        if ed.links.out.is_empty() {
            empty(ui, &t, "Pas de [[lien]] dans cette note");
        }
        for l in ed.links.out.clone() {
            match &l.note {
                Some(m) => {
                    let sub = format!("{} · {}", model::kind(&m.kind).to_lowercase(), model::dir_of(&m.path));
                    if note_row(ui, &t, &m.title, &sub, if m.kind == "snippet" { Icon::Code } else { Icon::Doc }).clicked() {
                        cx.go(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
                    }
                }
                None => {
                    if note_row(ui, &t, &l.target, "pas encore écrite : clic pour la créer", Icon::Plus).clicked() {
                        follow(cx, ed, Target::Note(l.target.clone()));
                    }
                }
            }
        }
        ui.add_space(8.0);
        widgets::section(ui, &t, "Historique", None);
        if ed.history.is_empty() {
            empty(ui, &t, "Pas d'historique : le dossier n'est pas un dépôt git");
        }
        for (_, date, author, msg) in &ed.history {
            let msg = msg.trim_start_matches("memory : ");
            let line = format!("{} · {} · {}", model::day(date, false), model::author(author), msg);
            ui.horizontal(|ui| {
                ui.set_min_height(28.0);
                ui.add_space(14.0);
                widgets::icon(ui, Icon::Branch, t.text2, 13.0);
                let s = widgets::ellipsis(ui, &line, &theme::body(theme::SMALL), ui.available_width() - 14.0);
                widgets::text(ui, &s, theme::body(theme::SMALL), t.text1).on_hover_text(line);
            });
        }
        ui.add_space(12.0);
    });
}

fn empty(ui: &mut Ui, t: &Tokens, s: &str) {
    Frame::new().inner_margin(Margin { left: 14, right: 12, top: 2, bottom: 6 }).show(ui, |ui| {
        widgets::wrapped(ui, s, theme::body(theme::CAPTION), t.text3);
    });
}

fn note_row(ui: &mut Ui, t: &Tokens, title: &str, sub: &str, icon: Icon) -> egui::Response {
    let mut r = Row::new(title);
    r.icon = Some(icon);
    r.sub = Some(sub);
    r.show(ui, t).0
}

/// Un texte Markdown en lecture seule (un résumé de catégorie, une proposition) ; rend le lien cliqué.
pub fn markdown(ui: &mut Ui, t: &Tokens, id: egui::Id, text: &str, width: f32) -> Option<Target> {
    let tt = *t;
    let laid = RefCell::new(md::Layout::default());
    let mut layouter = |ui: &Ui, buf: &dyn TextBuffer, wrap: f32| -> Arc<Galley> {
        let (job, l) = md::layout(buf.as_str(), None, Mode::Reading, &tt, wrap);
        *laid.borrow_mut() = l;
        ui.ctx().fonts_mut(|f| f.layout_job(job))
    };
    let back = ui.painter().add(Shape::Noop);
    let mut s = text.to_string();
    let out = egui::TextEdit::multiline(&mut s).id(id).frame(Frame::NONE).margin(Margin::ZERO).desired_width(width).desired_rows(1).interactive(false).layouter(&mut layouter).show(ui);
    let lay = laid.into_inner();
    let g = &out.galley;
    let origin = out.galley_pos;
    let at = |ci: usize| -> Rect { g.pos_from_cursor(CCursor::new(ci)).translate(origin.to_vec2()) };
    let mut backs = Vec::new();
    for d in &lay.decos {
        match d {
            Deco::CodeBlock { first, last } => {
                let r = Rect::from_min_max(pos2(origin.x - 12.0, at(*first).min.y - 6.0), pos2(origin.x + width + 12.0, row_bottom(g, *last, origin) + 6.0));
                backs.push(Shape::rect_filled(r, CornerRadius::same(6), t.sunken));
            }
            Deco::Bullet { at: ci } => {
                let r = at(*ci);
                ui.painter().circle_filled(pos2(r.min.x + 5.0, r.center().y + 1.0), 2.6, t.text1);
            }
            Deco::Quote { first, last, .. } => {
                let bar = Rect::from_min_max(pos2(origin.x - 10.0, at(*first).min.y + 2.0), pos2(origin.x - 7.0, row_bottom(g, *last, origin) - 2.0));
                backs.push(Shape::rect_filled(bar, CornerRadius::same(1), t.line_strong));
            }
            _ => {}
        }
    }
    ui.painter().set(back, Shape::Vec(backs));
    let resp = ui.interact(out.response.rect, id.with("click"), Sense::click());
    if let Some(pos) = resp.hover_pos() {
        let c = g.cursor_from_pos(pos - origin).index.0;
        if let Some((_, target)) = lay.links.iter().find(|(r, _)| r.start <= c && c < r.end) {
            ui.ctx().set_cursor_icon(egui::CursorIcon::PointingHand);
            if resp.clicked() {
                return Some(target.clone());
            }
        }
    }
    None
}
