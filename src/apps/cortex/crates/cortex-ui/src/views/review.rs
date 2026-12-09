//! « À relire » (écran e) : la liste de ce qui attend (propositions des agents, copies en conflit d'un service de
//! synchronisation, conflits git), et le détail de l'élément choisi : où ira la note, ses propriétés, ce qui change
//! (en lignes ajoutées et retirées), et les gestes (Accepter, Corriger puis accepter, Refuser ; pour un conflit,
//! garder l'une des versions).

use egui::{pos2, vec2, Color32, CornerRadius, Frame, Margin, Sense, Stroke, Ui};

use cortex_core::{Note, ReviewItem};

use crate::app::Cx;
use crate::icons::Icon;
use crate::model;
use crate::theme::{self, Tokens};
use crate::widgets::{self, Kind, Row};

const LIST: f32 = 380.0;

#[derive(Default)]
pub struct View {
    /// l'élément choisi : (dossier, chemin)
    selected: Option<(String, String)>,
    /// le texte corrigé d'une proposition (« Corriger puis accepter »)
    editing: Option<String>,
}

fn key(it: &ReviewItem) -> (String, String) {
    match it {
        ReviewItem::Proposal { folder, path, .. } => (folder.clone(), path.clone()),
        ReviewItem::SyncCopy { folder, path, .. } => (folder.clone(), path.clone()),
        ReviewItem::GitConflict { folder, conflict } => (folder.clone(), conflict.path.clone()),
    }
}

impl View {
    pub fn show(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = cx.t;
        let items = cx.data.review.clone();
        if self.selected.as_ref().is_none_or(|s| !items.iter().any(|i| key(i) == *s)) {
            self.selected = items.first().map(key);
            self.editing = None;
        }
        egui::Panel::left("review-list").exact_size(LIST).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
            egui::ScrollArea::vertical().id_salt("review-list").auto_shrink([false, false]).show(ui, |ui| {
                ui.spacing_mut().item_spacing.y = 0.0;
                ui.add_space(14.0);
                ui.horizontal(|ui| {
                    ui.add_space(14.0);
                    widgets::text(ui, "À relire", theme::bold(theme::H2), t.text1);
                });
                ui.add_space(2.0);
                ui.horizontal(|ui| {
                    ui.add_space(14.0);
                    widgets::text(ui, &format!("{} élément{}", items.len(), if items.len() > 1 { "s" } else { "" }), theme::body(theme::SMALL), t.text2);
                });
                ui.add_space(8.0);
                for (label, which) in [("Propositions des agents", 0), ("Copies en conflit", 1), ("Conflits git", 2)] {
                    let group: Vec<&ReviewItem> = items
                        .iter()
                        .filter(|i| match i {
                            ReviewItem::Proposal { .. } => which == 0,
                            ReviewItem::SyncCopy { .. } => which == 1,
                            ReviewItem::GitConflict { .. } => which == 2,
                        })
                        .collect();
                    if group.is_empty() {
                        continue;
                    }
                    widgets::section(ui, &t, label, Some(group.len()));
                    for it in group {
                        let (title, sub, dot) = match it {
                            ReviewItem::Proposal { title, author, replaces, folder, path } => {
                                let date = cx.data.meta(folder, path).map(|m| model::day(&m.updated, false)).unwrap_or_default();
                                let what = if replaces.is_some() { "corrige une note" } else { "nouvelle note" };
                                (title.clone(), format!("{} · {what} · {date}", model::author(author)), Some(t.agent_color(author)))
                            }
                            ReviewItem::SyncCopy { path, original, .. } => (file_name(original), format!("copie : {}", file_name(path)), None),
                            ReviewItem::GitConflict { folder, conflict } => (file_name(&conflict.path), format!("{folder} : modifiée des deux côtés"), None),
                        };
                        let mut row = Row::new(&title);
                        row.sub = Some(&sub);
                        row.dot = dot;
                        row.icon = if dot.is_none() { Some(Icon::Warning) } else { None };
                        row.selected = self.selected.as_ref() == Some(&key(it));
                        if row.show(ui, &t).0.clicked() {
                            self.selected = Some(key(it));
                            self.editing = None;
                        }
                    }
                }
                if items.is_empty() {
                    ui.add_space(20.0);
                    ui.horizontal(|ui| {
                        ui.add_space(14.0);
                        widgets::wrapped(ui, "Rien n'attend. Les propositions des agents arrivent ici, et les conflits des synchronisations.", theme::body(theme::SMALL), t.text2);
                    });
                }
            });
        });
        egui::CentralPanel::default().frame(Frame::new().fill(t.surface)).show(ui, |ui| {
            let Some(it) = items.iter().find(|i| Some(key(i)) == self.selected) else {
                ui.add_space(80.0);
                ui.vertical_centered(|ui| widgets::text(ui, "Rien à relire", theme::body(theme::TEXT), t.text3));
                return;
            };
            egui::ScrollArea::vertical().id_salt("review-detail").auto_shrink([false, false]).show(ui, |ui| {
                ui.add_space(24.0);
                ui.horizontal(|ui| {
                    ui.add_space(32.0);
                    ui.vertical(|ui| {
                        let w = (ui.available_width() - 32.0).min(860.0);
                        ui.set_width(w);
                        match it {
                            ReviewItem::Proposal { .. } => self.proposal(ui, cx, it, w),
                            ReviewItem::SyncCopy { folder, path, original } => sync_copy(ui, cx, folder, path, original, w),
                            ReviewItem::GitConflict { folder, conflict } => git_conflict(ui, cx, folder, conflict, w),
                        }
                    });
                });
                ui.add_space(40.0);
            });
        });
    }

    fn proposal(&mut self, ui: &mut Ui, cx: &mut Cx, it: &ReviewItem, w: f32) {
        let t = cx.t;
        let ReviewItem::Proposal { folder, path, title, author, replaces } = it else { return };
        let raw = cx.data.raw(cx.mem, folder, path).unwrap_or_default();
        let note = Note::parse(&raw);
        let old = replaces.as_ref().and_then(|r| r.split_once(':')).and_then(|(f, p)| cx.data.raw(cx.mem, f, p)).map(|r| Note::parse(&r).body);
        widgets::text(ui, title, theme::bold(theme::H1), t.text1);
        ui.add_space(6.0);
        ui.horizontal(|ui| {
            widgets::dot(ui, t.agent_color(author));
            let date = cx.data.meta(folder, path).map(|m| model::day(&m.updated, true)).unwrap_or_default();
            let session = note.front.text("session");
            let mut s = format!("Proposée par {} · {date}", model::author(author));
            if !session.is_empty() {
                s.push_str(&format!(" · séance {session}"));
            }
            widgets::text(ui, &s, theme::body(theme::SMALL), t.text2);
        });
        ui.add_space(16.0);
        // la carte : où, genre, projets, domaines, étiquettes, visibilité
        Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(16, 12)).show(ui, |ui| {
            ui.set_width(w - 32.0);
            let dest = match replaces {
                Some(r) => format!("remplace {r}"),
                None => {
                    let dir = match (note.front.list("projects").first(), note.front.list("domains").first()) {
                        (Some(p), _) => format!("projects/{}", cortex_core::note::slug(p)),
                        (None, Some(d)) => format!("domains/{}", cortex_core::note::slug(d)),
                        _ => "domains/divers".into(),
                    };
                    format!("{folder} : {dir}/")
                }
            };
            let line = |ui: &mut Ui, name: &str, value: &mut dyn FnMut(&mut Ui)| {
                ui.horizontal(|ui| {
                    ui.set_min_height(24.0);
                    let (r, _) = ui.allocate_exact_size(vec2(120.0, 18.0), Sense::hover());
                    ui.painter().text(r.left_center(), egui::Align2::LEFT_CENTER, name, theme::body(theme::SMALL), t.text2);
                    value(ui);
                });
            };
            line(ui, "Où", &mut |ui| {
                widgets::text(ui, &dest, theme::mono(theme::CODE), t.text1);
            });
            line(ui, "Type", &mut |ui| {
                widgets::text(ui, &model::kind(&note.front.text("type")), theme::body(theme::SMALL), t.text1);
            });
            for (key, name) in [("projects", "Projets"), ("domains", "Domaines")] {
                let v = note.front.list(key);
                line(ui, name, &mut |ui| {
                    if v.is_empty() {
                        widgets::text(ui, "—", theme::body(theme::SMALL), t.text3);
                    }
                    for x in &v {
                        widgets::dot(ui, t.domain_color(&cortex_core::note::slug(x)));
                        widgets::text(ui, x, theme::body(theme::SMALL), t.text1);
                    }
                });
            }
            let tags = note.front.list("tags");
            line(ui, "Étiquettes", &mut |ui| {
                if tags.is_empty() {
                    widgets::text(ui, "—", theme::body(theme::SMALL), t.text3);
                }
                for x in &tags {
                    widgets::tag(ui, &t, x);
                }
            });
            let ai = cx.mem.visibility(folder, path).ok();
            line(ui, "Vu par l'IA", &mut |ui| {
                if let Some(ai) = &ai {
                    widgets::ai_badge(ui, &t, ai, true);
                }
            });
        });
        ui.add_space(18.0);
        widgets::text(ui, if old.is_some() { "Ce qui change" } else { "Le texte proposé" }, theme::bold(theme::H3), t.text1);
        ui.add_space(8.0);
        match &mut self.editing {
            Some(text) => {
                Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.accent)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::same(12)).show(ui, |ui| {
                    ui.add(egui::TextEdit::multiline(text).font(theme::mono(theme::CODE)).frame(Frame::NONE).desired_width(f32::INFINITY).desired_rows(12));
                });
            }
            None => diff(ui, &t, old.as_deref().unwrap_or(""), &note.body, w),
        }
        ui.add_space(16.0);
        let mut action = None;
        ui.horizontal(|ui| {
            ui.spacing_mut().item_spacing.x = 8.0;
            if self.editing.is_some() {
                if widgets::button(ui, &t, Some(Icon::Check), "Accepter la correction", Kind::Primary, true).clicked() {
                    action = Some("accept-edited");
                }
                if widgets::button(ui, &t, None, "Annuler", Kind::Secondary, true).clicked() {
                    action = Some("cancel");
                }
            } else {
                if widgets::button(ui, &t, Some(Icon::Check), "Accepter", Kind::Primary, true).clicked() {
                    action = Some("accept");
                }
                if widgets::button(ui, &t, Some(Icon::Pencil), "Corriger puis accepter", Kind::Secondary, true).clicked() {
                    action = Some("edit");
                }
                ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                    if widgets::button(ui, &t, Some(Icon::Close), "Refuser", Kind::Danger, true).clicked() {
                        action = Some("reject");
                    }
                });
            }
        });
        match action {
            Some("edit") => self.editing = Some(note.body.clone()),
            Some("cancel") => self.editing = None,
            Some(a @ ("accept" | "accept-edited")) => {
                let body = if a == "accept-edited" { self.editing.take() } else { None };
                match cx.mem.accept(folder, path, body.as_deref(), None) {
                    Ok((f, p)) => {
                        *cx.reload = true;
                        cx.say(format!("« {title} » acceptée : {f}:{p}"));
                        self.selected = None;
                    }
                    Err(e) => cx.say(e.to_string()),
                }
            }
            Some("reject") => match cx.mem.reject(folder, path) {
                Ok(()) => {
                    *cx.reload = true;
                    cx.say(format!("« {title} » refusée"));
                    self.selected = None;
                }
                Err(e) => cx.say(e.to_string()),
            },
            _ => {}
        }
    }
}

fn file_name(p: &str) -> String {
    p.rsplit('/').next().unwrap_or(p).to_string()
}

/// Une copie en conflit d'un service de synchronisation : l'original et la copie côte à côte.
fn sync_copy(ui: &mut Ui, cx: &mut Cx, folder: &str, path: &str, original: &str, w: f32) {
    let t = cx.t;
    widgets::text(ui, &file_name(original), theme::bold(theme::H1), t.text1);
    ui.add_space(6.0);
    widgets::wrapped(ui, "Le service de synchronisation a gardé deux versions de cette note. Gardez-en une : l'autre est retirée (l'historique git la garde si le dossier est un dépôt).", theme::body(theme::SMALL), t.text2);
    ui.add_space(16.0);
    let a = cx.mem.read_raw(folder, original).ok();
    let b = cx.mem.read_raw(folder, path).ok();
    let mut keep = None;
    two(ui, &t, w, [("Cette version", a.as_deref()), (&format!("La copie ({})", file_name(path)), b.as_deref())], &mut keep);
    if let Some(i) = keep {
        let text = if i == 0 { a } else { b };
        match cx.mem.resolve_copy(folder, path, text.as_deref().unwrap_or("")) {
            Ok(()) => {
                *cx.reload = true;
                cx.say("Conflit réglé");
            }
            Err(e) => cx.say(e.to_string()),
        }
    }
}

/// Une note en conflit dans un dépôt git : la nôtre et la leur.
fn git_conflict(ui: &mut Ui, cx: &mut Cx, folder: &str, c: &cortex_core::git::Conflict, w: f32) {
    let t = cx.t;
    widgets::text(ui, &file_name(&c.path), theme::bold(theme::H1), t.text1);
    ui.add_space(6.0);
    widgets::wrapped(ui, &format!("La synchronisation de « {folder} » a trouvé cette note modifiée ici et sur le dépôt. Gardez l'une des versions ; la fusion se finit quand il ne reste plus de conflit."), theme::body(theme::SMALL), t.text2);
    ui.add_space(16.0);
    let mut keep = None;
    two(ui, &t, w, [("Ici", c.ours.as_deref()), ("Sur le dépôt", c.theirs.as_deref())], &mut keep);
    if let Some(i) = keep {
        let text = if i == 0 { c.ours.as_deref() } else { c.theirs.as_deref() };
        match cx.mem.resolve_conflict(folder, &c.path, text) {
            Ok(done) => {
                *cx.reload = true;
                cx.say(if done { "Fusion finie : synchronisez pour l'envoyer" } else { "Conflit réglé ; il en reste d'autres" });
            }
            Err(e) => cx.say(e.to_string()),
        }
    }
}

/// Deux versions côte à côte, chacune avec « Garder celle-ci ».
fn two(ui: &mut Ui, t: &Tokens, w: f32, sides: [(&str, Option<&str>); 2], keep: &mut Option<usize>) {
    let col = (w - 16.0) / 2.0;
    ui.horizontal_top(|ui| {
        ui.spacing_mut().item_spacing.x = 16.0;
        for (i, (label, text)) in sides.iter().enumerate() {
            ui.vertical(|ui| {
                ui.set_width(col);
                widgets::text(ui, label, theme::bold(theme::SMALL), t.text1);
                ui.add_space(6.0);
                Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::same(12)).show(ui, |ui| {
                    ui.set_width(col - 24.0);
                    match text {
                        Some(s) => {
                            widgets::wrapped(ui, s, theme::mono(theme::CODE), t.text1);
                        }
                        None => {
                            widgets::text(ui, "(retirée de ce côté)", theme::body(theme::SMALL), t.text3);
                        }
                    }
                });
                ui.add_space(8.0);
                if widgets::button(ui, t, Some(Icon::Check), "Garder celle-ci", if i == 0 { Kind::Primary } else { Kind::Secondary }, true).clicked() {
                    *keep = Some(i);
                }
            });
        }
    });
}

/// Ce qui change d'un texte à l'autre, par lignes (la plus longue sous-suite commune).
pub fn line_diff<'a>(a: &'a str, b: &'a str) -> Vec<(char, &'a str)> {
    let x: Vec<&str> = if a.is_empty() { Vec::new() } else { a.lines().collect() };
    let y: Vec<&str> = b.lines().collect();
    let (n, m) = (x.len(), y.len());
    // au-delà, on montre tout retiré puis tout ajouté (le calcul serait trop long)
    if n * m > 4_000_000 {
        return x.iter().map(|l| ('-', *l)).chain(y.iter().map(|l| ('+', *l))).collect();
    }
    let mut l = vec![vec![0u32; m + 1]; n + 1];
    for i in (0..n).rev() {
        for j in (0..m).rev() {
            l[i][j] = if x[i] == y[j] { l[i + 1][j + 1] + 1 } else { l[i + 1][j].max(l[i][j + 1]) };
        }
    }
    let (mut i, mut j) = (0, 0);
    let mut out = Vec::new();
    while i < n && j < m {
        if x[i] == y[j] {
            out.push((' ', x[i]));
            i += 1;
            j += 1;
        } else if l[i + 1][j] >= l[i][j + 1] {
            out.push(('-', x[i]));
            i += 1;
        } else {
            out.push(('+', y[j]));
            j += 1;
        }
    }
    out.extend(x[i..].iter().map(|s| ('-', *s)));
    out.extend(y[j..].iter().map(|s| ('+', *s)));
    out
}

/// Le texte en lignes ajoutées (vert) et retirées (rouge) ; les longues suites inchangées repliées.
fn diff(ui: &mut Ui, t: &Tokens, old: &str, new: &str, w: f32) {
    let d = line_diff(old, new);
    Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(0, 8)).show(ui, |ui| {
        ui.set_width(w);
        ui.spacing_mut().item_spacing.y = 0.0;
        let font = theme::mono(theme::CODE);
        let near = |k: usize| d[k.saturating_sub(2)..(k + 3).min(d.len())].iter().any(|(c, _)| *c != ' ');
        let mut skipped = 0;
        for (k, (c, line)) in d.iter().enumerate() {
            if *c == ' ' && !near(k) && d.iter().any(|(c, _)| *c != ' ') && !old.is_empty() {
                skipped += 1;
                continue;
            }
            if skipped > 0 {
                row(ui, t, ' ', &format!("… {skipped} ligne(s) inchangée(s)"), &font, true);
                skipped = 0;
            }
            row(ui, t, *c, line, &font, false);
        }
        if skipped > 0 {
            row(ui, t, ' ', &format!("… {skipped} ligne(s) inchangée(s)"), &font, true);
        }
    });
}

fn row(ui: &mut Ui, t: &Tokens, c: char, line: &str, font: &egui::FontId, note: bool) {
    let w = ui.available_width();
    let job = egui::text::LayoutJob::simple(line.to_string(), font.clone(), if note { t.text3 } else { t.text1 }, w - 48.0);
    let g = ui.ctx().fonts_mut(|f| f.layout_job(job));
    let h = g.size().y.max(20.0) + 2.0;
    let (rect, _) = ui.allocate_exact_size(vec2(w, h), Sense::hover());
    let p = ui.painter();
    let (fill, mark, sign) = match c {
        '+' => (t.add_bg, t.add_mark, "+"),
        '-' => (t.del_bg, t.del_mark, "−"),
        _ => (Color32::TRANSPARENT, t.text3, ""),
    };
    p.rect_filled(rect, 0.0, fill);
    p.text(pos2(rect.min.x + 16.0, rect.min.y + 1.0 + 9.0), egui::Align2::LEFT_CENTER, sign, font.clone(), mark);
    p.galley(pos2(rect.min.x + 36.0, rect.min.y + 1.0), g, t.text1);
}

#[cfg(test)]
mod tests {
    use super::line_diff;

    #[test]
    fn diff_lines() {
        let d = line_diff("a\nb\nc", "a\nx\nc\nd");
        assert_eq!(d, vec![(' ', "a"), ('-', "b"), ('+', "x"), (' ', "c"), ('+', "d")]);
        assert!(line_diff("", "x").iter().all(|(c, _)| *c == '+'));
    }
}
