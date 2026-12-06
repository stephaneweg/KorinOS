//! « Ce que l'agent saura » (maquette d) : le briefing d'un projet tel que chaque agent le recevrait au début d'une
//! séance, par agent (son budget, à qui il part), en parties (la barre), ce qui a été coupé, le texte ; à droite, ses
//! sources, ce que l'IA ne voit pas, ce qui est trop long. Le bouton « Consolider la mémoire du projet… » ouvre la
//! séance de consolidation (SECOND-CERVEAU.md §7.3).

use std::collections::{HashMap, HashSet};
use std::path::PathBuf;

use egui::{pos2, vec2, Align, CornerRadius, Frame, Layout, Margin, Rect, Sense, Stroke, Ui};

use cortex_agents::prep::System;
use cortex_agents::vibe;
use cortex_core::{Brief, BriefRequest, Memory, Viewer};

use crate::app::{Cx, Data, Route};
use crate::icons::Icon;
use crate::model;
use crate::session;
use crate::theme::{self, Tokens};
use crate::views::{note, seance};
use crate::widgets::{self, Kind};

/// Les agents montrés : identifiant, nom, modèle local (sous Windows, l'agent intégré à la place de Vibe).
pub const AGENTS: [(&str, &str, bool); 3] = [
    ("claude-code", "Claude Code", false),
    if cfg!(windows) { ("openai", "Compatible OpenAI", false) } else { ("vibe", "Vibe", false) },
    ("local", "Modèle local", true),
];

/// Le briefing fait pour un projet et un agent.
struct Made {
    key: (String, usize),
    brief: Result<Brief, String>,
    /// le dossier de la séance (le premier `paths:` du projet)
    cwd: Option<PathBuf>,
    at: i64,
    /// les mots de chaque source
    words: HashMap<String, usize>,
    /// ce que l'agent ne voit pas : privé, dépassé
    private: usize,
    stale: usize,
    /// à qui il part
    to: String,
}

/// L'écran et ce qu'il garde.
#[derive(Default)]
pub struct BriefView {
    pub agent: usize,
    made: Option<Made>,
}

/// Ce que l'écran demande à l'app.
pub enum Action {
    /// la séance de consolidation du projet
    Consolidate(String),
}

impl BriefView {
    /// À refaire (la mémoire a changé).
    pub fn invalidate(&mut self) {
        self.made = None;
    }

    /// La ligne de la barre d'état.
    pub fn status(&self, home: Option<&std::path::Path>) -> Option<String> {
        let m = self.made.as_ref()?;
        let dir = m.cwd.as_ref().map(|c| seance::show_path(&c.to_string_lossy(), home)).unwrap_or_else(|| "aucun dossier".into());
        Some(format!("Briefing fait à {} pour {dir}", session::hhmm(m.at)))
    }

    fn make(&mut self, mem: &Memory, data: &Data, project: &str) {
        let key = (project.to_string(), self.agent);
        if self.made.as_ref().is_some_and(|m| m.key == key) {
            return;
        }
        let (id, _, local) = AGENTS[self.agent];
        let cwd = project_dir(mem, data, project);
        let brief = mem.brief(&BriefRequest { cwd: cwd.clone(), agent: id.into(), local, budget: None }).map_err(|e| e.to_string());
        let mut words = HashMap::new();
        if let Ok(b) = &brief {
            for p in &b.parts {
                for (src, _) in &p.notes {
                    let n = src
                        .split_once(':')
                        .and_then(|(f, path)| mem.read_raw(f, path).ok())
                        .map(|raw| cortex_core::Note::parse(&raw).body.split_whitespace().count())
                        .unwrap_or(0);
                    words.insert(src.clone(), n);
                }
            }
        }
        // ce que l'utilisateur voit et pas l'agent
        let viewer = Viewer::Agent { name: id.into(), local };
        let seen: HashSet<(String, String)> = mem.list(&viewer, "").unwrap_or_default().into_iter().map(|m| (m.folder, m.path)).collect();
        let (mut private, mut stale) = (0, 0);
        for m in &data.all {
            if model::hidden(&m.path) || seen.contains(&(m.folder.clone(), m.path.clone())) {
                continue;
            }
            if m.valid {
                private += 1;
            } else {
                stale += 1;
            }
        }
        let to = match id {
            "claude-code" => "envoyé à Anthropic à chaque séance, en cache après le premier message".to_string(),
            "vibe" | "openai" => {
                let sys = System::detect();
                let r = if id == "vibe" {
                    vibe::read(&vibe::home(&sys)).recipient(None)
                } else {
                    // (l'agent intégré : son premier point d'accès)
                    let c = vibe::read(&sys.endpoints_home());
                    c.models.first().map(|m| vibe::recipient(&m.api_base)).unwrap_or_else(|| "son point d'accès".into())
                };
                if r == "cette machine" {
                    "rien ne sort de la machine".into()
                } else {
                    format!("envoyé à {r} à chaque séance")
                }
            }
            _ => "rien ne sort de la machine".into(),
        };
        self.made = Some(Made { key, brief, cwd, at: session::now(), words, private, stale, to });
    }
}

/// Le dossier d'un projet : le premier `paths:` de son résumé.
pub fn project_dir(mem: &Memory, data: &Data, project: &str) -> Option<PathBuf> {
    let path = format!("{project}/_summary.md");
    let m = data.all.iter().find(|m| m.path == path)?;
    let raw = mem.read_raw(&m.folder, &m.path).ok()?;
    let first = cortex_core::Note::parse(&raw).front.list("paths").into_iter().next()?;
    Some(mem.places.expand(&first))
}

/// Le projet dont on parle quand on est ailleurs : celui de la page ou de la note ouverte, sinon le premier.
pub fn project_of(route: &Route, data: &Data) -> Option<String> {
    let path = match route {
        Route::Cat(c) => c.clone(),
        Route::Note { path, .. } => path.clone(),
        Route::Brief(p) => return Some(p.clone()),
        _ => String::new(),
    };
    let parts: Vec<&str> = path.split('/').collect();
    if parts.len() >= 2 && parts[0] == "projects" {
        return Some(format!("projects/{}", parts[1]));
    }
    data.tree.iter().find(|c| c.path == "projects").and_then(|c| c.children.first()).map(|c| c.path.clone())
}

fn part_colors(t: &Tokens) -> [egui::Color32; 8] {
    [t.text2, t.agents.acp, t.accent, t.agents.claude, t.domains[3], t.agents.vibe, t.domains[5], t.line_strong]
}

/// Le contenu.
pub fn show(ui: &mut Ui, cx: &mut Cx, v: &mut BriefView, project: &str) -> Option<Action> {
    let t = cx.t;
    v.make(cx.mem, cx.data, project);
    let label = cx.data.tree.iter().find_map(|r| r.find(project)).map(|c| c.label.clone()).unwrap_or_else(|| project.to_string());
    let mut action = None;
    let mut go = None;
    // l'en-tête
    Frame::new().inner_margin(Margin { left: 20, right: 20, top: 0, bottom: 0 }).show(ui, |ui| {
        ui.allocate_ui_with_layout(vec2(ui.available_width(), 44.0), Layout::left_to_right(Align::Center), |ui| {
            ui.spacing_mut().item_spacing.x = 6.0;
            if widgets::link(ui, &t, "Projets", theme::body(theme::SMALL)).clicked() {
                go = Some(Route::Cat("projects".into()));
            }
            widgets::text(ui, "›", theme::body(theme::SMALL), t.text3);
            if widgets::link(ui, &t, &label, theme::body(theme::SMALL)).clicked() {
                go = Some(Route::Cat(project.to_string()));
            }
            widgets::text(ui, "›", theme::body(theme::SMALL), t.text3);
            widgets::text(ui, "Ce que l'agent saura", theme::bold(theme::SMALL), t.text1);
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                if widgets::button(ui, &t, Some(Icon::Refresh), "Consolider la mémoire du projet…", Kind::Secondary, true).clicked() {
                    action = Some(Action::Consolidate(project.to_string()));
                }
            });
        });
    });
    widgets::hline(ui, &t);
    let Some(m) = v.made.as_ref() else { return action };
    let mut pick = None;
    egui::ScrollArea::vertical().id_salt("brief").auto_shrink([false, false]).show(ui, |ui| {
        Frame::new().inner_margin(Margin { left: 40, right: 40, top: 20, bottom: 30 }).show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.spacing_mut().item_spacing.y = 8.0;
            // les agents, leur budget ; le compte et à qui il part
            ui.horizontal_wrapped(|ui| {
                ui.spacing_mut().item_spacing.x = 0.0;
                for (i, (id, name, local)) in AGENTS.iter().enumerate() {
                    let budget = cx.mem.config.brief.budget.get(*id).copied().unwrap_or_else(|| cortex_core::brief::default_budget(id, *local));
                    let on = v.agent == i;
                    let text = format!("{name} · {}", seance::fmt_n(budget));
                    let font = theme::body(theme::SMALL);
                    let w = widgets::text_width(ui, &text, font.clone()) + 46.0;
                    let (r, resp) = ui.allocate_exact_size(vec2(w, 32.0), Sense::click());
                    let p = ui.painter();
                    let corner = match i {
                        0 => CornerRadius { nw: 6, sw: 6, ne: 0, se: 0 },
                        2 => CornerRadius { nw: 0, sw: 0, ne: 6, se: 6 },
                        _ => CornerRadius::ZERO,
                    };
                    p.rect(r, corner, if on { t.accent } else { t.surface }, Stroke::new(1.0, if on { t.accent } else { t.line_strong }), egui::StrokeKind::Inside);
                    let dot = Rect::from_center_size(pos2(r.min.x + 20.0, r.center().y), vec2(20.0, 9.0));
                    let color = if *local { t.domains[2] } else { t.agent_color(id) };
                    p.rect_filled(dot, 4.5, color);
                    p.text(pos2(r.min.x + 36.0, r.center().y), egui::Align2::LEFT_CENTER, text, font, if on { t.on_accent } else { t.text1 });
                    if resp.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                        pick = Some(i);
                    }
                }
                ui.add_space(14.0);
                if let Ok(b) = &m.brief {
                    let mut job = egui::text::LayoutJob::default();
                    job.append(&seance::fmt_n(b.words), 0.0, egui::TextFormat::simple(theme::bold(theme::SMALL), t.text1));
                    job.append(&format!(" mots · {}", m.to), 0.0, egui::TextFormat::simple(theme::body(theme::SMALL), t.text2));
                    ui.add(egui::Label::new(job).wrap());
                }
            });
            let b = match &m.brief {
                Ok(b) => b,
                Err(e) => {
                    widgets::wrapped(ui, &format!("Le briefing ne se fait pas : {e}"), theme::body(theme::SMALL), t.danger_text);
                    return;
                }
            };
            if m.cwd.is_none() {
                widgets::wrapped(ui, "Ce projet n'a pas de dossier (paths: dans son résumé) : le briefing est celui d'une séance hors des projets.", theme::body(theme::CAPTION), t.warning_text);
            }
            // la barre des parties, à l'échelle du budget
            let colors = part_colors(&t);
            let w = ui.available_width();
            let (r, _) = ui.allocate_exact_size(vec2(w, 12.0), Sense::hover());
            let p = ui.painter();
            p.rect_filled(r, 6.0, t.sunken);
            let mut x = r.min.x;
            let scale = w / b.budget.max(b.words).max(1) as f32;
            let n = b.parts.len();
            for (i, part) in b.parts.iter().enumerate() {
                let pw = (part.words as f32 * scale).min(r.max.x - x);
                if pw <= 0.0 {
                    break;
                }
                let corner = CornerRadius { nw: if i == 0 { 6 } else { 0 }, sw: if i == 0 { 6 } else { 0 }, ne: if i + 1 == n { 6 } else { 0 }, se: if i + 1 == n { 6 } else { 0 } };
                p.rect_filled(Rect::from_min_size(pos2(x, r.min.y), vec2(pw, 12.0)), corner, colors[i % colors.len()]);
                x += pw;
            }
            // la légende
            ui.horizontal_wrapped(|ui| {
                ui.spacing_mut().item_spacing.x = 14.0;
                for (i, part) in b.parts.iter().enumerate() {
                    ui.horizontal(|ui| {
                        ui.spacing_mut().item_spacing.x = 5.0;
                        widgets::dot(ui, colors[i % colors.len()]);
                        widgets::text(ui, &part.name, theme::body(theme::CAPTION), t.text2).on_hover_text(format!("{} mots", seance::fmt_n(part.words)));
                    });
                }
            });
            if !b.cut.is_empty() {
                Frame::new().fill(t.sunken).corner_radius(CornerRadius::same(6)).inner_margin(Margin::symmetric(12, 8)).show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    widgets::wrapped(ui, &format!("Coupé pour ce modèle : {}. Tout reste trouvable par la recherche.", b.cut.join(", ")), theme::body(theme::SMALL), t.warning_text);
                });
            }
            ui.add_space(4.0);
            Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(22, 18)).show(ui, |ui| {
                ui.set_width(ui.available_width());
                let width = ui.available_width();
                if let Some(target) = note::markdown(ui, &t, ui.scope_id().with(("brief-text", &m.key)), &b.text, width) {
                    go = crate::views::category::target_route(cx.data, target);
                }
            });
        });
    });
    if let Some(i) = pick {
        if i != v.agent {
            v.agent = i;
            v.made = None;
            ui.ctx().request_repaint();
        }
    }
    if let Some(r) = go {
        cx.go(r);
    }
    action
}

/// Le panneau de droite : les sources, ce que l'IA ne voit pas, ce qui est trop long.
pub fn panel(ui: &mut Ui, cx: &mut Cx, v: &BriefView) {
    let t = cx.t;
    let Some(m) = &v.made else { return };
    let Ok(b) = &m.brief else { return };
    let mut go = None;
    egui::ScrollArea::vertical().id_salt("brief-panel").auto_shrink([false, false]).show(ui, |ui| {
        Frame::new().inner_margin(Margin::symmetric(16, 14)).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 6.0;
            widgets::text(ui, "Sources", theme::bold(theme::H3), t.text1);
            ui.add_space(4.0);
            let mut seen = HashSet::new();
            for part in &b.parts {
                for (src, title) in &part.notes {
                    if !seen.insert(src.clone()) {
                        continue;
                    }
                    let path = src.split_once(':').map(|(_, p)| p).unwrap_or(src);
                    let words = m.words.get(src).copied().unwrap_or(0);
                    let r = ui.horizontal(|ui| {
                        widgets::icon(ui, Icon::Doc, t.text2, 14.0);
                        let avail = ui.available_width() - 50.0;
                        let shown = widgets::ellipsis(ui, path, &theme::mono(theme::CAPTION), avail);
                        let r = ui.add(egui::Label::new(egui::RichText::new(shown).font(theme::mono(theme::CAPTION)).color(t.text1)).sense(Sense::click())).on_hover_text(title);
                        ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                            widgets::text(ui, &seance::fmt_n(words), theme::body(theme::CAPTION), t.text2);
                        });
                        r
                    });
                    if r.inner.on_hover_cursor(egui::CursorIcon::PointingHand).clicked() {
                        if let Some((f, p)) = src.split_once(':') {
                            go = Some(Route::Note { folder: f.into(), path: p.into() });
                        }
                    }
                }
            }
            if seen.is_empty() {
                widgets::text(ui, "Aucune note : séance hors des projets", theme::body(theme::CAPTION), t.text3);
            }
            ui.add_space(12.0);
            widgets::text(ui, "Pas montré à l'IA", theme::body(theme::SMALL), t.text2);
            let row = |ui: &mut Ui, icon: Icon, text: &str, n: usize| {
                ui.horizontal(|ui| {
                    widgets::icon(ui, icon, t.text2, 14.0);
                    widgets::text(ui, text, theme::body(theme::SMALL), t.text1);
                    ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                        widgets::text(ui, &format!("{n} note{}", if n > 1 { "s" } else { "" }), theme::body(theme::CAPTION), t.text2);
                    });
                });
            };
            row(ui, Icon::Lock, "Privé (ai: non, ou pas cet agent)", m.private);
            row(ui, Icon::Clock, "Notes dépassées (valid: false)", m.stale);
            // ce qui est trop long : une partie qui prend plus du quart du budget
            let share = b.budget / 4;
            let long: Vec<_> = b.parts.iter().filter(|p| p.words > share && p.notes.len() == 1).collect();
            if !long.is_empty() {
                ui.add_space(12.0);
                widgets::text(ui, "À surveiller", theme::body(theme::SMALL), t.text2);
                for p in long {
                    let (src, title) = &p.notes[0];
                    ui.horizontal_wrapped(|ui| {
                        ui.spacing_mut().item_spacing.x = 4.0;
                        widgets::pill(ui, "trop long", Some(Icon::Bolt), t.sunken, t.warning_text, None);
                        widgets::text(ui, &format!("« {title} » prend {} mots pour une part de {}.", seance::fmt_n(p.words), seance::fmt_n(share)), theme::body(theme::SMALL), t.text1);
                        if widgets::link(ui, &t, "Le raccourcir", theme::body(theme::SMALL)).clicked() {
                            if let Some((f, path)) = src.split_once(':') {
                                go = Some(Route::Note { folder: f.into(), path: path.into() });
                            }
                        }
                    });
                }
            }
        });
    });
    if let Some(r) = go {
        cx.go(r);
    }
}
