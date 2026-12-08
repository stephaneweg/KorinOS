//! « Importer dans la mémoire… » (menu Fichier, Ctrl+P) : deux onglets.
//!
//! - Compétences : celles que Cortex trouve sur la machine (Claude Code, Vibe, les projets de la mémoire et, sous
//!   Korin, celles du système et des apps), ou sous un dossier choisi ; chacune nouvelle, déjà là ou changée. Les
//!   cochées vont dans `skills/<catégorie>/<nom>/` avec tous leurs fichiers, en un commit.
//! - Notes : toutes les notes (`.md`) sous un dossier de recherche, copiées telles quelles (et les images qu'elles
//!   lient) dans une catégorie, en gardant leurs sous-dossiers. Une note changée n'est remplacée que si on le demande.
//!
//! La recherche des notes tourne dans un fil (le nombre de notes vues s'affiche) ; l'import avance par morceaux, une
//! passe à chaque image (`Memory::run_job`), sous une barre de progression qu'on peut arrêter : ce qui est copié est
//! enregistré.

use std::path::PathBuf;
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use egui::{vec2, Align, CornerRadius, Frame, Key, Layout, Margin, Ui};

use cortex_core::import::{scan_notes, CopyJob, Found, FoundNote, FoundSkill};
use cortex_core::Memory;

use crate::app::Cx;
use crate::host;
use crate::icons::Icon;
use crate::theme::{self, Tokens};
use crate::widgets::{self, Kind};

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Tab {
    #[default]
    Skills,
    Notes,
}

/// La boîte et ce qu'elle a trouvé.
#[derive(Default)]
pub struct Import {
    pub open: bool,
    pub tab: Tab,
    /// le dossier de mémoire où copier
    folder: String,
    /// où chercher les compétences : (libellé, dossier)
    places: Vec<(String, PathBuf)>,
    /// la catégorie des compétences (vide : d'après leur nom)
    category: String,
    skills: Vec<(FoundSkill, bool)>,
    /// le dossier de recherche des notes
    notes_root: String,
    /// la catégorie où les ranger
    notes_dest: String,
    replace: bool,
    notes: Vec<(FoundNote, bool)>,
    /// la recherche est à refaire (au prochain affichage)
    stale: bool,
    /// la recherche des notes en cours, dans un fil
    scan: Option<NotesScan>,
    /// l'import en cours
    job: Option<Running>,
    /// le bilan du dernier import
    done: Option<String>,
    /// le dossier a plus de `MAX_NOTES` notes : les premières seulement
    truncated: bool,
    error: Option<String>,
}

/// Ce que rend la recherche des notes : la liste, et s'il y en avait trop.
type Scanned = (Vec<FoundNote>, bool);

/// La recherche des notes dans un fil : les notes vues, puis la liste.
struct NotesScan {
    seen: Arc<AtomicUsize>,
    out: Arc<Mutex<Option<Scanned>>>,
}

/// Un import en cours.
struct Running {
    job: CopyJob,
    tab: Tab,
    /// où vont les notes (le bilan le dit)
    dest: String,
    start: Instant,
}

impl Running {
    fn summary(&self, stopped: bool) -> String {
        let r = &self.job.rep;
        let mut s = match self.tab {
            Tab::Skills => format!("Importé : {}", plural(r.notes, "compétence", "compétences")),
            Tab::Notes => format!("Importé dans {} : {}", self.dest, plural(r.notes, "note", "notes")),
        };
        let extra = r.files.saturating_sub(if self.tab == Tab::Notes { r.notes } else { 0 });
        if self.tab == Tab::Notes && extra > 0 {
            s.push_str(&format!(" et {}", plural(extra, "pièce jointe", "pièces jointes")));
        }
        if stopped {
            s.push_str(" (arrêté)");
        }
        if !r.skipped.is_empty() {
            let what = if self.tab == Tab::Notes && !stopped { "changées gardées" } else { "passées" };
            s.push_str(&format!(" ; {} {what}", r.skipped.len()));
        }
        s
    }
}

impl Import {
    pub fn show(&mut self, mem: &Memory, tab: Tab) {
        if !self.open {
            *self = Import { tab, ..Import::default() };
            self.folder = write_folder(mem).unwrap_or_default();
            self.places = mem.skill_places();
            self.stale = true;
        }
        self.tab = tab;
        self.open = true;
    }

    /// Cherche de nouveau (les états changent après un import).
    pub fn scan(&mut self, mem: &Memory) {
        self.stale = false;
        let roots: Vec<PathBuf> = self.places.iter().map(|(_, p)| p.clone()).collect();
        let cat = Some(self.category.trim()).filter(|c| !c.is_empty());
        self.skills = mem.found_skills(&self.folder, &roots, cat).into_iter().map(|s| { let on = s.state != Found::Same; (s, on) }).collect();
        self.notes.clear();
        self.scan = None;
        let root = self.notes_root.trim();
        if !root.is_empty() {
            let dir = mem.places.expand(root);
            if dir.is_dir() {
                if self.notes_dest.trim().is_empty() {
                    self.notes_dest = default_dest(&dir);
                }
                // dans un fil : un grand dossier prend du temps (l'état de chaque note se lit dans la mémoire)
                let mine = mem.folders.iter().find(|f| f.cfg.name == self.folder).map(|f| f.root.clone());
                let dest = self.notes_dest.trim().to_string();
                let scan = NotesScan { seen: Arc::new(AtomicUsize::new(0)), out: Arc::new(Mutex::new(None)) };
                let (seen, out) = (scan.seen.clone(), scan.out.clone());
                std::thread::spawn(move || {
                    let found = scan_notes(&dir, &dest, mine.as_deref(), Some(&seen));
                    *out.lock().unwrap() = Some(found);
                });
                self.scan = Some(scan);
            } else {
                self.error = Some(format!("{root} n'est pas un dossier"));
            }
        }
    }
}

/// Le premier dossier de mémoire où l'on peut écrire.
fn write_folder(mem: &Memory) -> Option<String> {
    mem.folders.iter().find(|f| f.cfg.write && f.problem.is_none()).map(|f| f.cfg.name.clone())
}

/// `notes/<nom du dossier>`.
pub fn default_dest(dir: &std::path::Path) -> String {
    let name = dir.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    format!("notes/{}", cortex_core::note::slug(&name))
}

fn plural(n: usize, one: &str, many: &str) -> String {
    format!("{n} {}", if n > 1 { many } else { one })
}

/// La pastille d'un état.
fn state_pill(ui: &mut Ui, t: &Tokens, s: Found, female: bool) {
    match s {
        Found::New => widgets::pill(ui, if female { "Nouvelle" } else { "Nouveau" }, Some(Icon::Plus), t.add_bg, t.success_text, None),
        Found::Same => widgets::pill(ui, "Déjà là", Some(Icon::Check), t.face, t.text2, Some(t.line)),
        Found::Changed => widgets::pill(ui, if female { "Changée" } else { "Changé" }, Some(Icon::Pencil), t.surface, t.warning_text, Some(t.warning)),
    };
}

/// La boîte, si elle est ouverte.
pub fn dialog(ctx: &egui::Context, cx: &mut Cx, d: &mut Import) {
    if !d.open {
        return;
    }
    let t = cx.t;
    if let Some(dir) = host::picked("import-skills") {
        let p = PathBuf::from(&dir);
        if !d.places.iter().any(|(_, q)| *q == p) {
            let label = p.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_else(|| dir.clone());
            d.places.push((label, p));
        }
        d.stale = true;
    }
    if let Some(dir) = host::picked("import-notes") {
        d.notes_root = dir;
        d.notes_dest.clear();
        d.error = None;
        d.stale = true;
    }
    if d.stale && d.job.is_none() {
        d.scan(cx.mem);
    }
    // la recherche des notes finie
    let found = d.scan.as_ref().and_then(|sc| sc.out.lock().unwrap().take());
    if let Some((list, truncated)) = found {
        d.truncated = truncated;
        d.notes = list.into_iter().map(|n| { let on = n.state != Found::Same; (n, on) }).collect();
        d.scan = None;
    } else if d.scan.is_some() {
        ctx.request_repaint_after(Duration::from_millis(100));
    }
    // l'import en cours : une passe par image
    let mut stop = false;
    if let Some(r) = d.job.as_mut() {
        if let Err(e) = cx.mem.run_job(&mut r.job, Some(Duration::from_millis(60))) {
            d.error = Some(e.to_string());
        }
        ctx.request_repaint();
    }
    let mut run = false;
    let mut close = false;
    let modal = egui::Modal::new(egui::Id::unique("import")).backdrop_color(t.scrim).frame(crate::views::seance::modal_frame(&t));
    let resp = modal.show(ctx, |ui| {
        ui.set_width(760.0);
        // la barre
        Frame::new().inner_margin(Margin { left: 16, right: 14, top: 10, bottom: 8 }).show(ui, |ui| {
            ui.horizontal(|ui| {
                widgets::icon(ui, Icon::Inbox, t.text2, 14.0);
                widgets::text(ui, "Importer dans la mémoire", theme::bold(theme::SMALL), t.text1);
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    widgets::text(ui, "Échap ferme", theme::body(theme::CAPTION), t.text2);
                });
            });
        });
        widgets::hline(ui, &t);
        Frame::new().inner_margin(Margin { left: 16, right: 16, top: 12, bottom: 12 }).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 10.0;
            ui.horizontal(|ui| {
                let n = d.skills.len();
                if tab(ui, &t, &format!("Compétences ({n})"), d.tab == Tab::Skills).clicked() {
                    d.tab = Tab::Skills;
                }
                if tab(ui, &t, "Notes d'un dossier", d.tab == Tab::Notes).clicked() {
                    d.tab = Tab::Notes;
                }
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    let writable: Vec<String> = cx.mem.folders.iter().filter(|f| f.cfg.write && f.problem.is_none()).map(|f| f.cfg.name.clone()).collect();
                    if writable.len() > 1 {
                        let before = d.folder.clone();
                        egui::ComboBox::from_id_salt("import-folder").selected_text(egui::RichText::new(&d.folder).font(theme::body(theme::SMALL)).color(t.text1)).show_ui(ui, |ui| {
                            for f in &writable {
                                ui.selectable_value(&mut d.folder, f.clone(), f);
                            }
                        });
                        widgets::text(ui, "Dans le dossier", theme::body(theme::SMALL), t.text2);
                        if d.folder != before {
                            d.stale = true;
                        }
                    }
                });
            });
            if let Some(r) = &d.job {
                progress(ui, &t, r);
            } else {
                if let Some(msg) = &d.done {
                    ui.horizontal(|ui| {
                        widgets::icon(ui, Icon::Check, t.success_text, 14.0);
                        widgets::wrapped(ui, msg, theme::body(theme::SMALL), t.success_text);
                    });
                }
                match d.tab {
                    Tab::Skills => skills_tab(ui, &t, d),
                    Tab::Notes => notes_tab(ui, &t, d),
                }
            }
            if let Some(e) = &d.error {
                widgets::wrapped(ui, e, theme::body(theme::SMALL), t.danger_text);
            }
        });
        widgets::hline(ui, &t);
        Frame::new().fill(t.face).inner_margin(Margin::symmetric(16, 10)).corner_radius(CornerRadius { nw: 0, ne: 0, sw: 12, se: 12 }).show(ui, |ui| {
            ui.set_width(ui.available_width());
            // une hauteur fixe : la boîte change de taille (la progression est plus courte que la liste)
            ui.allocate_ui_with_layout(vec2(ui.available_width(), theme::CONTROL), Layout::right_to_left(Align::Center), |ui| {
                if d.job.is_some() {
                    if widgets::button(ui, &t, Some(Icon::Stop), "Arrêter", Kind::Secondary, true).on_hover_text("Ce qui est déjà copié est gardé").clicked() {
                        stop = true;
                    }
                    widgets::text(ui, "Ne ferme pas Cortex pendant l'import", theme::body(theme::CAPTION), t.text2);
                    return;
                }
                let (n, what) = match d.tab {
                    Tab::Skills => (d.skills.iter().filter(|(_, on)| *on).count(), plural(d.skills.iter().filter(|(_, on)| *on).count(), "compétence", "compétences")),
                    Tab::Notes => (d.notes.iter().filter(|(_, on)| *on).count(), plural(d.notes.iter().filter(|(_, on)| *on).count(), "note", "notes")),
                };
                if widgets::button(ui, &t, None, &format!("Importer {what}"), Kind::Primary, n > 0 && !d.folder.is_empty() && d.scan.is_none()).clicked() {
                    run = true;
                }
                if widgets::button(ui, &t, None, "Fermer", Kind::Secondary, true).clicked() {
                    close = true;
                }
                if d.folder.is_empty() {
                    widgets::text(ui, "Aucun dossier de mémoire où écrire", theme::body(theme::SMALL), t.danger_text);
                } else {
                    let note = match d.tab {
                        Tab::Skills => "Un commit ; git garde l'avant",
                        Tab::Notes => "Copiées telles quelles ; git garde l'avant",
                    };
                    widgets::text(ui, note, theme::body(theme::CAPTION), t.text2);
                }
            });
        });
    });
    // pendant l'import, Échap ne ferme pas : « Arrêter »
    if d.job.is_none() && (ctx.input(|i| i.key_pressed(Key::Escape)) || resp.should_close() && !run) {
        close = true;
    }
    if stop {
        if let Some(r) = d.job.as_mut() {
            if let Err(e) = cx.mem.finish_job(&mut r.job) {
                d.error = Some(e.to_string());
            }
        }
    }
    // l'import fini (au bout, arrêté ou sur une erreur)
    if d.job.as_ref().is_some_and(|r| r.job.finished()) {
        let r = d.job.take().unwrap();
        let msg = r.summary(r.job.done() < r.job.total());
        crate::trace(|| format!("import : {msg} en {:.1} s", r.start.elapsed().as_secs_f32()));
        cx.say(msg.clone());
        d.done = Some(msg);
        *cx.reload = true;
        d.stale = true;
    }
    if run {
        d.error = None;
        d.done = None;
        let (job, dest) = match d.tab {
            Tab::Skills => {
                let list: Vec<FoundSkill> = d.skills.iter().filter(|(_, on)| *on).map(|(s, _)| s.clone()).collect();
                (CopyJob::skills(&d.folder, &list), String::new())
            }
            Tab::Notes => {
                let list: Vec<FoundNote> = d.notes.iter().filter(|(_, on)| *on).map(|(n, _)| n.clone()).collect();
                (CopyJob::notes(&d.folder, &list, d.replace), d.notes_dest.trim().to_string())
            }
        };
        d.job = Some(Running { job, tab: d.tab, dest, start: Instant::now() });
        ctx.request_repaint();
    }
    if close {
        d.open = false;
    }
}

fn skills_tab(ui: &mut Ui, t: &Tokens, d: &mut Import) {
    ui.horizontal_wrapped(|ui| {
        widgets::text(ui, "Cherché dans", theme::body(theme::SMALL), t.text2);
        if d.places.is_empty() {
            widgets::text(ui, "rien encore", theme::body(theme::SMALL), t.text3);
        }
        let mut gone = None;
        for (i, (label, p)) in d.places.iter().enumerate() {
            if widgets::pill(ui, label, Some(Icon::Folder), t.surface, t.text1, Some(t.line_strong)).on_hover_text(format!("{}\n(clic : ne plus y chercher)", p.display())).clicked() {
                gone = Some(i);
            }
        }
        if let Some(i) = gone {
            d.places.remove(i);
            d.stale = true;
        }
        if widgets::link(ui, t, "+ chercher dans un dossier…", theme::body(theme::SMALL)).clicked() {
            host::pick_folder("import-skills", "Chercher des compétences dans…", None);
        }
    });
    ui.horizontal(|ui| {
        widgets::text(ui, "Catégorie", theme::body(theme::SMALL), t.text2);
        let r = ui.add(egui::TextEdit::singleline(&mut d.category).desired_width(220.0).font(theme::body(theme::SMALL)).hint_text("d'après le nom"));
        if r.lost_focus() || r.changed() && d.category.is_empty() {
            d.stale = true;
        }
        widgets::text(ui, "korin-lang-c va dans skills/korin/lang/", theme::body(theme::CAPTION), t.text3);
    });
    select_links(ui, t, &mut d.skills, |s| s.state != Found::Same);
    list_frame(ui, t, |ui| {
        if d.skills.is_empty() {
            widgets::text(ui, "Aucune compétence (un dossier avec un SKILL.md) trouvée.", theme::body(theme::SMALL), t.text2);
        }
        for (s, on) in d.skills.iter_mut() {
            ui.horizontal(|ui| {
                ui.add_enabled(s.state != Found::Same, egui::Checkbox::without_text(on));
                ui.vertical(|ui| {
                    ui.spacing_mut().item_spacing.y = 2.0;
                    ui.horizontal(|ui| {
                        widgets::text(ui, &s.name, theme::bold(theme::SMALL), t.text1).on_hover_text(s.dir.display().to_string());
                        state_pill(ui, t, s.state, true);
                        widgets::text(ui, &s.dest, theme::mono(theme::CAPTION), t.text2);
                    });
                    if !s.description.is_empty() {
                        let mut desc: String = s.description.chars().take(150).collect();
                        if s.description.chars().count() > 150 {
                            desc.push('…');
                        }
                        widgets::wrapped(ui, &desc, theme::body(theme::CAPTION), t.text2);
                    }
                });
            });
        }
    });
}

fn notes_tab(ui: &mut Ui, t: &Tokens, d: &mut Import) {
    ui.horizontal(|ui| {
        ui.allocate_ui_with_layout(vec2(96.0, 24.0), Layout::left_to_right(Align::Center), |ui| {
            ui.set_min_width(96.0);
            widgets::text(ui, "Dossier", theme::body(theme::SMALL), t.text2);
        });
        let r = ui.add(egui::TextEdit::singleline(&mut d.notes_root).desired_width(480.0).font(theme::body(theme::SMALL)).hint_text("le dossier où chercher les notes (.md)"));
        if r.lost_focus() && ui.input(|i| i.key_pressed(Key::Enter)) {
            d.notes_dest.clear();
            d.error = None;
            d.stale = true;
        }
        if widgets::button(ui, t, Some(Icon::Folder), "Choisir…", Kind::Secondary, true).clicked() {
            host::pick_folder("import-notes", "Chercher des notes dans…", Some(d.notes_root.trim()));
        }
    });
    ui.horizontal(|ui| {
        ui.allocate_ui_with_layout(vec2(96.0, 24.0), Layout::left_to_right(Align::Center), |ui| {
            ui.set_min_width(96.0);
            widgets::text(ui, "Ranger dans", theme::body(theme::SMALL), t.text2);
        });
        let r = ui.add(egui::TextEdit::singleline(&mut d.notes_dest).desired_width(260.0).font(theme::mono(theme::SMALL)).hint_text("notes/recherche"));
        if r.lost_focus() {
            d.stale = true;
        }
        ui.add_space(12.0);
        ui.checkbox(&mut d.replace, egui::RichText::new("Remplacer les notes changées").font(theme::body(theme::SMALL)).color(t.text1));
    });
    if let Some(sc) = &d.scan {
        list_frame(ui, t, |ui| {
            ui.horizontal(|ui| {
                ui.spinner();
                let n = sc.seen.load(Ordering::Relaxed);
                widgets::text(ui, &format!("Recherche des notes… {}", plural(n, "trouvée", "trouvées")), theme::body(theme::SMALL), t.text2);
            });
        });
        return;
    }
    select_links(ui, t, &mut d.notes, |n| n.state != Found::Same);
    let empty = if d.notes_root.trim().is_empty() {
        Some("Choisis un dossier : ses notes (.md) et leurs sous-dossiers seront copiés.")
    } else if d.notes.is_empty() {
        Some("Aucune note (.md) trouvée.")
    } else {
        None
    };
    if d.truncated {
        widgets::text(ui, &format!("Les {} premières seulement.", cortex_core::import::MAX_NOTES), theme::body(theme::CAPTION), t.warning_text);
    }
    // des milliers de lignes : seules celles qu'on voit sont dessinées
    let row = 30.0;
    Frame::new().fill(t.surface).stroke(egui::Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(10)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        if let Some(e) = empty {
            ui.set_min_height(340.0);
            widgets::text(ui, e, theme::body(theme::SMALL), t.text2);
            return;
        }
        ui.spacing_mut().item_spacing.y = 0.0;
        egui::ScrollArea::vertical().id_salt("import-notes").max_height(340.0).min_scrolled_height(340.0).auto_shrink([false, false]).show_rows(ui, row, d.notes.len(), |ui, range| {
            for (n, on) in &mut d.notes[range] {
                ui.allocate_ui_with_layout(vec2(ui.available_width(), row), Layout::left_to_right(Align::Center), |ui| {
                    ui.add_enabled(n.state != Found::Same, egui::Checkbox::without_text(on));
                    widgets::text(ui, &n.title, theme::body(theme::SMALL), t.text1).on_hover_text(n.file.display().to_string());
                    state_pill(ui, t, n.state, true);
                    widgets::text(ui, &n.rel, theme::mono(theme::CAPTION), t.text3);
                });
            }
        });
    });
}

/// La progression d'un import : la barre, combien, le fichier en cours, le temps qui reste.
fn progress(ui: &mut Ui, t: &Tokens, r: &Running) {
    let (done, total) = (r.job.done(), r.job.total().max(1));
    let frac = done as f32 / total as f32;
    let what = match r.tab {
        Tab::Skills => "Importation des compétences".to_string(),
        Tab::Notes => format!("Importation des notes dans {}", r.dest),
    };
    Frame::new().inner_margin(Margin::symmetric(4, 24)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        ui.set_min_height(200.0);
        ui.spacing_mut().item_spacing.y = 10.0;
        ui.horizontal(|ui| {
            ui.spinner();
            widgets::text(ui, &what, theme::bold(theme::TEXT), t.text1);
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                widgets::text(ui, &format!("{} %", (frac * 100.0).floor() as u32), theme::bold(theme::TEXT), t.text1);
            });
        });
        // la barre
        let (rect, _) = ui.allocate_exact_size(vec2(ui.available_width(), 10.0), egui::Sense::hover());
        let p = ui.painter();
        p.rect_filled(rect, 5.0, t.sunken);
        let mut fill = rect;
        fill.max.x = rect.min.x + (rect.width() * frac).max(10.0);
        p.rect_filled(fill, 5.0, t.accent);
        ui.horizontal(|ui| {
            widgets::text(ui, &format!("{done} sur {} fichiers", r.job.total()), theme::body(theme::SMALL), t.text2);
            ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                let secs = r.start.elapsed().as_secs_f32();
                if done > 0 && secs > 1.0 {
                    let left = secs / done as f32 * (r.job.total() - done) as f32;
                    let left = if left < 60.0 { format!("environ {} s restantes", left.ceil() as u32) } else { format!("environ {} min restantes", (left / 60.0).ceil() as u32) };
                    widgets::text(ui, &left, theme::body(theme::SMALL), t.text2);
                }
            });
        });
        widgets::text(ui, r.job.current(), theme::mono(theme::CAPTION), t.text3);
    });
}

/// « Tout » / « Rien » (seulement ce qui n'est pas déjà là).
fn select_links<T>(ui: &mut Ui, t: &Tokens, list: &mut [(T, bool)], useful: impl Fn(&T) -> bool) {
    ui.horizontal(|ui| {
        let n = list.iter().filter(|(_, on)| *on).count();
        widgets::text(ui, &format!("{n} sur {} choisies", list.len()), theme::body(theme::CAPTION), t.text2);
        if widgets::link(ui, t, "tout", theme::body(theme::CAPTION)).clicked() {
            for (x, on) in list.iter_mut() {
                *on = useful(x);
            }
        }
        if widgets::link(ui, t, "rien", theme::body(theme::CAPTION)).clicked() {
            for (_, on) in list.iter_mut() {
                *on = false;
            }
        }
    });
}

fn list_frame(ui: &mut Ui, t: &Tokens, add: impl FnOnce(&mut Ui)) {
    Frame::new().fill(t.surface).stroke(egui::Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::same(10)).show(ui, |ui| {
        ui.set_width(ui.available_width());
        egui::ScrollArea::vertical().id_salt("import-list").max_height(340.0).min_scrolled_height(340.0).auto_shrink([false, false]).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 8.0;
            add(ui);
        });
    });
}

/// Un onglet : un texte, souligné quand il est choisi.
pub fn tab(ui: &mut Ui, t: &Tokens, label: &str, on: bool) -> egui::Response {
    let font = if on { theme::bold(theme::SMALL) } else { theme::body(theme::SMALL) };
    let g = ui.painter().layout_no_wrap(label.to_string(), font, if on { t.text1 } else { t.text2 });
    let (r, resp) = ui.allocate_exact_size(vec2(g.size().x + 20.0, 30.0), egui::Sense::click());
    let p = ui.painter();
    if resp.hovered() && !on {
        p.rect_filled(r, 6.0, t.hover);
    }
    p.galley(egui::pos2(r.min.x + 10.0, r.center().y - g.size().y / 2.0), g, t.text1);
    if on {
        p.rect_filled(egui::Rect::from_min_max(egui::pos2(r.min.x + 8.0, r.max.y - 2.0), egui::pos2(r.max.x - 8.0, r.max.y)), 1.0, t.accent);
    }
    resp.on_hover_cursor(egui::CursorIcon::PointingHand)
}
