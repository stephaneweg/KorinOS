//! Les vues d'une catégorie, à la Notion (docs/DESIGN-CORTEX.md, écran f) : ses notes, sous-catégories comprises, en
//! tableau, en cartes ou en colonnes par type ; un filtre par type, « valides seulement », un tri, un filtre de
//! texte. Le choix (vue, filtres, tri) est enregistré dans `<catégorie>/_views.toml`, un fichier de la mémoire comme
//! les notes (il suit le dépôt git du dossier). Dans « Par type », glisser une carte dans une autre colonne change le
//! type de la note.

use std::collections::HashMap;

use egui::{pos2, vec2, Align2, Color32, CornerRadius, Rect, Sense, Stroke, StrokeKind, Ui};
use serde::{Deserialize, Serialize};

use cortex_core::{Ai, Facets, Memory, Meta, Note};

use crate::app::Route;
use crate::icons::{self, Icon};
use crate::model::{self, Cat};
use crate::theme::{self, Tokens};
use crate::widgets;

/// Les vues, dans l'ordre des onglets.
pub const VIEWS: [(&str, &str); 4] = [("overview", "Aperçu"), ("table", "Tableau"), ("cards", "Cartes"), ("kinds", "Par type")];

/// Les tris : clé, ce qu'on en montre (dans l'ordre décroissant si `desc`).
pub const SORTS: [(&str, &str, &str); 4] = [
    ("updated", "Modifiée, récentes d'abord", "Modifiée, anciennes d'abord"),
    ("title", "Titre, de Z à A", "Titre, de A à Z"),
    ("kind", "Type, de Z à A", "Type, de A à Z"),
    ("author", "Auteur, de Z à A", "Auteur, de A à Z"),
];

/// Le nom du fichier des vues d'une catégorie.
pub const FILE: &str = "_views.toml";

/// Ce qu'on garde d'une vue.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct ViewCfg {
    /// `overview`, `table`, `cards`, `kinds`
    pub view: String,
    /// le type montré (vide : tous)
    pub kind: String,
    /// seulement les notes valides (`valid: false` caché)
    pub valid_only: bool,
    pub sort: String,
    pub desc: bool,
}

impl Default for ViewCfg {
    fn default() -> ViewCfg {
        ViewCfg { view: "table".into(), kind: String::new(), valid_only: false, sort: "updated".into(), desc: true }
    }
}

impl ViewCfg {
    pub fn view_label(&self) -> &'static str {
        VIEWS.iter().find(|(k, _)| *k == self.view).map_or("Tableau", |(_, l)| *l)
    }

    pub fn sort_label(&self) -> &'static str {
        SORTS.iter().find(|(k, _, _)| *k == self.sort).map_or(SORTS[0].1, |(_, d, a)| if self.desc { *d } else { *a })
    }
}

/// Les vues de toutes les catégories ouvertes.
#[derive(Default)]
pub struct Views {
    cfgs: HashMap<String, ViewCfg>,
    filter: HashMap<String, String>,
    /// où la dernière vue a été enregistrée (la barre d'état)
    pub saved: Option<String>,
}

impl Views {
    /// La vue d'une catégorie : celle de son `_views.toml` (le premier dossier de mémoire qui en a un), sinon celle par
    /// défaut.
    pub fn cfg(&mut self, mem: &Memory, dir: &str) -> ViewCfg {
        if let Some(c) = self.cfgs.get(dir) {
            return c.clone();
        }
        let c = mem
            .folders
            .iter()
            .filter(|f| f.problem.is_none())
            .find_map(|f| std::fs::read_to_string(f.root.join(dir).join(FILE)).ok())
            .and_then(|s| toml::from_str::<ViewCfg>(&s).ok())
            .unwrap_or_default();
        self.cfgs.insert(dir.to_string(), c.clone());
        c
    }

    /// Change et enregistre la vue d'une catégorie, dans le dossier de mémoire qui a déjà son `_views.toml`, sinon le
    /// premier où l'on écrit qui a la catégorie.
    pub fn set(&mut self, mem: &mut Memory, dir: &str, cfg: ViewCfg) -> Result<String, String> {
        self.cfgs.insert(dir.to_string(), cfg.clone());
        let rel = if dir.is_empty() { FILE.to_string() } else { format!("{dir}/{FILE}") };
        let usable = |f: &&cortex_core::memory::Folder| f.cfg.write && f.problem.is_none();
        let folder = mem
            .folders
            .iter()
            .filter(usable)
            .find(|f| f.root.join(&rel).is_file())
            .or_else(|| mem.folders.iter().filter(usable).find(|f| f.root.join(dir).is_dir()))
            .map(|f| f.cfg.name.clone())
            .ok_or_else(|| "aucun dossier de mémoire où écrire".to_string())?;
        let text =
            format!("# Les vues de la catégorie (Cortex) : la vue choisie, ses filtres et son tri.\n{}", toml::to_string(&cfg).map_err(|e| e.to_string())?);
        mem.write_files(&folder, &[(rel.clone(), Some(text.into_bytes()))], &format!("Vue « {} » de {dir}", cfg.view_label()), "@user")
            .map_err(|e| e.to_string())?;
        self.saved = Some(format!("Vue « {} » enregistrée dans {rel}", cfg.view_label()));
        Ok(rel)
    }

    pub fn filter_mut(&mut self, dir: &str) -> &mut String {
        self.filter.entry(dir.to_string()).or_default()
    }
}

/// Les notes d'une catégorie et de ses sous-catégories (sans les résumés).
pub fn notes_of(cat: &Cat) -> Vec<Meta> {
    let mut v = cat.notes.clone();
    for c in &cat.children {
        v.extend(notes_of(c));
    }
    v
}

/// Ce que la vue montre : les filtres puis le tri.
pub fn filtered(all: &[Meta], cfg: &ViewCfg, text: &str, facets: &HashMap<(String, String), Facets>) -> Vec<Meta> {
    let needle = cortex_core::note::fold(text.trim());
    let mut v: Vec<Meta> = all
        .iter()
        .filter(|m| cfg.kind.is_empty() || kind_key(&m.kind) == cfg.kind)
        .filter(|m| !cfg.valid_only || m.valid)
        .filter(|m| {
            if needle.is_empty() {
                return true;
            }
            let f = facets.get(&(m.folder.clone(), m.path.clone()));
            let hay = format!(
                "{} {} {} {}",
                m.title,
                f.map(|f| f.domains.join(" ")).unwrap_or_default(),
                f.map(|f| f.tags.join(" ")).unwrap_or_default(),
                model::author(&m.author)
            );
            cortex_core::note::fold(&hay).contains(&needle)
        })
        .cloned()
        .collect();
    let key = |m: &Meta| -> String {
        match cfg.sort.as_str() {
            "title" => cortex_core::note::fold(&m.title),
            "kind" => model::kind(&m.kind).to_lowercase(),
            "author" => model::author(&m.author).to_lowercase(),
            _ => m.updated.clone(),
        }
    };
    v.sort_by(|a, b| {
        let o = key(a).cmp(&key(b)).then_with(|| cortex_core::note::fold(&a.title).cmp(&cortex_core::note::fold(&b.title)));
        if cfg.desc {
            o.reverse()
        } else {
            o
        }
    });
    v
}

/// Le type d'une note, rangé (`""` : `note`).
pub fn kind_key(k: &str) -> &str {
    if k.is_empty() {
        "note"
    } else {
        k
    }
}

/// « Oui », « Non », « Local » ou les agents : la colonne « Vu par l'IA ».
fn ai_pill(ui: &mut Ui, t: &Tokens, ai: &str) {
    let ai = Ai::decode(ai);
    let (text, on) = match &ai {
        Ai::Yes => ("Oui".to_string(), true),
        Ai::No => ("Non".to_string(), false),
        Ai::Local => ("Local".to_string(), true),
        Ai::Agents(a) => (a.join(", "), true),
    };
    if on {
        widgets::pill(ui, &text, Some(Icon::Sparkle), t.ai_bg, t.ai_ink, None);
    } else {
        widgets::pill(ui, &text, Some(Icon::Lock), t.priv_bg, t.priv_ink, None);
    }
}

fn domains_of(f: Option<&Facets>) -> String {
    match f {
        Some(f) if !f.domains.is_empty() => f.domains.join(", "),
        _ => "—".into(),
    }
}

/// Une pastille de texte peinte (type, étiquette) ; rend sa largeur.
fn chip(p: &egui::Painter, ui: &Ui, at: egui::Pos2, text: &str, fill: Color32, ink: Color32, stroke: Option<Color32>) -> f32 {
    let font = theme::body(theme::CAPTION);
    let w = widgets::text_width(ui, text, font.clone()) + 16.0;
    let r = Rect::from_min_size(at, vec2(w, 22.0));
    p.rect(r, CornerRadius::same(11), fill, stroke.map_or(Stroke::NONE, |c| Stroke::new(1.0, c)), StrokeKind::Inside);
    p.text(pos2(r.min.x + 8.0, r.center().y), Align2::LEFT_CENTER, text, font, ink);
    w
}

/// L'onglet des vues, les filtres, le compte, le champ « Filtrer cette vue » ; rend la vue changée.
pub fn toolbar(ui: &mut Ui, t: &Tokens, cfg: &ViewCfg, kinds: &[String], shown: usize, total: usize, text: &mut String) -> Option<ViewCfg> {
    let mut out = None;
    // les onglets
    ui.horizontal(|ui| {
        ui.spacing_mut().item_spacing.x = 4.0;
        for (key, label) in VIEWS {
            let font = theme::body(theme::TEXT);
            let w = widgets::text_width(ui, label, font.clone()) + 24.0;
            let (rect, resp) = ui.allocate_exact_size(vec2(w, 38.0), Sense::click());
            let on = cfg.view == key;
            let p = ui.painter();
            if resp.hovered() && !on {
                p.rect_filled(rect.shrink2(vec2(0.0, 4.0)), 6.0, t.hover);
            }
            p.text(rect.center(), Align2::CENTER_CENTER, label, font, if on { t.accent_text } else { t.text2 });
            if on {
                p.rect_filled(Rect::from_min_max(pos2(rect.min.x, rect.max.y - 2.0), rect.max), 1.0, t.accent);
            }
            if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() && !on {
                out = Some(ViewCfg { view: key.into(), ..cfg.clone() });
            }
        }
    });
    let (line, _) = ui.allocate_exact_size(vec2(ui.available_width(), 1.0), Sense::hover());
    ui.painter().rect_filled(line, 0.0, t.line);
    if cfg.view == "overview" {
        return out;
    }
    ui.add_space(10.0);
    ui.horizontal(|ui| {
        ui.spacing_mut().item_spacing.x = 8.0;
        // le type
        let label = if cfg.kind.is_empty() { "Type : tous".to_string() } else { format!("Type : {}", model::kind(&cfg.kind).to_lowercase()) };
        let r = widgets::pill(ui, &label, Some(Icon::Filter), if cfg.kind.is_empty() { t.sunken } else { t.accent_light }, t.text1, None);
        egui::Popup::menu(&r).show(|ui| {
            ui.set_min_width(180.0);
            if ui.selectable_label(cfg.kind.is_empty(), "Tous les types").clicked() {
                out = Some(ViewCfg { kind: String::new(), ..cfg.clone() });
            }
            for k in kinds {
                if ui.selectable_label(cfg.kind == *k, model::kind(k)).clicked() {
                    out = Some(ViewCfg { kind: k.clone(), ..cfg.clone() });
                }
            }
        });
        let r = widgets::pill(ui, "Valides seulement", Some(Icon::Filter), if cfg.valid_only { t.accent_light } else { t.sunken }, t.text1, None);
        if r.on_hover_text("Cacher les notes dépassées (valid: false)").on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
            out = Some(ViewCfg { valid_only: !cfg.valid_only, ..cfg.clone() });
        }
        let r = widgets::pill(ui, cfg.sort_label(), Some(Icon::Sort), t.sunken, t.text1, None);
        egui::Popup::menu(&r).show(|ui| {
            ui.set_min_width(220.0);
            for (k, d, a) in SORTS {
                for (desc, label) in [(true, d), (false, a)] {
                    if ui.selectable_label(cfg.sort == k && cfg.desc == desc, label).clicked() {
                        out = Some(ViewCfg { sort: k.into(), desc, ..cfg.clone() });
                    }
                }
            }
        });
        widgets::text(ui, &format!("{shown} sur {total}"), theme::body(theme::SMALL), t.text2);
        ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
            let edit = egui::TextEdit::singleline(text).hint_text("Filtrer cette vue").desired_width(200.0).margin(egui::Margin {
                left: 28,
                right: 8,
                top: 5,
                bottom: 5,
            });
            let r = ui.add(edit);
            icons::paint(ui.painter(), Rect::from_min_size(pos2(r.rect.min.x + 9.0, r.rect.center().y - 6.5), vec2(13.0, 13.0)), Icon::Search, t.text3);
        });
    });
    ui.add_space(12.0);
    out
}

/// Les colonnes du tableau : titre, largeur relative, clé de tri.
const COLUMNS: [(&str, f32, &str); 7] = [
    ("Titre", 0.26, "title"),
    ("Type", 0.10, "kind"),
    ("Domaines", 0.15, ""),
    ("Étiquettes", 0.14, ""),
    ("Auteur", 0.12, "author"),
    ("Vu par l'IA", 0.12, ""),
    ("Modifiée", 0.11, "updated"),
];

/// Le tableau ; rend la note ouverte ou le tri changé.
pub fn table(ui: &mut Ui, t: &Tokens, cfg: &ViewCfg, rows: &[Meta], facets: &HashMap<(String, String), Facets>) -> (Option<Route>, Option<ViewCfg>) {
    let mut go = None;
    let mut sort = None;
    let w = ui.available_width();
    let xs: Vec<f32> = COLUMNS
        .iter()
        .scan(0.0, |acc, c| {
            let x = *acc;
            *acc += c.1 * w;
            Some(x)
        })
        .collect();
    // l'en-tête
    let (head, _) = ui.allocate_exact_size(vec2(w, 34.0), Sense::hover());
    ui.painter().rect_filled(Rect::from_min_max(pos2(head.min.x, head.max.y - 1.0), head.max), 0.0, t.line);
    for (i, (label, frac, key)) in COLUMNS.iter().enumerate() {
        let r = Rect::from_min_size(pos2(head.min.x + xs[i], head.min.y), vec2(frac * w, 34.0));
        let resp = ui.interact(r, ui.scope_id().with(("col", i)), if key.is_empty() { Sense::hover() } else { Sense::click() });
        let on = !key.is_empty() && cfg.sort == *key;
        let text = if on { format!("{label} {}", if cfg.desc { "↓" } else { "↑" }) } else { (*label).to_string() };
        ui.painter().text(pos2(r.min.x + 10.0, r.center().y), Align2::LEFT_CENTER, text, theme::body(theme::SMALL), if on { t.text1 } else { t.text2 });
        if !key.is_empty() && resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
            let desc = if on { !cfg.desc } else { *key == "updated" };
            sort = Some(ViewCfg { sort: (*key).into(), desc, ..cfg.clone() });
        }
    }
    let font = theme::body(theme::SMALL);
    egui::ScrollArea::vertical().id_salt("dbtable").auto_shrink([false, false]).show_rows(ui, 36.0, rows.len(), |ui, range| {
        for m in &rows[range] {
            let (rect, resp) = ui.allocate_exact_size(vec2(w, 36.0), Sense::click());
            let f = facets.get(&(m.folder.clone(), m.path.clone()));
            if resp.hovered() {
                ui.painter().rect_filled(rect, 0.0, t.hover);
            }
            ui.painter().rect_filled(Rect::from_min_max(pos2(rect.min.x, rect.max.y - 1.0), rect.max), 0.0, t.line);
            let cell = |i: usize| Rect::from_min_size(pos2(rect.min.x + xs[i] + 10.0, rect.min.y), vec2(COLUMNS[i].1 * w - 20.0, 36.0));
            let put = |ui: &Ui, i: usize, s: &str, color: Color32| {
                let r = cell(i);
                let s = widgets::ellipsis(ui, s, &font, r.width());
                ui.painter().text(pos2(r.min.x, r.center().y), Align2::LEFT_CENTER, s, font.clone(), color);
            };
            put(ui, 0, &m.title, if m.valid { t.text1 } else { t.text3 });
            put(ui, 1, &model::kind(&m.kind), t.text1);
            put(ui, 2, &domains_of(f), t.text1);
            put(ui, 3, &f.map(|f| f.tags.iter().map(|x| format!("#{x}")).collect::<Vec<_>>().join(" ")).unwrap_or_default(), t.text2);
            {
                let r = cell(4);
                ui.painter().circle_filled(pos2(r.min.x + 4.0, r.center().y), 4.0, t.agent_color(&m.author));
                let s = widgets::ellipsis(ui, &model::author(&m.author), &font, r.width() - 14.0);
                ui.painter().text(pos2(r.min.x + 14.0, r.center().y), Align2::LEFT_CENTER, s, font.clone(), t.text1);
            }
            {
                let r = cell(5);
                let mut child = ui.new_child(egui::UiBuilder::new().max_rect(Rect::from_min_size(pos2(r.min.x, r.center().y - 11.0), vec2(r.width(), 22.0))));
                ai_pill(&mut child, t, &m.ai);
            }
            put(ui, 6, &model::day(&m.updated, false), t.text1);
            if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                go = Some(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
            }
        }
    });
    (go, sort)
}

/// Les cartes, quatre par ligne au plus large.
pub fn cards(ui: &mut Ui, t: &Tokens, rows: &[Meta], facets: &HashMap<(String, String), Facets>) -> Option<Route> {
    let mut go = None;
    let w = ui.available_width();
    let gap = 14.0;
    let cols = ((w + gap) / 300.0).floor().clamp(1.0, 4.0) as usize;
    let cw = (w - gap * (cols as f32 - 1.0)) / cols as f32;
    let ch = 150.0;
    let lines = rows.len().div_ceil(cols);
    egui::ScrollArea::vertical().id_salt("dbcards").auto_shrink([false, false]).show_rows(ui, ch + gap, lines, |ui, range| {
        for line in range {
            let (band, _) = ui.allocate_exact_size(vec2(w, ch + gap), Sense::hover());
            for (c, m) in rows.iter().skip(line * cols).take(cols).enumerate() {
                let rect = Rect::from_min_size(pos2(band.min.x + c as f32 * (cw + gap), band.min.y), vec2(cw, ch));
                let resp = ui.interact(rect, ui.scope_id().with(("card", &m.folder, &m.path)), Sense::click());
                let f = facets.get(&(m.folder.clone(), m.path.clone()));
                let p = ui.painter().clone();
                p.rect(rect, CornerRadius::same(theme::RADIUS), if resp.hovered() { t.hover } else { t.raised }, Stroke::new(1.0, t.line), StrokeKind::Inside);
                chip(&p, ui, rect.min + vec2(14.0, 14.0), &model::kind(&m.kind), t.sunken, t.text2, None);
                {
                    let mut child = ui.new_child(
                        egui::UiBuilder::new()
                            .max_rect(Rect::from_min_size(rect.min + vec2(cw - 110.0, 14.0), vec2(96.0, 22.0)))
                            .layout(egui::Layout::right_to_left(egui::Align::Center)),
                    );
                    ai_pill(&mut child, t, &m.ai);
                }
                let tf = theme::bold(theme::TEXT + 1.0);
                p.text(
                    rect.min + vec2(14.0, 56.0),
                    Align2::LEFT_CENTER,
                    widgets::ellipsis(ui, &m.title, &tf, cw - 28.0),
                    tf,
                    if m.valid { t.text1 } else { t.text3 },
                );
                let sub = format!("{} · modifiée {}", domains_of(f), model::day(&m.updated, false));
                let sf = theme::body(theme::CAPTION);
                p.text(rect.min + vec2(14.0, 80.0), Align2::LEFT_CENTER, widgets::ellipsis(ui, &sub, &sf, cw - 28.0), sf.clone(), t.text2);
                // les étiquettes, puis l'auteur à droite
                let author = model::author(&m.author);
                let aw = widgets::text_width(ui, &author, sf.clone()) + 14.0;
                let mut x = rect.min.x + 14.0;
                for tag in f.map(|f| f.tags.as_slice()).unwrap_or_default().iter().take(4) {
                    let label = format!("#{tag}");
                    if x + widgets::text_width(ui, &label, sf.clone()) + 16.0 > rect.max.x - aw - 20.0 {
                        break;
                    }
                    x += chip(&p, ui, pos2(x, rect.max.y - 36.0), &label, t.surface, t.text2, Some(t.line_strong)) + 6.0;
                }
                p.circle_filled(pos2(rect.max.x - 14.0 - aw + 4.0, rect.max.y - 25.0), 4.0, t.agent_color(&m.author));
                p.text(pos2(rect.max.x - 14.0, rect.max.y - 25.0), Align2::RIGHT_CENTER, author, sf, t.text1);
                if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                    go = Some(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
                }
            }
        }
    });
    go
}

/// Une carte qu'on glisse d'une colonne à l'autre.
#[derive(Clone)]
struct Dragged {
    folder: String,
    path: String,
}

/// Les colonnes par type ; rend la note ouverte, et la note déplacée avec son nouveau type.
pub fn kinds(ui: &mut Ui, t: &Tokens, rows: &[Meta], facets: &HashMap<(String, String), Facets>) -> (Option<Route>, Option<(String, String, String)>) {
    let mut go = None;
    let mut moved = None;
    // les types présents, dans l'ordre des genres connus, puis les autres
    let mut present: Vec<String> = Vec::new();
    for k in model::KINDS.iter().map(|k| k.to_string()).chain(rows.iter().map(|m| kind_key(&m.kind).to_string())) {
        if rows.iter().any(|m| kind_key(&m.kind) == k) && !present.contains(&k) {
            present.push(k);
        }
    }
    if present.is_empty() {
        return (None, None);
    }
    let w = ui.available_width();
    let gap = 14.0;
    let colw = ((w - gap * (present.len() as f32 - 1.0)) / present.len() as f32 - 6.0).max(250.0).floor();
    let h = ui.available_height();
    egui::ScrollArea::horizontal().id_salt("dbkinds").auto_shrink([false, false]).show(ui, |ui| {
        ui.horizontal_top(|ui| {
            ui.spacing_mut().item_spacing.x = gap;
            for (i, k) in present.iter().enumerate() {
                let notes: Vec<&Meta> = rows.iter().filter(|m| kind_key(&m.kind) == k).collect();
                let color = t.domains[i % t.domains.len()];
                let frame = egui::Frame::new()
                    .fill(t.face)
                    .stroke(Stroke::new(1.0, t.line))
                    .corner_radius(CornerRadius::same(theme::RADIUS))
                    .inner_margin(egui::Margin::same(10));
                ui.allocate_ui(vec2(colw, h), |ui| {
                    let (_, dropped) = ui.dnd_drop_zone::<Dragged, _>(frame, |ui| {
                        ui.vertical(|ui| {
                            ui.set_width(colw - 20.0);
                            ui.set_min_height(h - 24.0);
                            ui.horizontal(|ui| {
                                widgets::dot(ui, color);
                                widgets::text(ui, &model::kind(k), theme::bold(theme::TEXT), t.text1);
                                widgets::text(ui, &notes.len().to_string(), theme::body(theme::SMALL), t.text2);
                            });
                            ui.add_space(6.0);
                            egui::ScrollArea::vertical().id_salt(("dbkind", k)).auto_shrink([false, false]).show(ui, |ui| {
                                for m in notes {
                                    let id = ui.scope_id().with(("kcard", &m.folder, &m.path));
                                    let payload = Dragged { folder: m.folder.clone(), path: m.path.clone() };
                                    let r = ui.dnd_drag_source(id, payload, |ui| {
                                        let cw = ui.available_width();
                                        let (rect, _) = ui.allocate_exact_size(vec2(cw, 56.0), Sense::hover());
                                        let p = ui.painter();
                                        p.rect(rect, CornerRadius::same(6), t.raised, Stroke::new(1.0, t.line), StrokeKind::Inside);
                                        let tf = theme::bold(theme::SMALL);
                                        p.text(
                                            rect.min + vec2(12.0, 18.0),
                                            Align2::LEFT_CENTER,
                                            widgets::ellipsis(ui, &m.title, &tf, cw - 24.0),
                                            tf,
                                            if m.valid { t.text1 } else { t.text3 },
                                        );
                                        let sf = theme::body(theme::CAPTION);
                                        let day = model::day(&m.updated, false);
                                        let dw = widgets::text_width(ui, &day, sf.clone());
                                        let f = facets.get(&(m.folder.clone(), m.path.clone()));
                                        p.text(
                                            rect.min + vec2(12.0, 38.0),
                                            Align2::LEFT_CENTER,
                                            widgets::ellipsis(ui, &domains_of(f), &sf, cw - dw - 36.0),
                                            sf.clone(),
                                            t.text2,
                                        );
                                        p.text(pos2(rect.max.x - 12.0, rect.min.y + 38.0), Align2::RIGHT_CENTER, day, sf, t.text2);
                                    });
                                    if r.response.clicked() {
                                        go = Some(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
                                    }
                                    ui.add_space(6.0);
                                }
                            });
                        })
                    });
                    if let Some(d) = dropped {
                        let same = rows.iter().any(|m| m.folder == d.folder && m.path == d.path && kind_key(&m.kind) == k);
                        if !same {
                            moved = Some((d.folder.clone(), d.path.clone(), k.clone()));
                        }
                    }
                });
            }
        });
    });
    (go, moved)
}

/// Change le type d'une note (glissée dans une autre colonne) : l'en-tête, un commit.
pub fn set_kind(mem: &mut Memory, folder: &str, path: &str, kind: &str) -> Result<(), String> {
    let raw = mem.read_raw(folder, path).map_err(|e| e.to_string())?;
    let mut note = Note::parse(&raw);
    note.front.set_text("type", kind);
    mem.write(folder, path, &note, "@user").map_err(|e| e.to_string())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn meta(title: &str, kind: &str, updated: &str, valid: bool) -> Meta {
        Meta {
            folder: "perso".into(),
            path: format!("projects/k/{}.md", title.to_lowercase()),
            title: title.into(),
            kind: kind.into(),
            author: String::new(),
            updated: updated.into(),
            valid,
            ai: "yes".into(),
            lang: String::new(),
            conflict_of: String::new(),
        }
    }

    #[test]
    fn filters_and_sorts() {
        let all = vec![meta("Bêta", "decision", "2026-11-02", true), meta("alpha", "note", "2026-11-05", true), meta("Gamma", "", "2026-11-01", false)];
        let mut facets = HashMap::new();
        facets.insert(
            ("perso".to_string(), "projects/k/gamma.md".to_string()),
            Facets { domains: vec!["wifi".into()], projects: vec![], tags: vec!["rto".into()] },
        );
        let cfg = ViewCfg::default();
        let v = filtered(&all, &cfg, "", &facets);
        assert_eq!(v.iter().map(|m| m.title.as_str()).collect::<Vec<_>>(), ["alpha", "Bêta", "Gamma"]);
        let v = filtered(&all, &ViewCfg { sort: "title".into(), desc: false, ..cfg.clone() }, "", &facets);
        assert_eq!(v.iter().map(|m| m.title.as_str()).collect::<Vec<_>>(), ["alpha", "Bêta", "Gamma"]);
        let v = filtered(&all, &ViewCfg { kind: "note".into(), valid_only: true, ..cfg.clone() }, "", &facets);
        assert_eq!(v.iter().map(|m| m.title.as_str()).collect::<Vec<_>>(), ["alpha"]);
        assert_eq!(filtered(&all, &cfg, "RTO", &facets)[0].title, "Gamma");
        assert_eq!(filtered(&all, &cfg, "beta", &facets)[0].title, "Bêta");
        // ce qu'on enregistre se relit
        let text = toml::to_string(&ViewCfg { view: "cards".into(), ..cfg }).unwrap();
        assert_eq!(toml::from_str::<ViewCfg>(&text).unwrap().view, "cards");
        assert_eq!(toml::from_str::<ViewCfg>("view = \"kinds\"\n").unwrap().sort, "updated");
    }
}
