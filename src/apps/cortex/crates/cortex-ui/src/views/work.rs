//! L'Accueil (docs/etude/CORTEX-EQUIPE.md §9, étape 1 ; écran a de docs/maquettes/cortex/equipe.html) : ce qui attend
//! l'utilisateur (un accord à donner, un agent en panne), ce qui tourne, ce qui vient de finir. On accorde ou on
//! refuse ici, sans ouvrir la séance. Le panneau de droite : les notes à relire, les projets.
//! Tout vient des séances et de la mémoire : l'Accueil n'écrit rien à lui.

use std::time::{Duration, Instant};

use egui::{CornerRadius, Frame, Layout, Margin, Stroke, Ui};

use cortex_core::ReviewItem;

use crate::app::{Cx, Route};
use crate::icons::Icon;
use crate::model;
use crate::session::{self, Item, Live, Meta, Phase};
use crate::theme::{self, Tokens};
use crate::views::category::page;
use crate::views::seance::{self, Sessions};
use crate::widgets::{self, Kind, Row};

/// Ce qui vient de finir : au plus tant de séances.
const DONE_MAX: usize = 6;
/// Après une réponse, le temps où un clic ne répond pas : la demande suivante a pris la place de celle qui est
/// partie, et un double clic l'accorderait sans qu'on l'ait lue.
const ANSWER_GUARD: Duration = Duration::from_millis(700);

/// Où en est une séance, pour l'Accueil.
#[derive(Clone, Debug, PartialEq)]
pub enum State {
    /// l'agent attend un accord
    Asking,
    /// l'agent n'a pas pu finir (ce qu'il en dit)
    Trouble(String),
    Running,
    /// rien n'est en cours
    Rest,
}

impl State {
    pub fn waits(&self) -> bool {
        matches!(self, State::Asking | State::Trouble(_))
    }
}

pub fn state(l: &Live) -> State {
    match (&l.phase, &l.trouble) {
        (Phase::Asking(_), _) => State::Asking,
        (Phase::Working | Phase::Closing, _) => State::Running,
        (_, Some(m)) if !l.s.meta.closed => State::Trouble(m.clone()),
        _ => State::Rest,
    }
}

/// Une séance dans l'Accueil.
#[derive(Clone, Debug, PartialEq)]
pub struct Entry {
    pub id: String,
    pub title: String,
    pub agent: String,
    /// le projet, sinon le dossier
    pub place: String,
    pub state: State,
    /// depuis quand elle est dans cet état (ce qui est fini : son dernier signe)
    pub since: i64,
    /// ce que fait l'agent, ou ce qu'il a dit en dernier
    pub what: String,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Board {
    /// la plus ancienne d'abord : une demande de plus s'ajoute au bout, rien ne bouge sous la souris
    pub waiting: Vec<Entry>,
    pub running: Vec<Entry>,
    /// la plus récente d'abord
    pub done: Vec<Entry>,
}

impl Board {
    /// Range les séances : ce qui a fini hier ou aujourd'hui seulement.
    pub fn of(entries: Vec<Entry>, today: i64) -> Board {
        let mut b = Board::default();
        for e in entries {
            match e.state {
                State::Asking | State::Trouble(_) => b.waiting.push(e),
                State::Running => b.running.push(e),
                State::Rest if e.since.div_euclid(86400) >= today - 1 => b.done.push(e),
                State::Rest => {}
            }
        }
        let order = |a: &Entry, b: &Entry| a.since.cmp(&b.since).then_with(|| a.id.cmp(&b.id));
        b.waiting.sort_by(order);
        b.running.sort_by(order);
        b.done.sort_by(|x, y| order(y, x));
        b.done.truncate(DONE_MAX);
        b
    }

    /// Le titre de l'Accueil.
    pub fn headline(&self) -> String {
        match (self.waiting.len(), self.running.is_empty()) {
            (0, false) => "Tout avance".into(),
            (0, true) => "Rien ne t'attend".into(),
            (1, _) => "Une chose pour toi".into(),
            (n, _) => format!("{} choses pour toi", count(n)),
        }
    }
}

fn count(n: usize) -> String {
    const W: [&str; 7] = ["Deux", "Trois", "Quatre", "Cinq", "Six", "Sept", "Huit"];
    n.checked_sub(2).and_then(|i| W.get(i)).map(|s| s.to_string()).unwrap_or_else(|| n.to_string())
}

/// Ce que fait l'agent en ce moment, par le dernier élément du fil.
pub fn doing(items: &[Item]) -> String {
    match items.last() {
        Some(Item::Tool(t)) if t.memory.is_some() => {
            let s = t.memory_subject();
            if s.is_empty() { "consulte la mémoire".into() } else { format!("consulte la mémoire : {s}") }
        }
        Some(Item::Tool(t)) if !t.title.is_empty() => cortex_core::brief::one_line(&t.title),
        Some(Item::Agent { .. }) => "rédige sa réponse".into(),
        // (une erreur, et rien depuis : l'agent est peut-être bloqué, on le montre)
        Some(Item::Notice { text, error: true }) => cortex_core::brief::one_line(text),
        _ => "réfléchit".into(),
    }
}

/// La première ligne d'un message de l'agent, sans ses marques de Markdown.
pub fn plain(text: &str) -> String {
    cortex_core::brief::one_line(text).replace("**", "").replace('`', "").trim_start_matches(['#', ' ']).to_string()
}

/// « à l'instant », « depuis 12 min », « depuis 3 h ».
pub fn elapsed(since: i64, now: i64) -> String {
    match (now - since).max(0) / 60 {
        0 => "à l'instant".into(),
        m if m < 60 => format!("depuis {m} min"),
        m => format!("depuis {} h", m / 60),
    }
}

/// « vendredi 1 janvier ».
fn date_line(day: i64) -> String {
    const D: [&str; 7] = ["lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi", "dimanche"];
    const M: [&str; 12] = ["janvier", "février", "mars", "avril", "mai", "juin", "juillet", "août", "septembre", "octobre", "novembre", "décembre"];
    let (_, m, d) = cortex_core::date::civil_from_days(day);
    let d = if d == 1 { "1er".to_string() } else { d.to_string() };
    format!("{} {d} {}", D[(day + 3).rem_euclid(7) as usize], M[(m - 1) as usize])
}

pub fn entry(m: &Meta, live: Option<&Live>, said: &str) -> Entry {
    let state = live.map(state).unwrap_or(State::Rest);
    let what = match (&state, live) {
        (State::Trouble(e), _) => cortex_core::brief::one_line(e),
        (State::Running, Some(l)) if l.phase == Phase::Closing => "rédige ses propositions de notes".into(),
        (State::Running, Some(l)) => doing(&l.s.items),
        _ => said.to_string(),
    };
    Entry {
        id: m.id.clone(),
        title: if m.title.is_empty() { "Séance sans message".into() } else { m.title.clone() },
        agent: m.agent.clone(),
        place: m.project_title.clone().unwrap_or_else(|| seance::short_dir(&m.cwd)),
        since: if state == State::Rest { m.updated } else { live.map_or(m.updated, |l| l.since) },
        state,
        what,
    }
}

// ---- l'écran ---------------------------------------------------------------------------------------------------

fn title(ui: &mut Ui, t: &Tokens, s: &str) {
    ui.add_space(24.0);
    widgets::text(ui, s, theme::bold(theme::H3), t.text1);
    ui.add_space(8.0);
}

fn card(ui: &mut Ui, t: &Tokens, body: impl FnOnce(&mut Ui)) {
    Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(0, 6)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.spacing_mut().item_spacing.y = 0.0;
        body(ui);
    });
}

fn line(ui: &mut Ui, t: &Tokens, e: &Entry, right: String) -> bool {
    let sub = if e.what.is_empty() { e.place.clone() } else { format!("{} · {}", e.place, e.what) };
    let mut row = Row::new(&e.title);
    row.dot = Some(t.agent_color(&e.agent));
    row.sub = Some(&sub);
    row.count = Some(right);
    row.show(ui, t).0.clicked()
}

/// Rend la commande demandée (« Nouvelle séance »).
pub fn show(ui: &mut Ui, cx: &mut Cx, ss: &mut Sessions) -> Option<&'static str> {
    let t = cx.t;
    let today = cortex_core::date::today();
    let now = session::now();
    let board = ss.board(today);
    let guard = ss.answered.is_some_and(|i| i.elapsed() < ANSWER_GUARD);
    let mut cmd = None;
    let mut go: Option<String> = None;
    let mut answer: Option<(String, String, String)> = None;
    page(ui, "work", |ui, width| {
        widgets::text(ui, &board.headline(), theme::bold(theme::H1), t.text1);
        ui.add_space(6.0);
        let mut s = vec![date_line(today)];
        match board.running.len() {
            0 => {}
            1 => s.push("un agent travaille".into()),
            n => s.push(format!("{n} agents travaillent")),
        }
        widgets::text(ui, &s.join(" · "), theme::body(theme::SMALL), t.text2);
        ui.add_space(18.0);

        for e in &board.waiting {
            ui.push_id(&e.id, |ui| {
                ui.horizontal(|ui| {
                    widgets::dot(ui, t.agent_color(&e.agent));
                    let right = format!("{} · {}", e.place, elapsed(e.since, now));
                    let used = widgets::text_width(ui, &right, theme::body(theme::SMALL)) + 170.0;
                    let name = widgets::ellipsis(ui, &e.title, &theme::bold(theme::TEXT), (width - used).max(120.0));
                    widgets::text(ui, &name, theme::bold(theme::TEXT), t.text1);
                    widgets::text(ui, &right, theme::body(theme::SMALL), t.text2);
                    ui.with_layout(Layout::right_to_left(egui::Align::Center), |ui| {
                        if widgets::link(ui, &t, "Ouvrir la séance", theme::body(theme::SMALL)).clicked() {
                            go = Some(e.id.clone());
                        }
                    });
                });
                ui.add_space(6.0);
                match &e.state {
                    State::Trouble(m) => trouble(ui, &t, m, width, || go = Some(e.id.clone())),
                    _ => {
                        if let Some(Phase::Asking(p)) = ss.phase(&e.id) {
                            if let Some((opt, label, _)) = seance::permission_card(ui, &t, &e.agent, p, width, None) {
                                answer = Some((e.id.clone(), opt, label));
                            }
                        }
                    }
                }
                ui.add_space(20.0);
            });
        }
        if board.waiting.is_empty() {
            calm(ui, &t, &board, ss.list.is_empty(), &mut cmd);
        }
        if !board.running.is_empty() {
            title(ui, &t, "En ce moment");
            card(ui, &t, |ui| {
                for e in &board.running {
                    if line(ui, &t, e, elapsed(e.since, now)) {
                        go = Some(e.id.clone());
                    }
                }
            });
        }
        if !board.done.is_empty() {
            title(ui, &t, "Vient de finir");
            card(ui, &t, |ui| {
                for e in &board.done {
                    if line(ui, &t, e, session::when(e.since, today)) {
                        go = Some(e.id.clone());
                    }
                }
            });
        }
    });
    if let (Some((id, opt, label)), false) = (answer, guard) {
        ss.answer(&id, &opt, &label);
        ss.answered = Some(Instant::now());
    }
    if let Some(id) = go {
        cx.go(Route::Session(Some(id)));
    }
    cmd
}

fn trouble(ui: &mut Ui, t: &Tokens, why: &str, width: f32, open: impl FnOnce()) {
    Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(16)).show(ui, |ui| {
        ui.set_width(width - 34.0);
        ui.horizontal(|ui| {
            widgets::icon(ui, Icon::Warning, t.warning_text, 16.0);
            widgets::text(ui, "L'agent n'a pas pu finir", theme::bold(theme::TEXT), t.text1);
        });
        ui.add_space(6.0);
        // (le message entier est dans la séance)
        let short: String = if why.chars().count() > 400 { why.chars().take(400).chain(['…']).collect() } else { why.to_string() };
        widgets::wrapped(ui, &short, theme::body(theme::SMALL), t.danger_text);
        ui.add_space(10.0);
        if widgets::button(ui, t, None, "Voir et reprendre", Kind::Primary, true).clicked() {
            open();
        }
    });
}

fn calm(ui: &mut Ui, t: &Tokens, board: &Board, never: bool, cmd: &mut Option<&'static str>) {
    let s = if !board.running.is_empty() {
        "Aucun agent n'a besoin de toi. Une demande d'accord s'affichera ici."
    } else if never {
        "Lance une séance : ce que l'agent te demande, ce qu'il fait et ce qu'il a fini se lisent ici."
    } else {
        "Aucun agent ne travaille en ce moment."
    };
    Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(16, 14)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.horizontal(|ui| {
            if !never {
                widgets::icon(ui, Icon::Check, t.success_text, 16.0);
            }
            widgets::text(ui, s, theme::body(theme::TEXT), t.text2);
        });
        if never {
            ui.add_space(10.0);
            if widgets::button(ui, t, Some(Icon::Plus), "Nouvelle séance", Kind::Secondary, true).clicked() {
                *cmd = Some("new-session");
            }
        }
    });
}

// ---- le panneau ------------------------------------------------------------------------------------------------

/// À droite : les notes à relire, les projets et leur dernière séance.
pub fn panel(ui: &mut Ui, cx: &mut Cx, ss: &Sessions) {
    let t = cx.t;
    let data = cx.data;
    let today = cortex_core::date::today();
    let mut go = None;
    egui::ScrollArea::vertical().id_salt("work-panel").auto_shrink([false, false]).show(ui, |ui| {
        ui.spacing_mut().item_spacing.y = 0.0;
        ui.add_space(6.0);
        widgets::section(ui, &t, "À relire", (!data.review.is_empty()).then_some(data.review.len()));
        if data.review.is_empty() {
            note(ui, &t, "Aucune note n'attend.");
        }
        for it in data.review.iter().take(5) {
            let (title, sub) = match it {
                ReviewItem::Proposal { title, author, .. } => (title.clone(), format!("proposée par {}", model::author(author))),
                ReviewItem::SyncCopy { original, .. } => (original.clone(), "deux versions à départager".to_string()),
                ReviewItem::GitConflict { folder, .. } => (folder.clone(), "un conflit du dépôt à régler".to_string()),
            };
            let mut row = Row::new(&title);
            row.icon = Some(Icon::Doc);
            row.sub = Some(&sub);
            if row.show(ui, &t).0.clicked() {
                go = Some(Route::Review);
            }
        }
        if data.review.len() > 5 && Row::new("Tout voir").show(ui, &t).0.clicked() {
            go = Some(Route::Review);
        }
        let projects = data.tree.iter().find(|c| c.path == "projects").map(|c| c.children.as_slice()).unwrap_or_default();
        if !projects.is_empty() {
            ui.add_space(10.0);
            widgets::section(ui, &t, "Projets", None);
            for c in projects {
                // (le projet d'une séance : `dossier:projects/x/_summary.md`)
                let summary = format!("{}/_summary.md", c.path);
                let last = ss.list.iter().find(|m| m.project.as_deref().and_then(|p| p.split_once(':')).is_some_and(|(_, p)| p == summary));
                let notes = format!("{} note{}", c.count, if c.count > 1 { "s" } else { "" });
                let sub = match last {
                    Some(m) => format!("{notes} · dernière séance : {}", session::when(m.updated, today)),
                    None => notes,
                };
                let mut row = Row::new(&c.label);
                row.dot = Some(t.domain_color(c.name()));
                row.sub = Some(&sub);
                if row.show(ui, &t).0.clicked() {
                    go = Some(Route::Cat(c.path.clone()));
                }
            }
        }
        ui.add_space(12.0);
    });
    if let Some(r) = go {
        cx.go(r);
    }
}

fn note(ui: &mut Ui, t: &Tokens, s: &str) {
    ui.horizontal(|ui| {
        ui.add_space(14.0);
        widgets::text(ui, s, theme::body(theme::SMALL), t.text3);
    });
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::session::Tool;

    fn e(id: &str, state: State, since: i64) -> Entry {
        Entry { id: id.into(), title: id.into(), agent: "claude-code".into(), place: "p".into(), state, since, what: String::new() }
    }

    #[test]
    fn board_sorts_and_speaks() {
        let today = 20000;
        let day = today * 86400;
        let b = Board::of(
            vec![
                e("old", State::Rest, day - 3 * 86400),
                e("yesterday", State::Rest, day - 10),
                e("today", State::Rest, day + 10),
                e("run", State::Running, day - 5 * 86400),
                e("late", State::Asking, day + 90),
                e("early", State::Trouble("x".into()), day + 20),
            ],
            today,
        );
        let ids = |v: &[Entry]| v.iter().map(|e| e.id.clone()).collect::<Vec<_>>();
        assert_eq!(ids(&b.waiting), ["early", "late"]);
        assert_eq!(ids(&b.running), ["run"], "un long travail reste montré");
        assert_eq!(ids(&b.done), ["today", "yesterday"]);
        assert_eq!(b.headline(), "Deux choses pour toi");
        assert_eq!(Board::of(vec![e("r", State::Running, day)], today).headline(), "Tout avance");
        assert_eq!(Board::default().headline(), "Rien ne t'attend");
        assert_eq!(count(12), "12");
        let many = (0..20).map(|i| e(&i.to_string(), State::Rest, day + i)).collect();
        let b = Board::of(many, today);
        assert_eq!((b.done.len(), b.done[0].id.as_str()), (DONE_MAX, "19"));
    }

    #[test]
    fn words() {
        assert_eq!(plain("C'est **fait** : `theme.rs` suit les jetons.\n\nSuite"), "C'est fait : theme.rs suit les jetons.");
        assert_eq!(elapsed(100, 130), "à l'instant");
        assert_eq!(elapsed(0, 12 * 60), "depuis 12 min");
        assert_eq!(elapsed(0, 3 * 3600 + 5), "depuis 3 h");
        assert_eq!(elapsed(50, 0), "à l'instant", "une horloge qui recule");
        assert_eq!(date_line(cortex_core::date::parse("2027-01-01").unwrap()), "vendredi 1er janvier");
        assert_eq!(date_line(cortex_core::date::parse("2026-12-06").unwrap()), "dimanche 6 décembre");
        let tool = |memory: Option<&str>, title: &str| Item::Tool(Box::new(Tool { memory: memory.map(str::to_string), title: title.into(), input: serde_json::json!({"query": "jetons"}), ..Tool::default() }));
        assert_eq!(doing(&[tool(None, "cargo test")]), "cargo test");
        assert_eq!(doing(&[tool(Some("memory_search"), "x")]), "consulte la mémoire : « jetons »");
        assert_eq!(doing(&[]), "réfléchit");
    }
}
