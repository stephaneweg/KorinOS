//! La palette (écran i) : Ctrl+O cherche dans la mémoire (titres, texte, `#étiquette` pour filtrer), Ctrl+P les
//! commandes. ↑ ↓ pour choisir, Entrée pour ouvrir, Échap pour fermer.

use egui::text::{LayoutJob, TextFormat};
use egui::{pos2, vec2, Align2, CornerRadius, Frame, Key, Margin, Rect, Sense, Stroke, Ui};

use cortex_core::index::{MARK_CLOSE, MARK_OPEN};
use cortex_core::{Hit, Query, Viewer};

use crate::app::{Cx, Route};
use crate::icons::{self, Icon};
use crate::model;
use crate::theme::{self, Tokens};
use crate::widgets;

/// Les commandes de Ctrl+P : (ce que `App::command` reçoit, le libellé, le raccourci).
pub const COMMANDS: &[(&str, &str, &str)] = &[
    ("new", "Nouvelle note", "Ctrl+Alt+N"),
    ("new-session", "Nouvelle séance", "Ctrl+N"),
    ("work", "Accueil", "Ctrl+1"),
    ("memory", "Accueil de la mémoire", "Ctrl+2"),
    ("sessions", "Dernière séance", ""),
    ("close-session", "Clore la séance", ""),
    ("delete-session", "Supprimer la séance", ""),
    ("open", "Rechercher dans la mémoire", "Ctrl+O"),
    ("review", "À relire", "Ctrl+R"),
    ("snippets", "Bouts de code", ""),
    ("tags", "Étiquettes", ""),
    ("capture", "Capture rapide", if cfg!(windows) { "Win+Alt+N" } else { "Ctrl+Maj+N" }),
    ("import", "Importer des compétences…", ""),
    ("import-notes", "Importer les notes d'un dossier…", ""),
    ("folders", "Dossiers de mémoire…", ""),
    ("graph", "Graphe", ""),
    ("note-graph", "Graphe autour de la note", ""),
    ("brief", "Ce que l'agent saura", ""),
    ("consolidate", "Consolider la mémoire du projet…", ""),
    ("reading", "Lecture / aperçu en direct", "Ctrl+E"),
    ("source", "Source / aperçu en direct", "Ctrl+Maj+E"),
    ("panel", "Afficher ou masquer le panneau de droite", "Ctrl+\\"),
    ("rail", "Afficher ou masquer le rail", ""),
    ("theme", "Thème clair ou sombre", ""),
    ("sync", "Synchroniser les dépôts", "F5"),
    ("reindex", "Refaire l'index", ""),
];

#[derive(Default)]
pub struct Palette {
    open: bool,
    commands: bool,
    text: String,
    sel: usize,
    /// ce qu'a donné la dernière recherche, et pour quel texte
    hits: Vec<Hit>,
    searched: Option<String>,
    focus: bool,
}

/// Le texte cherché : les mots, et les `#étiquettes` en filtre.
fn split(text: &str) -> (String, Vec<String>) {
    let mut words = Vec::new();
    let mut tags = Vec::new();
    for w in text.split_whitespace() {
        match w.strip_prefix('#') {
            Some(t) if !t.is_empty() => tags.push(t.to_string()),
            _ => words.push(w),
        }
    }
    (words.join(" "), tags)
}

impl Palette {
    pub fn open(&mut self, commands: bool) {
        self.open = true;
        self.commands = commands;
        self.text.clear();
        self.sel = 0;
        self.searched = None;
        self.focus = true;
    }

    pub fn is_open(&self) -> bool {
        self.open
    }

    /// Dessine la palette ; rend la commande choisie (Ctrl+P).
    pub fn show(&mut self, ctx: &egui::Context, cx: &mut Cx) -> Option<&'static str> {
        let t = cx.t;
        // la recherche, refaite quand le texte change
        if !self.commands && self.searched.as_deref() != Some(&self.text) {
            let (words, tags) = split(&self.text);
            let mut q = Query::new(&words, Viewer::User);
            q.tags = tags;
            q.limit = 12;
            self.hits = if self.text.trim().is_empty() { Vec::new() } else { cx.mem.search(&q).unwrap_or_default() };
            self.hits.retain(|h| !model::hidden(&h.path));
            self.searched = Some(self.text.clone());
            self.sel = 0;
        }
        let f = cortex_core::note::fold(self.text.trim());
        let cmds: Vec<&(&str, &str, &str)> = COMMANDS.iter().filter(|(_, l, _)| f.is_empty() || cortex_core::note::fold(l).contains(&f)).collect();
        // sans texte : les notes récentes
        let recent: Vec<Hit> = if !self.commands && self.text.trim().is_empty() {
            let mut v: Vec<_> = cx.data.all.iter().filter(|m| !model::hidden(&m.path) && !model::is_summary(&m.path)).collect();
            v.sort_by(|a, b| b.updated.cmp(&a.updated));
            v.into_iter()
                .take(8)
                .map(|m| Hit { folder: m.folder.clone(), path: m.path.clone(), title: m.title.clone(), kind: m.kind.clone(), updated: m.updated.clone(), tags: Vec::new(), excerpt: String::new(), score: 0.0 })
                .collect()
        } else {
            Vec::new()
        };
        let n = if self.commands { cmds.len() } else if self.text.trim().is_empty() { recent.len() } else { self.hits.len() };
        let (up, down, enter, esc) = ctx.input_mut(|i| (i.consume_key(egui::Modifiers::NONE, Key::ArrowUp), i.consume_key(egui::Modifiers::NONE, Key::ArrowDown), i.consume_key(egui::Modifiers::NONE, Key::Enter), i.consume_key(egui::Modifiers::NONE, Key::Escape)));
        if up && self.sel > 0 {
            self.sel -= 1;
        }
        if down && self.sel + 1 < n {
            self.sel += 1;
        }
        let mut chosen: Option<usize> = enter.then_some(self.sel).filter(|&s| s < n);
        let id = egui::Id::unique("palette");
        let modal = egui::Modal::new(id).area(egui::Modal::default_area(id).anchor(Align2::CENTER_TOP, [0.0, 90.0])).backdrop_color(t.scrim).frame(
            Frame::new().fill(t.menu).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(12)).inner_margin(Margin::ZERO).shadow(egui::Shadow { offset: [0, 12], blur: 32, spread: 0, color: t.scrim }),
        );
        let resp = modal.show(ctx, |ui| {
            ui.set_width(640.0);
            ui.spacing_mut().item_spacing.y = 0.0;
            // la ligne de saisie
            Frame::new().inner_margin(Margin { left: 16, right: 16, top: 12, bottom: 12 }).show(ui, |ui| {
                ui.horizontal(|ui| {
                    widgets::icon(ui, if self.commands { Icon::More } else { Icon::Search }, t.text2, 16.0);
                    let r = ui.add(
                        egui::TextEdit::singleline(&mut self.text)
                            .frame(Frame::NONE)
                            .margin(Margin::ZERO)
                            .font(theme::body(16.0))
                            .desired_width(f32::INFINITY)
                            .hint_text(if self.commands { "Une commande" } else { "Rechercher : des mots, #étiquette" }),
                    );
                    if self.focus {
                        r.request_focus();
                        self.focus = false;
                    }
                });
            });
            widgets::hline(ui, &t);
            ui.add_space(6.0);
            egui::ScrollArea::vertical().max_height(420.0).auto_shrink([false, true]).show(ui, |ui| {
                if self.commands {
                    for (i, (_, label, key)) in cmds.iter().enumerate() {
                        let r = item(ui, &t, i == self.sel, Icon::ChevronRight, label, None, key);
                        if r.clicked() {
                            chosen = Some(i);
                        }
                        if r.hovered() && ui.input(|i| i.pointer.delta() != egui::Vec2::ZERO) {
                            self.sel = i;
                        }
                    }
                } else {
                    let list = if self.text.trim().is_empty() { &recent } else { &self.hits };
                    if self.text.trim().is_empty() && !list.is_empty() {
                        widgets::section(ui, &t, "Récentes", None);
                    }
                    for (i, h) in list.iter().enumerate() {
                        let sub = format!("{} · {}", model::dir_of(&h.path), model::day(&h.updated, false));
                        let icon = if h.kind == "snippet" { Icon::Code } else { Icon::Doc };
                        let r = item(ui, &t, i == self.sel, icon, &h.title, Some((&sub, &h.excerpt)), "");
                        if r.clicked() {
                            chosen = Some(i);
                        }
                        if r.hovered() && ui.input(|i| i.pointer.delta() != egui::Vec2::ZERO) {
                            self.sel = i;
                        }
                    }
                    if list.is_empty() && !self.text.trim().is_empty() {
                        Frame::new().inner_margin(Margin::symmetric(16, 14)).show(ui, |ui| {
                            widgets::text(ui, "Rien de trouvé", theme::body(theme::SMALL), t.text2);
                        });
                    }
                }
                ui.add_space(6.0);
            });
            widgets::hline(ui, &t);
            Frame::new().inner_margin(Margin::symmetric(16, 8)).show(ui, |ui| {
                ui.horizontal(|ui| {
                    ui.spacing_mut().item_spacing.x = 6.0;
                    widgets::kbd(ui, &t, "↑↓");
                    widgets::text(ui, "choisir", theme::body(theme::CAPTION), t.text2);
                    widgets::kbd(ui, &t, "Entrée");
                    widgets::text(ui, "ouvrir", theme::body(theme::CAPTION), t.text2);
                    widgets::kbd(ui, &t, "Échap");
                    widgets::text(ui, "fermer", theme::body(theme::CAPTION), t.text2);
                });
            });
        });
        if esc || resp.should_close() {
            self.open = false;
        }
        let i = chosen?;
        self.open = false;
        if self.commands {
            return cmds.get(i).map(|(c, _, _)| *c);
        }
        let list = if self.text.trim().is_empty() { &recent } else { &self.hits };
        if let Some(h) = list.get(i) {
            cx.go(Route::Note { folder: h.folder.clone(), path: h.path.clone() });
        }
        None
    }
}

/// Une ligne de la palette : icône, titre, chemin, extrait aux mots marqués, raccourci.
fn item(ui: &mut Ui, t: &Tokens, selected: bool, icon: Icon, title: &str, sub: Option<(&str, &str)>, key: &str) -> egui::Response {
    let w = ui.available_width();
    let excerpt = sub.map(|(_, e)| e).filter(|e| !e.is_empty());
    let h = match (sub, excerpt) {
        (Some(_), Some(_)) => 62.0,
        (Some(_), None) => 44.0,
        _ => 34.0,
    };
    let (rect, resp) = ui.allocate_exact_size(vec2(w, h), Sense::click());
    let inner = rect.shrink2(vec2(6.0, 1.0));
    let p = ui.painter();
    if selected {
        p.rect_filled(inner, CornerRadius::same(6), t.accent_light);
    } else if resp.hovered() {
        p.rect_filled(inner, CornerRadius::same(6), t.hover);
    }
    let cy = inner.min.y + if sub.is_some() { 15.0 } else { inner.height() / 2.0 };
    icons::paint(p, Rect::from_center_size(pos2(inner.min.x + 20.0, cy), vec2(16.0, 16.0)), icon, if selected { t.accent_text } else { t.text2 });
    let x = inner.min.x + 40.0;
    let right = if key.is_empty() {
        0.0
    } else {
        let g = p.layout_no_wrap(key.to_string(), theme::body(theme::CAPTION), t.text2);
        let wk = g.size().x + 10.0;
        let kr = Rect::from_min_size(pos2(inner.max.x - 12.0 - wk, cy - 9.0), vec2(wk, 18.0));
        p.rect(kr, CornerRadius::same(4), t.face, Stroke::new(1.0, t.line_strong), egui::StrokeKind::Inside);
        p.galley(pos2(kr.min.x + 5.0, kr.center().y - g.size().y / 2.0), g, t.text2);
        wk + 20.0
    };
    let max = inner.max.x - x - right - 12.0;
    let title = widgets::ellipsis(ui, title, &theme::body(theme::TEXT), max);
    let p = ui.painter();
    p.text(pos2(x, cy), Align2::LEFT_CENTER, title, theme::body(theme::TEXT), if selected { t.accent_text } else { t.text1 });
    if let Some((s, _)) = sub {
        let s = widgets::ellipsis(ui, s, &theme::body(theme::CAPTION), max);
        ui.painter().text(pos2(x, inner.min.y + 32.0), Align2::LEFT_CENTER, s, theme::body(theme::CAPTION), t.text2);
    }
    if let Some(e) = excerpt {
        let job = marked(e, t, max);
        let g = ui.ctx().fonts_mut(|f| f.layout_job(job));
        ui.painter_at(inner).galley(pos2(x, inner.min.y + 42.0), g, t.text2);
    }
    resp.on_hover_cursor(egui::CursorIcon::PointingHand)
}

/// Un extrait de l'index, les mots trouvés en surbrillance, sur une ligne.
fn marked(e: &str, t: &Tokens, max: f32) -> LayoutJob {
    let mut job = LayoutJob::default();
    job.wrap.max_width = max;
    job.wrap.max_rows = 1;
    job.wrap.break_anywhere = true;
    let plain = TextFormat::simple(theme::body(theme::CAPTION), t.text2);
    let mut found = TextFormat::simple(theme::body(theme::CAPTION), t.text1);
    found.background = t.found;
    let mut rest = e.replace('\n', " ");
    let mut on = false;
    loop {
        let mark = if on { MARK_CLOSE } else { MARK_OPEN };
        match rest.find(mark) {
            Some(i) => {
                job.append(&rest[..i], 0.0, if on { found.clone() } else { plain.clone() });
                rest = rest[i + mark.len()..].to_string();
                on = !on;
            }
            None => {
                job.append(&rest, 0.0, if on { found.clone() } else { plain.clone() });
                break;
            }
        }
    }
    job
}

#[cfg(test)]
mod tests {
    #[test]
    fn query_split() {
        assert_eq!(super::split("cache #fasmarm jit"), ("cache jit".to_string(), vec!["fasmarm".to_string()]));
    }
}
