//! Les étiquettes : toutes, avec leur nombre de notes ; une étiquette choisie, ses notes.

use egui::{CornerRadius, Frame, Margin, Stroke, Ui};

use cortex_core::{Query, Viewer};

use crate::app::{Cx, Route};
use crate::theme;
use crate::views::category::{note_line, page};
use crate::widgets;

pub fn show(ui: &mut Ui, cx: &mut Cx, tag: Option<&str>) {
    let t = cx.t;
    let mut go = None;
    // les notes d'une étiquette : par l'index (les synonymes comptent)
    let notes = tag.map(|tag| {
        let mut q = Query::new("", Viewer::User);
        q.tags = vec![tag.to_string()];
        q.limit = 500;
        let hits = cx.mem.search(&q).unwrap_or_default();
        hits.into_iter().filter_map(|h| cx.data.meta(&h.folder, &h.path).cloned()).collect::<Vec<_>>()
    });
    page(ui, &format!("tags-{}", tag.unwrap_or("")), |ui, _| {
        match (tag, &notes) {
            (Some(tag), Some(notes)) => {
                ui.horizontal(|ui| {
                    if widgets::link(ui, &t, "Étiquettes", theme::body(theme::SMALL)).clicked() {
                        go = Some(Route::Tags(None));
                    }
                    widgets::text(ui, "›", theme::body(theme::SMALL), t.text3);
                });
                ui.add_space(4.0);
                widgets::text(ui, &format!("#{tag}"), theme::bold(theme::H1), t.text1);
                ui.add_space(4.0);
                widgets::text(ui, &format!("{} note{}", notes.len(), if notes.len() > 1 { "s" } else { "" }), theme::body(theme::SMALL), t.text2);
                ui.add_space(16.0);
                if notes.is_empty() {
                    widgets::text(ui, "Aucune note ne porte cette étiquette.", theme::body(theme::TEXT), t.text2);
                    return;
                }
                Frame::new().fill(t.raised).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(0, 6)).show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    ui.spacing_mut().item_spacing.y = 0.0;
                    for m in notes {
                        if note_line(ui, &t, m, true).clicked() {
                            go = Some(Route::Note { folder: m.folder.clone(), path: m.path.clone() });
                        }
                    }
                });
            }
            _ => {
                widgets::text(ui, "Étiquettes", theme::bold(theme::H1), t.text1);
                ui.add_space(4.0);
                widgets::text(ui, &format!("{} étiquettes · le vocabulaire est dans tags.md", cx.data.tags.len()), theme::body(theme::SMALL), t.text2);
                ui.add_space(18.0);
                if cx.data.tags.is_empty() {
                    widgets::text(ui, "Aucune étiquette encore : #mot dans une note, ou la propriété Étiquettes.", theme::body(theme::TEXT), t.text2);
                }
                ui.horizontal_wrapped(|ui| {
                    ui.spacing_mut().item_spacing = egui::vec2(8.0, 10.0);
                    for (name, n) in &cx.data.tags {
                        let r = widgets::pill(ui, &format!("#{name}  {n}"), None, t.raised, t.text1, Some(t.line_strong)).on_hover_cursor(egui::CursorIcon::PointingHand);
                        if r.clicked() {
                            go = Some(Route::Tags(Some(name.clone())));
                        }
                    }
                });
            }
        }
    });
    if let Some(r) = go {
        cx.go(r);
    }
}
