//! Les bouts de code (écran h) : rangés par langage, un filtre, le code coloré, Copier, Modifier (ouvrir la note).
//! « Insérer » (dans le message d'une séance) vient avec les séances.

use egui::text::{LayoutJob, TextFormat};
use egui::{CornerRadius, Frame, Margin, Stroke, Ui};

use cortex_core::{Meta, Viewer};

use crate::app::{Cx, Route};
use crate::code::{self, Kind};
use crate::icons::Icon;
use crate::model;
use crate::theme::{self, Tokens};
use crate::widgets::{self, Row};

#[derive(Default)]
pub struct View {
    filter: String,
    selected: Option<(String, String)>,
}

/// Du code coloré, ligne par ligne.
pub fn code_job(lang: &str, src: &str, t: &Tokens, wrap: f32) -> LayoutJob {
    let mut job = LayoutJob::default();
    job.wrap.max_width = wrap;
    let font = theme::mono(theme::CODE);
    let mut open = false;
    let n = src.lines().count();
    for (i, line) in src.lines().enumerate() {
        let mut at = 0;
        for (r, k) in code::highlight(lang, line, &mut open) {
            if r.start > at {
                job.append(&line[at..r.start], 0.0, TextFormat::simple(font.clone(), t.text1));
            }
            let color = match k {
                Kind::Plain => t.text1,
                Kind::Keyword => t.code.keyword,
                Kind::String => t.code.string,
                Kind::Comment => t.code.comment,
                Kind::Number => t.code.number,
                Kind::Register => t.code.register,
            };
            job.append(&line[r.clone()], 0.0, TextFormat::simple(font.clone(), color));
            at = r.end;
        }
        if at < line.len() {
            job.append(&line[at..], 0.0, TextFormat::simple(font.clone(), t.text1));
        }
        if i + 1 < n {
            job.append("\n", 0.0, TextFormat::simple(font.clone(), t.text1));
        }
    }
    job
}

impl View {
    pub fn show(&mut self, ui: &mut Ui, cx: &mut Cx) {
        let t = cx.t;
        let groups = &cx.data.snippets;
        let f = cortex_core::note::fold(self.filter.trim());
        let shown: Vec<(&String, Vec<&Meta>)> = groups
            .iter()
            .map(|(lang, v)| (lang, v.iter().filter(|m| f.is_empty() || cortex_core::note::fold(&m.title).contains(&f) || lang.contains(&f) || cortex_core::note::fold(&m.path).contains(&f)).collect::<Vec<_>>()))
            .filter(|(_, v)| !v.is_empty())
            .collect();
        if self.selected.as_ref().is_none_or(|s| !shown.iter().any(|(_, v)| v.iter().any(|m| (m.folder.clone(), m.path.clone()) == *s))) {
            self.selected = shown.first().and_then(|(_, v)| v.first()).map(|m| (m.folder.clone(), m.path.clone()));
        }
        let mut go = None;
        egui::Panel::left("snippets-list").exact_size(340.0).resizable(false).frame(Frame::new().fill(t.face).stroke(Stroke::new(1.0, t.line))).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 0.0;
            ui.add_space(14.0);
            ui.horizontal(|ui| {
                ui.add_space(14.0);
                widgets::text(ui, "Bouts de code", theme::bold(theme::H2), t.text1);
            });
            ui.add_space(10.0);
            ui.horizontal(|ui| {
                ui.add_space(14.0);
                Frame::new().fill(t.surface).stroke(Stroke::new(1.0, t.line_strong)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(10, 7)).show(ui, |ui| {
                    ui.horizontal(|ui| {
                        widgets::icon(ui, Icon::Search, t.text2, 13.0);
                        ui.add(egui::TextEdit::singleline(&mut self.filter).frame(Frame::NONE).margin(Margin::ZERO).desired_width(260.0).font(theme::body(theme::SMALL)).hint_text("Filtrer : titre, langage"));
                    });
                });
            });
            ui.add_space(8.0);
            egui::ScrollArea::vertical().id_salt("snippets-list").auto_shrink([false, false]).show(ui, |ui| {
                for (lang, v) in &shown {
                    widgets::section(ui, &t, lang, Some(v.len()));
                    for m in v {
                        let sub = format!("{} · {}", model::dir_of(&m.path), model::day(&m.updated, false));
                        let mut row = Row::new(&m.title);
                        row.icon = Some(Icon::Code);
                        row.sub = Some(&sub);
                        row.selected = self.selected.as_ref().is_some_and(|(f, p)| *f == m.folder && *p == m.path);
                        if row.show(ui, &t).0.clicked() {
                            self.selected = Some((m.folder.clone(), m.path.clone()));
                        }
                    }
                }
                if shown.is_empty() {
                    ui.add_space(16.0);
                    ui.horizontal(|ui| {
                        ui.add_space(14.0);
                        widgets::wrapped(ui, if groups.is_empty() { "Aucun bout de code. Une note de type « Bout de code » avec un bloc ```langage``` en fait un." } else { "Rien ne correspond au filtre." }, theme::body(theme::SMALL), t.text2);
                    });
                }
            });
        });
        egui::CentralPanel::default().frame(Frame::new().fill(t.surface)).show(ui, |ui| {
            let Some((folder, path)) = self.selected.clone() else { return };
            let Some(meta) = cx.data.meta(&folder, &path).cloned() else { return };
            let snippet = cx.mem.snippet(&format!("{folder}:{path}"), &Viewer::User);
            let note = cx.mem.read_raw(&folder, &path).map(|r| cortex_core::Note::parse(&r)).unwrap_or_default();
            egui::ScrollArea::vertical().id_salt("snippet").auto_shrink([false, false]).show(ui, |ui| {
                ui.add_space(24.0);
                ui.horizontal(|ui| {
                    ui.add_space(32.0);
                    ui.vertical(|ui| {
                        let w = (ui.available_width() - 32.0).min(860.0);
                        ui.set_width(w);
                        widgets::text(ui, &meta.title, theme::bold(theme::H1), t.text1);
                        ui.add_space(6.0);
                        ui.horizontal(|ui| {
                            ui.spacing_mut().item_spacing.x = 8.0;
                            let lang = snippet.as_ref().map(|(l, _)| l.clone()).unwrap_or_default();
                            if !lang.is_empty() {
                                widgets::pill(ui, &lang, Some(Icon::Code), t.sunken, t.text2, None);
                            }
                            for tag in note.front.list("tags") {
                                if widgets::tag(ui, &t, &tag).clicked() {
                                    go = Some(Route::Tags(Some(tag.clone())));
                                }
                            }
                            widgets::text(ui, &format!("{} · {}", model::dir_of(&path), model::day(&meta.updated, true)), theme::body(theme::SMALL), t.text2);
                        });
                        ui.add_space(14.0);
                        match &snippet {
                            Ok((lang, src)) => {
                                Frame::new().fill(t.sunken).stroke(Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(theme::RADIUS)).inner_margin(Margin::symmetric(16, 14)).show(ui, |ui| {
                                    ui.set_width(w - 32.0);
                                    let job = code_job(lang, src, &t, w - 32.0);
                                    let g = ui.ctx().fonts_mut(|f| f.layout_job(job));
                                    ui.add(egui::Label::new(g).selectable(true));
                                });
                                ui.add_space(12.0);
                                ui.horizontal(|ui| {
                                    ui.spacing_mut().item_spacing.x = 8.0;
                                    if widgets::button(ui, &t, Some(Icon::Copy), "Copier", widgets::Kind::Primary, true).clicked() {
                                        crate::host::copy(src);
                                        cx.say("Code copié");
                                    }
                                    widgets::button(ui, &t, Some(Icon::Plus), "Insérer", widgets::Kind::Secondary, false).on_disabled_hover_text("Dans le message d'une séance : avec les séances").on_hover_text("Dans le message d'une séance : avec les séances");
                                    if widgets::button(ui, &t, Some(Icon::Pencil), "Modifier", widgets::Kind::Secondary, true).clicked() {
                                        go = Some(Route::Note { folder: folder.clone(), path: path.clone() });
                                    }
                                });
                            }
                            Err(e) => {
                                widgets::wrapped(ui, &e.to_string(), theme::body(theme::SMALL), t.warning_text);
                            }
                        }
                        // le reste de la note (l'explication)
                        let rest = strip_first_block(&note.body);
                        if !rest.trim().is_empty() {
                            ui.add_space(18.0);
                            if let Some(target) = crate::views::note::markdown(ui, &t, ui.scope_id().with(("snippet-text", &path)), rest.trim(), w) {
                                go = crate::views::category::target_route(cx.data, target);
                            }
                        }
                    });
                });
                ui.add_space(40.0);
            });
        });
        if let Some(r) = go {
            cx.go(r);
        }
    }
}

/// Le texte d'un bout de code sans son premier bloc (montré à part).
fn strip_first_block(body: &str) -> String {
    let mut out = Vec::new();
    let mut state = 0; // 0 avant, 1 dedans, 2 après
    for line in body.lines() {
        let fence = line.trim_start().starts_with("```") || line.trim_start().starts_with("~~~");
        match state {
            0 if fence => state = 1,
            1 if fence => state = 2,
            1 => {}
            _ => out.push(line),
        }
    }
    out.join("\n")
}

#[cfg(test)]
mod tests {
    #[test]
    fn strip() {
        assert_eq!(super::strip_first_block("Avant\n```asm\nmov x0, 1\n```\nAprès"), "Avant\nAprès");
    }
}
