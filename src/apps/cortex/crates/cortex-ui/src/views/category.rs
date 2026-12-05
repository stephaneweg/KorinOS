//! L'accueil (les notes récentes) et la page d'une catégorie : son résumé, ses sous-catégories, ses notes.

use egui::{vec2, CornerRadius, Frame, Margin, Stroke, Ui};

use cortex_core::Meta;

use crate::app::{Cx, Route};
use crate::icons::Icon;
use crate::model::{self, Cat};
use crate::theme::{self, Tokens};
use crate::views::{dbview, note};
use crate::widgets::{self, Row};

/// La colonne d'une page : marges et largeur.
pub fn page(ui: &mut Ui, id: &str, body: impl FnOnce(&mut Ui, f32)) {
    egui::ScrollArea::vertical().id_salt(id).auto_shrink([false, false]).show(ui, |ui| {
        let avail = ui.available_width();
        let left = if avail > 900.0 { 56.0 } else { 28.0 };
        let width = (avail - left - 28.0).clamp(240.0, 860.0);
        ui.add_space(28.0);
        ui.horizontal(|ui| {
            ui.add_space(left);
            ui.vertical(|ui| {
                ui.set_width(width);
                body(ui, width);
            });
        });
        ui.add_space(60.0);
    });
}

/// Une note dans une liste : titre, genre, chemin, date, auteur.
pub fn note_line(ui: &mut Ui, t: &Tokens, m: &Meta, show_dir: bool) -> egui::Response {
    let sub = {
        let mut s = vec![model::kind(&m.kind)];
        if show_dir {
            s.push(model::dir_of(&m.path).to_string());
        }
        s.push(model::day(&m.updated, false));
        if !m.author.is_empty() && m.author != "@user" {
            s.push(model::author(&m.author));
        }
        s.join(" · ")
    };
    let mut r = Row::new(&m.title);
    r.icon = Some(if m.kind == "snippet" { Icon::Code } else { Icon::Doc });
    r.sub = Some(&sub);
    r.show(ui, t).0
}

fn card(ui: &mut Ui, t: &Tokens, body: impl FnOnce(&mut Ui)) {
    Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(0, 6)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.spacing_mut().item_spacing.y = 0.0;
        body(ui);
    });
}

/// Rien de choisi : ce qui a bougé dernièrement, et ce qui attend.
pub fn home(ui: &mut Ui, cx: &mut Cx) {
    let t = cx.t;
    let data = cx.data;
    let mut go = None;
    page(ui, "home", |ui, _| {
        widgets::text(ui, "Mémoire", theme::bold(theme::H1), t.text1);
        ui.add_space(6.0);
        let n = data.all.iter().filter(|m| !model::hidden(&m.path)).count();
        widgets::text(ui, &format!("{n} notes · {} étiquettes · {} bouts de code", data.tags.len(), data.snippets.iter().map(|(_, v)| v.len()).sum::<usize>()), theme::body(theme::SMALL), t.text2);
        ui.add_space(18.0);
        if !data.review.is_empty() {
            Frame::new().fill(t.ai_bg).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(14, 10)).show(ui, |ui| {
                ui.set_width(ui.available_width());
                ui.horizontal(|ui| {
                    widgets::icon(ui, Icon::Inbox, t.ai_ink, 14.0);
                    widgets::text(ui, &format!("{} élément(s) à relire : propositions des agents, conflits", data.review.len()), theme::body(theme::SMALL), t.ai_ink);
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        if widgets::button(ui, &t, None, "Relire", widgets::Kind::Secondary, true).clicked() {
                            go = Some(Route::Review);
                        }
                    });
                });
            });
            ui.add_space(18.0);
        }
        widgets::text(ui, "Modifiées dernièrement", theme::bold(theme::H3), t.text1);
        ui.add_space(8.0);
        let mut recent: Vec<&Meta> = data.all.iter().filter(|m| !model::hidden(&m.path) && !model::is_summary(&m.path)).collect();
        recent.sort_by(|a, b| b.updated.cmp(&a.updated).then(a.title.cmp(&b.title)));
        if recent.is_empty() {
            widgets::wrapped(ui, "La mémoire est vide. « Nouvelle note » en écrit une ; les agents en proposent aussi, qui attendent dans « À relire ».", theme::body(theme::TEXT), t.text2);
            return;
        }
        card(ui, &t, |ui| {
            for m in recent.iter().take(14) {
                if note_line(ui, &t, m, true).clicked() {
                    go = Some(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
                }
            }
        });
        ui.add_space(22.0);
        widgets::text(ui, "Catégories", theme::bold(theme::H3), t.text1);
        ui.add_space(8.0);
        tiles(ui, &t, data.tree.iter().filter(|c| c.count > 0), &mut go);
    });
    if let Some(r) = go {
        cx.go(r);
    }
}

/// Des tuiles de catégories, en grille.
fn tiles<'a>(ui: &mut Ui, t: &Tokens, cats: impl Iterator<Item = &'a Cat>, go: &mut Option<Route>) {
    let cats: Vec<&Cat> = cats.collect();
    let w = ui.available_width();
    let cols = ((w + 12.0) / 212.0).floor().max(1.0) as usize;
    let tile_w = (w - 12.0 * (cols as f32 - 1.0)) / cols as f32;
    for chunk in cats.chunks(cols) {
        ui.horizontal(|ui| {
            ui.spacing_mut().item_spacing.x = 12.0;
            for c in chunk {
                let (rect, resp) = ui.allocate_exact_size(vec2(tile_w, 64.0), egui::Sense::click());
                let p = ui.painter();
                p.rect(rect, CornerRadius::same(theme::RADIUS), if resp.hovered() { t.hover } else { t.raised }, Stroke::new(1.0, t.line), egui::StrokeKind::Inside);
                p.circle_filled(rect.min + vec2(18.0, 22.0), 4.0, t.domain_color(c.name()));
                p.text(rect.min + vec2(30.0, 22.0), egui::Align2::LEFT_CENTER, &c.label, theme::bold(theme::TEXT), t.text1);
                let sub = format!("{} note{}{}", c.count, if c.count > 1 { "s" } else { "" }, if c.children.is_empty() { String::new() } else { format!(" · {} sous-catégories", c.children.len()) });
                p.text(rect.min + vec2(14.0, 44.0), egui::Align2::LEFT_CENTER, sub, theme::body(theme::CAPTION), t.text2);
                if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                    *go = Some(Route::Cat(c.path.clone()));
                }
            }
        });
        ui.add_space(12.0);
    }
}

/// La page d'une catégorie : son en-tête, puis l'une de ses vues (Aperçu, Tableau, Cartes, Par type : dbview).
pub fn show(ui: &mut Ui, cx: &mut Cx, path: &str, views: &mut dbview::Views) {
    let t = cx.t;
    let data = cx.data;
    let cat = data.tree.iter().find_map(|r| r.find(path)).cloned();
    let mut go = None;
    let mut new_here = false;
    let summary_ai = cat.as_ref().and_then(|c| c.summary.as_ref()).and_then(|s| cx.mem.visibility(&s.folder, &s.path).ok());
    // l'en-tête : le chemin, le nom, le compte ; vu par l'IA, nouvelle note
    egui::Frame::new().inner_margin(Margin { left: 20, right: 20, top: 0, bottom: 0 }).show(ui, |ui| {
        ui.allocate_ui_with_layout(vec2(ui.available_width(), 44.0), egui::Layout::left_to_right(egui::Align::Center), |ui| {
            ui.spacing_mut().item_spacing.x = 6.0;
            let crumbs = model::crumbs(path);
            for (i, (p, label)) in crumbs.iter().enumerate() {
                if i + 1 == crumbs.len() {
                    break;
                }
                if widgets::link(ui, &t, label, theme::body(theme::SMALL)).clicked() {
                    go = Some(Route::Cat(p.clone()));
                }
                widgets::text(ui, "›", theme::body(theme::SMALL), t.text3);
            }
            let label = cat.as_ref().map_or_else(|| crumbs.last().map(|c| c.1.clone()).unwrap_or_default(), |c| c.label.clone());
            widgets::text(ui, &label, theme::bold(theme::TEXT), t.text1);
            if let Some(c) = &cat {
                widgets::text(ui, &format!("{} note{}", c.count, if c.count > 1 { "s" } else { "" }), theme::body(theme::SMALL), t.text2);
            }
            ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                if widgets::button(ui, &t, Some(Icon::Plus), "Nouvelle note", widgets::Kind::Secondary, true).clicked() {
                    new_here = true;
                }
                // un projet : ce que l'agent en saura au début d'une séance (écran d)
                if path.starts_with("projects/") && path.matches('/').count() == 1 && widgets::button(ui, &t, Some(Icon::Sparkle), "Ce que l'agent saura", widgets::Kind::Secondary, true).clicked() {
                    go = Some(Route::Brief(path.to_string()));
                }
                if let Some(ai) = &summary_ai {
                    let (text, _) = widgets::ai_text(ai, false);
                    let r = if matches!(ai, cortex_core::Ai::No) {
                        widgets::pill(ui, &format!("{text} (catégorie)"), Some(Icon::Lock), t.priv_bg, t.priv_ink, None)
                    } else {
                        widgets::pill(ui, &format!("{text} (catégorie)"), Some(Icon::Sparkle), t.ai_bg, t.ai_ink, None)
                    };
                    r.on_hover_text("Ce que la catégorie montre aux agents (son résumé le dit, ses notes en héritent)");
                }
            });
        });
    });
    widgets::hline(ui, &t);
    match &cat {
        None => {
            page(ui, &format!("cat-{path}"), |ui, _| {
                widgets::text(ui, &format!("La catégorie « {path} » est vide"), theme::bold(theme::H2), t.text1);
                ui.add_space(12.0);
                if widgets::button(ui, &t, Some(Icon::Plus), "Nouvelle note ici", widgets::Kind::Primary, true).clicked() {
                    new_here = true;
                }
            });
        }
        Some(cat) => {
            let cfg = views.cfg(cx.mem, path);
            let all = dbview::notes_of(cat);
            let mut kinds: Vec<String> = Vec::new();
            for m in &all {
                let k = dbview::kind_key(&m.kind).to_string();
                if !kinds.contains(&k) {
                    kinds.push(k);
                }
            }
            kinds.sort_by_key(|k| model::KINDS.iter().position(|x| x == k).unwrap_or(99));
            let mut text = views.filter_mut(path).clone();
            let mut changed = None;
            let mut moved = None;
            egui::Frame::new().inner_margin(Margin { left: 20, right: 20, top: 2, bottom: 0 }).show(ui, |ui| {
                let shown = dbview::filtered(&all, &cfg, &text, &data.facets);
                changed = dbview::toolbar(ui, &t, &cfg, &kinds, shown.len(), all.len(), &mut text);
                match cfg.view.as_str() {
                    "overview" => {}
                    "cards" => go = go.take().or(dbview::cards(ui, &t, &shown, &data.facets)),
                    "kinds" => {
                        let (g, m) = dbview::kinds(ui, &t, &shown, &data.facets);
                        go = go.take().or(g);
                        moved = m;
                    }
                    _ => {
                        let (g, s) = dbview::table(ui, &t, &cfg, &shown, &data.facets);
                        go = go.take().or(g);
                        changed = changed.take().or(s);
                    }
                }
            });
            *views.filter_mut(path) = text;
            if cfg.view == "overview" {
                overview(ui, cx, cat, &mut go);
            }
            if let Some(c) = changed {
                if let Err(e) = views.set(cx.mem, path, c) {
                    cx.say(format!("Vue non enregistrée : {e}"));
                }
            }
            if let Some((folder, p, kind)) = moved {
                match dbview::set_kind(cx.mem, &folder, &p, &kind) {
                    Ok(()) => {
                        *cx.reload = true;
                        cx.say(format!("Type changé : {}", model::kind(&kind).to_lowercase()));
                    }
                    Err(e) => cx.say(format!("Type non changé : {e}")),
                }
            }
        }
    }
    if new_here {
        let folder = cx.mem.folders.iter().find(|f| f.cfg.write && f.problem.is_none()).map(|f| f.cfg.name.clone());
        match folder {
            Some(folder) => match cx.mem.create(&folder, path, "Sans titre", "note", "", "@user") {
                Ok(p) => {
                    *cx.reload = true;
                    go = Some(Route::Note { folder, path: p });
                }
                Err(e) => cx.say(e.to_string()),
            },
            None => cx.say("Aucun dossier de mémoire où écrire"),
        }
    }
    if let Some(r) = go {
        cx.go(r);
    }
}

/// L'aperçu d'une catégorie : son résumé, ses sous-catégories, ses notes.
fn overview(ui: &mut Ui, cx: &mut Cx, cat: &Cat, go: &mut Option<Route>) {
    let t = cx.t;
    let data = cx.data;
    let summary_text = cat.summary.as_ref().and_then(|s| cx.mem.read_raw(&s.folder, &s.path).ok()).map(|raw| cortex_core::Note::parse(&raw).body);
    page(ui, &format!("cat-{}", cat.path), |ui, width| {
        if let (Some(s), Some(text)) = (&cat.summary, &summary_text) {
            Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(18, 14)).show(ui, |ui| {
                ui.set_width(width - 36.0);
                ui.horizontal(|ui| {
                    widgets::text(ui, "Résumé", theme::body(theme::CAPTION), t.text3);
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        if widgets::link(ui, &t, "Ouvrir", theme::body(theme::CAPTION)).clicked() {
                            *go = Some(Route::Note { folder: s.folder.clone(), path: s.path.clone() });
                        }
                    });
                });
                ui.add_space(6.0);
                let text = if text.trim().is_empty() { "(vide)" } else { text.as_str() };
                if let Some(target) = note::markdown(ui, &t, ui.scope_id().with(("summary", &s.path)), text, width - 36.0) {
                    *go = target_route(data, target);
                }
            });
            ui.add_space(20.0);
        }
        if !cat.children.is_empty() {
            widgets::text(ui, "Sous-catégories", theme::bold(theme::H3), t.text1);
            ui.add_space(8.0);
            tiles(ui, &t, cat.children.iter(), go);
            ui.add_space(10.0);
        }
        if !cat.notes.is_empty() {
            widgets::text(ui, "Notes", theme::bold(theme::H3), t.text1);
            ui.add_space(8.0);
            card(ui, &t, |ui| {
                for m in &cat.notes {
                    if note_line(ui, &t, m, false).clicked() {
                        *go = Some(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
                    }
                }
            });
        }
    });
}

/// Où mène un lien cliqué hors de l'éditeur (une note inconnue ne mène nulle part).
pub fn target_route(data: &crate::app::Data, target: crate::md::Target) -> Option<Route> {
    match target {
        crate::md::Target::Note(n) => data.find(&n).map(|m| Route::Note { folder: m.folder.clone(), path: m.path.clone() }),
        crate::md::Target::Url(u) => {
            crate::host::open(&u);
            None
        }
        crate::md::Target::Tag(tag) => Some(Route::Tags(Some(tag))),
    }
}
