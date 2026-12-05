//! La capture rapide (maquette j) : « Noter dans Cortex », une petite boîte par-dessus tout. Le texte (sa première
//! ligne fait le titre), où le ranger (« À relire » ou une catégorie), ses étiquettes, s'il est pour l'IA ; Ctrl+Entrée
//! range, Échap ferme. Ouverte par Ctrl+Maj+N, le menu Mémoire, ou (Windows) le raccourci global Win+Alt+N.

use egui::{vec2, Align, CornerRadius, Frame, Key, Layout, Margin, Modifiers, Ui};

use cortex_core::Memory;

use crate::app::{Cx, Data};
use crate::icons::Icon;
use crate::model::Cat;
use crate::theme::{self, Tokens};
use crate::widgets::{self, Kind};

/// La boîte et ce qu'on y a mis.
#[derive(Default)]
pub struct Capture {
    pub open: bool,
    text: String,
    /// la catégorie (vide : « À relire »)
    dest: String,
    tags: Vec<String>,
    tag_edit: Option<String>,
    /// pour l'IA : comme la catégorie ; sinon `ai: no`
    ai: bool,
    focus: bool,
    error: Option<String>,
}

impl Capture {
    /// Ouvre la boîte, rangée par défaut là où l'on est (sinon dans « À relire »).
    pub fn show_for(&mut self, dest: Option<String>) {
        if !self.open {
            *self = Capture { dest: dest.unwrap_or_default(), ai: true, ..Capture::default() };
        }
        self.open = true;
        self.focus = true;
    }
}

/// Le titre d'un texte capturé : sa première ligne, 80 caractères au plus.
pub fn title_of(text: &str) -> String {
    let line = text.lines().map(str::trim).find(|l| !l.is_empty()).unwrap_or("Note rapide");
    let line = line.trim_start_matches(['#', ' ']);
    let mut t: String = line.chars().take(80).collect();
    if line.chars().count() > 80 {
        t.push('…');
    }
    t
}

/// Range le texte : une note de la personne dans la catégorie (ou `inbox/` du dossier qui reçoit les propositions).
pub fn save(mem: &mut Memory, text: &str, dest: &str, tags: &[String], ai: bool) -> Result<(String, String), String> {
    let text = text.trim();
    if text.is_empty() {
        return Err("Rien à ranger".into());
    }
    let folder = if dest.is_empty() {
        mem.folders.iter().find(|f| f.cfg.inbox && f.cfg.write && f.problem.is_none())
    } else {
        None
    }
    .or_else(|| mem.folders.iter().find(|f| f.cfg.write && f.problem.is_none()))
    .map(|f| f.cfg.name.clone())
    .ok_or("Aucun dossier de mémoire où écrire")?;
    let dir = if dest.is_empty() { "inbox" } else { dest };
    let title = title_of(text);
    // le corps : le texte sans sa première ligne quand elle fait le titre à elle seule
    let mut lines = text.lines();
    let first = lines.next().unwrap_or("").trim();
    let body = if first.chars().count() <= 80 && text.lines().count() > 1 { lines.collect::<Vec<_>>().join("\n").trim().to_string() } else { text.to_string() };
    let path = mem.create(&folder, dir, &title, "note", &format!("{body}\n"), "@user").map_err(|e| e.to_string())?;
    if !tags.is_empty() || !ai {
        let raw = mem.read_raw(&folder, &path).map_err(|e| e.to_string())?;
        let mut note = cortex_core::Note::parse(&raw);
        if !tags.is_empty() {
            note.front.set_list("tags", tags);
        }
        if !ai {
            note.front.set_text("ai", "no");
        }
        mem.write(&folder, &path, &note, "@user").map_err(|e| e.to_string())?;
    }
    Ok((folder, path))
}

/// Les catégories où ranger : (chemin, « Projets › Korin OS › Pièges »), avec les noms de l'arbre.
fn destinations(data: &Data) -> Vec<(String, String)> {
    fn walk(c: &Cat, parent: &str, out: &mut Vec<(String, String)>) {
        let label = if parent.is_empty() { c.label.clone() } else { format!("{parent} › {}", c.label) };
        if !matches!(c.path.as_str(), "inbox" | "snippets") && !c.path.starts_with("inbox/") {
            out.push((c.path.clone(), label.clone()));
        }
        for ch in &c.children {
            walk(ch, &label, out);
        }
    }
    let mut out = Vec::new();
    for r in &data.tree {
        walk(r, "", &mut out);
    }
    out
}

fn dest_label(dests: &[(String, String)], dest: &str) -> String {
    if dest.is_empty() {
        return "À relire".into();
    }
    dests.iter().find(|(p, _)| p == dest).map(|(_, l)| l.clone()).unwrap_or_else(|| dest.to_string())
}

/// La boîte, si elle est ouverte.
pub fn dialog(ctx: &egui::Context, cx: &mut Cx, c: &mut Capture) {
    if !c.open {
        return;
    }
    let t = cx.t;
    let dests = destinations(cx.data);
    // Ctrl+Entrée range (pris avant le champ du texte, qui en ferait un retour à la ligne)
    let mut save_now = c.tag_edit.is_none() && ctx.input_mut(|i| i.consume_key(Modifiers::COMMAND, Key::Enter));
    let mut close = false;
    let modal = egui::Modal::new(egui::Id::unique("capture")).backdrop_color(t.scrim).frame(crate::views::seance::modal_frame(&t));
    let resp = modal.show(ctx, |ui| {
        ui.set_width(560.0);
        // la barre
        Frame::new().inner_margin(Margin { left: 16, right: 14, top: 10, bottom: 8 }).show(ui, |ui| {
            ui.horizontal(|ui| {
                widgets::icon(ui, Icon::Bolt, t.text2, 14.0);
                widgets::text(ui, "Noter dans Cortex", theme::bold(theme::SMALL), t.text1);
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    widgets::text(ui, "Échap ferme", theme::body(theme::CAPTION), t.text2);
                });
            });
        });
        widgets::hline(ui, &t);
        Frame::new().inner_margin(Margin { left: 16, right: 16, top: 14, bottom: 12 }).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 10.0;
            let edit = egui::TextEdit::multiline(&mut c.text)
                .id_salt("capture-text")
                .hint_text("Ce qu'il faut retenir… (la première ligne fait le titre)")
                .font(theme::body(theme::TEXT))
                .desired_width(f32::INFINITY)
                .desired_rows(5)
                .margin(Margin::symmetric(12, 10));
            let r = ui.add(edit);
            if c.focus {
                r.request_focus();
                c.focus = false;
            }
            let label = |ui: &mut Ui, s: &str| {
                ui.allocate_ui_with_layout(vec2(88.0, 24.0), Layout::left_to_right(Align::Center), |ui| {
                    ui.set_min_width(88.0);
                    widgets::text(ui, s, theme::body(theme::SMALL), t.text2);
                });
            };
            // où ranger
            ui.horizontal(|ui| {
                label(ui, "Ranger");
                let current = dest_label(&dests, &c.dest);
                egui::ComboBox::from_id_salt("capture-dest").width(ui.available_width() - 8.0).height(320.0).selected_text(egui::RichText::new(current).font(theme::body(theme::SMALL)).color(t.text1)).show_ui(ui, |ui| {
                    if ui.selectable_label(c.dest.is_empty(), "À relire").clicked() {
                        c.dest.clear();
                    }
                    for (p, l) in &dests {
                        if ui.selectable_label(&c.dest == p, l).clicked() {
                            c.dest = p.clone();
                        }
                    }
                });
            });
            // les étiquettes
            ui.horizontal(|ui| {
                label(ui, "Étiquettes");
                ui.spacing_mut().item_spacing.x = 6.0;
                let mut gone = None;
                for (i, tag) in c.tags.iter().enumerate() {
                    if widgets::tag(ui, &t, tag).on_hover_text("Retirer").clicked() {
                        gone = Some(i);
                    }
                }
                if let Some(i) = gone {
                    c.tags.remove(i);
                }
                match c.tag_edit.as_mut() {
                    Some(s) => {
                        let r = ui.add(egui::TextEdit::singleline(s).desired_width(120.0).font(theme::body(theme::SMALL)).hint_text("étiquette"));
                        r.request_focus();
                        let done = ui.input(|i| i.key_pressed(Key::Enter));
                        if done || r.lost_focus() {
                            let tag = cortex_core::note::slug(s.trim().trim_start_matches('#'));
                            if !tag.is_empty() && !c.tags.contains(&tag) {
                                c.tags.push(tag);
                            }
                            c.tag_edit = None;
                        }
                    }
                    None => {
                        if widgets::link(ui, &t, "+ ajouter", theme::body(theme::SMALL)).clicked() {
                            c.tag_edit = Some(String::new());
                        }
                    }
                }
            });
            // pour l'IA
            ui.horizontal(|ui| {
                label(ui, "Pour l'IA");
                if toggle(ui, &t, c.ai).clicked() {
                    c.ai = !c.ai;
                }
                if c.ai {
                    widgets::pill(ui, "Oui, comme la catégorie", Some(Icon::Sparkle), t.ai_bg, t.ai_ink, None);
                } else {
                    widgets::pill(ui, "Non : privée", Some(Icon::Lock), t.priv_bg, t.priv_ink, None);
                }
            });
            if let Some(e) = &c.error {
                widgets::wrapped(ui, e, theme::body(theme::SMALL), t.danger_text);
            }
        });
        widgets::hline(ui, &t);
        Frame::new().fill(t.face).inner_margin(Margin::symmetric(16, 10)).corner_radius(CornerRadius { nw: 0, ne: 0, sw: 12, se: 12 }).show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                if widgets::button(ui, &t, None, "Ranger", Kind::Primary, !c.text.trim().is_empty()).clicked() {
                    save_now = true;
                }
                widgets::text(ui, "Ctrl+Entrée", theme::body(theme::CAPTION), t.text2);
            });
        });
    });
    let esc = ctx.input(|i| i.key_pressed(Key::Escape));
    if esc && c.tag_edit.is_some() {
        c.tag_edit = None;
    } else if esc || resp.should_close() && !save_now {
        close = true;
    }
    if save_now {
        match save(cx.mem, &c.text, &c.dest, &c.tags, c.ai) {
            Ok((folder, path)) => {
                crate::trace(|| format!("capture : {folder}:{path}"));
                *cx.reload = true;
                cx.say(format!("Rangé dans {} : {}", dest_label(&dests, &c.dest), title_of(&c.text)));
                close = true;
            }
            Err(e) => c.error = Some(e),
        }
    }
    if close {
        c.open = false;
    }
}

/// Un interrupteur (oui / non).
fn toggle(ui: &mut Ui, t: &Tokens, on: bool) -> egui::Response {
    let (r, resp) = ui.allocate_exact_size(vec2(36.0, 20.0), egui::Sense::click());
    let p = ui.painter();
    p.rect_filled(r, 10.0, if on { t.accent } else { t.line_strong });
    let x = if on { r.max.x - 10.0 } else { r.min.x + 10.0 };
    p.circle_filled(egui::pos2(x, r.center().y), 7.0, t.on_accent);
    resp.on_hover_cursor(egui::CursorIcon::PointingHand)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn titles() {
        assert_eq!(title_of("\n  Le dock garde l'ancien UIKit\nredémarrer"), "Le dock garde l'ancien UIKit");
        assert_eq!(title_of("# Titre"), "Titre");
        assert_eq!(title_of("   "), "Note rapide");
        assert!(title_of(&"a".repeat(100)).ends_with('…'));
    }
}
