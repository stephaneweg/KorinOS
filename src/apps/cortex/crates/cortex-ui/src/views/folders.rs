//! « Dossiers de mémoire… » (menu Fichier, Ctrl+P) : les dossiers où est la mémoire, et en ajouter un.
//!
//! - Un dossier de cet ordinateur (la boîte de choix du système) : s'il est un clone git, il est synchronisé avec son
//!   `origin` ; sinon Cortex peut en faire un dépôt (l'historique de chaque changement), pas dans un dossier qu'un
//!   service (OneDrive, Dropbox…) synchronise déjà.
//! - Un dépôt git (une adresse) : cloné dans `<données>/repos/<nom>` (pendant que la boîte reste ouverte), puis
//!   synchronisé (pull à l'ouverture et toutes les 15 min, push après chaque écriture) ; `subdir` pour n'en prendre
//!   qu'une partie (`.agents/memory`).
//!
//! Tout va dans `config.toml` (`[[folder]]`) ; retirer un dossier ne touche pas à ses fichiers.

use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

use egui::{vec2, Align, CornerRadius, Frame, Key, Layout, Margin, Ui};

use cortex_core::git::Repo;
use cortex_core::{FolderConfig, Memory};

use crate::app::Cx;
use crate::host;
use crate::icons::Icon;
use crate::theme::{self, Tokens};
use crate::widgets::{self, Kind};

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
enum Mode {
    #[default]
    Local,
    Git,
}

type Job = Arc<Mutex<Option<Result<(), String>>>>;

/// La boîte et ce qu'on y a mis.
#[derive(Default)]
pub struct Folders {
    pub open: bool,
    mode: Mode,
    name: String,
    /// le nom a été tapé (sinon il suit le dossier ou l'adresse)
    named: bool,
    path: String,
    url: String,
    subdir: String,
    branch: String,
    inbox: bool,
    /// faire un dépôt git d'un dossier local qui n'en est pas un
    history: bool,
    /// « Retirer » cliqué une fois
    confirm: Option<String>,
    /// le clone en cours, et le dossier qu'il ajoutera
    job: Option<(Job, FolderConfig)>,
    error: Option<String>,
    /// ce qu'est le dossier tapé, lu quand le chemin change (pas d'appel à git à chaque image)
    seen: Option<(PathBuf, Seen)>,
}

/// Ce qu'est un dossier local, lu une fois.
struct Seen {
    exists: bool,
    repo: bool,
    origin: Option<String>,
    synced: bool,
}

impl Folders {
    pub fn show(&mut self) {
        if !self.open {
            *self = Folders { history: true, ..Folders::default() };
        }
        self.open = true;
    }
}

/// Ce qu'est un dossier local : (un dépôt, son origin, synchronisé par un service).
fn describe(dir: &Path) -> (bool, Option<String>, bool) {
    let repo = Repo::at(dir);
    let origin = repo.as_ref().and_then(|r| r.origin());
    (repo.is_some(), origin, synced_by_service(dir))
}

/// Un dossier qu'un service de fichiers synchronise déjà : pas de git dedans (ils se battraient).
pub fn synced_by_service(dir: &Path) -> bool {
    let s = dir.to_string_lossy().to_lowercase();
    ["onedrive", "dropbox", "google drive", "googledrive", "icloud", "nextcloud", "owncloud", "pcloud"].iter().any(|k| s.contains(k))
}

/// Un nom de dossier tiré d'un chemin ou d'une adresse (`git@h:equipe/memoire.git` : `memoire`).
pub fn name_from(s: &str) -> String {
    let s = s.trim().trim_end_matches(['/', '\\']);
    let last = s.rsplit(['/', '\\', ':']).next().unwrap_or(s);
    let last = last.strip_suffix(".git").unwrap_or(last);
    if last.is_empty() {
        String::new()
    } else {
        cortex_core::note::slug(last)
    }
}

/// La boîte, si elle est ouverte.
pub fn dialog(ctx: &egui::Context, cx: &mut Cx, d: &mut Folders) {
    if !d.open {
        return;
    }
    let t = cx.t;
    if let Some(dir) = host::picked("memory-folder") {
        d.path = dir;
        d.mode = Mode::Local;
        d.error = None;
    }
    if !d.named {
        d.name = match d.mode {
            Mode::Local => name_from(&d.path),
            Mode::Git => name_from(&d.url),
        };
    }
    // le clone fini : ajouter le dossier
    let finished = d.job.as_ref().and_then(|(j, _)| j.lock().unwrap().take());
    if let Some(res) = finished {
        let (_, cfg) = d.job.take().unwrap();
        match res.and_then(|_| cx.mem.add_folder(cfg.clone()).map_err(|e| e.to_string())) {
            Ok(()) => added(cx, d, &cfg.name),
            Err(e) => d.error = Some(e),
        }
    } else if d.job.is_some() {
        ctx.request_repaint_after(std::time::Duration::from_millis(200));
    }
    let busy = d.job.is_some();
    let mut add = false;
    let mut close = false;
    let mut remove = None;
    let mut init = None;
    let modal = egui::Modal::new(egui::Id::unique("folders")).backdrop_color(t.scrim).frame(crate::views::seance::modal_frame(&t));
    let resp = modal.show(ctx, |ui| {
        ui.set_width(720.0);
        Frame::new().inner_margin(Margin { left: 16, right: 14, top: 10, bottom: 8 }).show(ui, |ui| {
            ui.horizontal(|ui| {
                widgets::icon(ui, Icon::Folder, t.text2, 14.0);
                widgets::text(ui, "Dossiers de mémoire", theme::bold(theme::SMALL), t.text1);
                ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                    widgets::text(ui, "Échap ferme", theme::body(theme::CAPTION), t.text2);
                });
            });
        });
        widgets::hline(ui, &t);
        Frame::new().inner_margin(Margin { left: 16, right: 16, top: 12, bottom: 12 }).show(ui, |ui| {
            ui.spacing_mut().item_spacing.y = 8.0;
            // les dossiers d'aujourd'hui
            for f in &cx.mem.folders {
                Frame::new().fill(t.surface).stroke(egui::Stroke::new(1.0, t.line)).corner_radius(CornerRadius::same(8)).inner_margin(Margin::symmetric(12, 8)).show(ui, |ui| {
                    ui.set_width(ui.available_width());
                    ui.horizontal(|ui| {
                        ui.vertical(|ui| {
                            ui.spacing_mut().item_spacing.y = 3.0;
                            ui.horizontal(|ui| {
                                widgets::text(ui, &f.cfg.name, theme::bold(theme::SMALL), t.text1);
                                match (&f.cfg.git, &f.repo) {
                                    (Some(url), _) => widgets::pill(ui, "git, synchronisé", Some(Icon::Branch), t.accent_light, t.accent_text, None).on_hover_text(url.as_str()),
                                    (None, Some(_)) => widgets::pill(ui, "git local", Some(Icon::Branch), t.face, t.text2, Some(t.line)),
                                    (None, None) => widgets::pill(ui, "sans historique", None, t.face, t.text3, Some(t.line)),
                                };
                                if f.cfg.inbox {
                                    widgets::pill(ui, "reçoit les propositions", Some(Icon::Inbox), t.face, t.text2, Some(t.line));
                                }
                                if !f.cfg.write {
                                    widgets::pill(ui, "lecture seule", Some(Icon::Lock), t.priv_bg, t.priv_ink, None);
                                }
                            });
                            widgets::text(ui, &f.root.display().to_string(), theme::mono(theme::CAPTION), t.text2);
                            if let Some(p) = &f.problem {
                                widgets::wrapped(ui, p, theme::body(theme::CAPTION), t.danger_text);
                            }
                        });
                        ui.with_layout(Layout::right_to_left(Align::Center), |ui| {
                            let sure = d.confirm.as_deref() == Some(f.cfg.name.as_str());
                            let label = if sure { "Vraiment retirer ?" } else { "Retirer" };
                            if widgets::button(ui, &t, None, label, Kind::Danger, !busy && cx.mem.folders.len() > 1)
                                .on_hover_text("Le retire de la mémoire ; ses fichiers restent où ils sont")
                                .clicked()
                            {
                                if sure {
                                    remove = Some(f.cfg.name.clone());
                                } else {
                                    d.confirm = Some(f.cfg.name.clone());
                                }
                            }
                            if f.repo.is_none() && f.cfg.write && f.problem.is_none() && !synced_by_service(&f.root) && cortex_core::git::available()
                                && widgets::button(ui, &t, Some(Icon::Branch), "Garder l'historique", Kind::Secondary, !busy).on_hover_text("En faire un dépôt git : chaque changement est gardé").clicked()
                            {
                                init = Some(f.cfg.name.clone());
                            }
                        });
                    });
                });
            }
            ui.add_space(6.0);
            widgets::text(ui, "Ajouter un dossier", theme::bold(theme::SMALL), t.text1);
            ui.horizontal(|ui| {
                if tab(ui, &t, "Un dossier de cet ordinateur", d.mode == Mode::Local).clicked() {
                    d.mode = Mode::Local;
                }
                if tab(ui, &t, "Un dépôt git (une adresse)", d.mode == Mode::Git).clicked() {
                    d.mode = Mode::Git;
                }
            });
            match d.mode {
                Mode::Local => local_form(ui, &t, cx.mem, d),
                Mode::Git => git_form(ui, &t, cx.mem, d),
            }
            row(ui, &t, "Nom", |ui| {
                if ui.add(egui::TextEdit::singleline(&mut d.name).desired_width(200.0).font(theme::body(theme::SMALL)).hint_text("equipe")).changed() {
                    d.named = !d.name.is_empty();
                }
                ui.add_space(12.0);
                ui.checkbox(&mut d.inbox, egui::RichText::new("Reçoit les propositions des agents").font(theme::body(theme::SMALL)).color(t.text1));
            });
            if busy {
                ui.horizontal(|ui| {
                    ui.spinner();
                    widgets::text(ui, &format!("Clonage de {}…", d.url.trim()), theme::body(theme::SMALL), t.text2);
                });
            }
            if let Some(e) = &d.error {
                widgets::wrapped(ui, e, theme::body(theme::SMALL), t.danger_text);
            }
        });
        widgets::hline(ui, &t);
        Frame::new().fill(t.face).inner_margin(Margin::symmetric(16, 10)).corner_radius(CornerRadius { nw: 0, ne: 0, sw: 12, se: 12 }).show(ui, |ui| {
            ui.set_width(ui.available_width());
            ui.allocate_ui_with_layout(vec2(ui.available_width(), theme::CONTROL), Layout::right_to_left(Align::Center), |ui| {
                let ready = !busy
                    && !d.name.trim().is_empty()
                    && match d.mode {
                        Mode::Local => !d.path.trim().is_empty(),
                        Mode::Git => !d.url.trim().is_empty(),
                    };
                if widgets::button(ui, &t, Some(Icon::Plus), "Ajouter", Kind::Primary, ready).clicked() {
                    add = true;
                }
                if widgets::button(ui, &t, None, "Fermer", Kind::Secondary, true).clicked() {
                    close = true;
                }
                widgets::text(ui, "Enregistré dans config.toml", theme::body(theme::CAPTION), t.text2);
            });
        });
    });
    if ctx.input(|i| i.key_pressed(Key::Escape)) || resp.should_close() && !add {
        close = true;
    }
    if let Some(name) = remove {
        d.confirm = None;
        match cx.mem.remove_folder(&name) {
            Ok(()) => {
                cx.say(format!("Dossier « {name} » retiré ; ses fichiers restent"));
                *cx.reload = true;
            }
            Err(e) => d.error = Some(e.to_string()),
        }
    }
    if let Some(name) = init {
        match cx.mem.git_init(&name) {
            Ok(()) => cx.say(format!("« {name} » garde maintenant l'historique (git)")),
            Err(e) => d.error = Some(e.to_string()),
        }
    }
    if add {
        d.error = None;
        start_add(cx, d);
    }
    if close && !busy {
        d.open = false;
    }
}

fn added(cx: &mut Cx, d: &mut Folders, name: &str) {
    cx.say(format!("Dossier « {name} » ajouté à la mémoire"));
    *cx.reload = true;
    *d = Folders { open: true, history: true, ..Folders::default() };
}

fn start_add(cx: &mut Cx, d: &mut Folders) {
    let name = cortex_core::note::slug(d.name.trim());
    if cx.mem.folders.iter().any(|f| f.cfg.name == name) {
        d.error = Some(format!("Il y a déjà un dossier « {name} »"));
        return;
    }
    match d.mode {
        Mode::Local => {
            let mut cfg = FolderConfig::local(&name, d.path.trim());
            cfg.inbox = d.inbox;
            let dir = cx.mem.places.expand(d.path.trim());
            let (repo, _, synced) = describe(&dir);
            match cx.mem.add_folder(cfg) {
                Ok(()) => {
                    if !repo && d.history && !synced && cortex_core::git::available() {
                        if let Err(e) = cx.mem.git_init(&name) {
                            cx.say(format!("Ajouté, mais sans historique : {e}"));
                        }
                    }
                    added(cx, d, &name);
                }
                Err(e) => d.error = Some(e.to_string()),
            }
        }
        Mode::Git => {
            let url = d.url.trim().to_string();
            let mut cfg = FolderConfig::local(&name, "");
            cfg.path = None;
            cfg.git = Some(url.clone());
            cfg.subdir = d.subdir.trim().trim_matches('/').to_string();
            cfg.branch = Some(d.branch.trim().to_string()).filter(|b| !b.is_empty());
            cfg.inbox = d.inbox;
            let dest = cx.mem.places.data_dir.join("repos").join(&name);
            if dest.join(".git").exists() {
                // déjà cloné (un dossier retiré puis remis)
                match cx.mem.add_folder(cfg) {
                    Ok(()) => added(cx, d, &name),
                    Err(e) => d.error = Some(e.to_string()),
                }
                return;
            }
            if std::fs::read_dir(&dest).map(|mut r| r.next().is_some()).unwrap_or(false) {
                d.error = Some(format!("{} existe déjà et n'est pas un clone", dest.display()));
                return;
            }
            let job: Job = Arc::new(Mutex::new(None));
            let out = job.clone();
            let branch = cfg.branch.clone();
            std::thread::spawn(move || {
                let r = cortex_core::git::clone(&url, &dest, branch.as_deref()).map(|_| ()).map_err(|e| e.to_string());
                *out.lock().unwrap() = Some(r);
            });
            d.job = Some((job, cfg));
        }
    }
}

fn local_form(ui: &mut Ui, t: &Tokens, mem: &Memory, d: &mut Folders) {
    row(ui, t, "Dossier", |ui| {
        ui.add(egui::TextEdit::singleline(&mut d.path).desired_width(440.0).font(theme::body(theme::SMALL)).hint_text("un dossier de notes (.md), vide, ou un clone git"));
        if widgets::button(ui, t, Some(Icon::Folder), "Choisir…", Kind::Secondary, true).clicked() {
            host::pick_folder("memory-folder", "Un dossier pour la mémoire", Some(d.path.trim()));
        }
    });
    let path = d.path.trim();
    if path.is_empty() {
        return;
    }
    let dir = mem.places.expand(path);
    if d.seen.as_ref().is_none_or(|(p, _)| *p != dir) {
        let (repo, origin, synced) = describe(&dir);
        d.seen = Some((dir.clone(), Seen { exists: dir.exists(), repo, origin, synced }));
    }
    let Some((_, Seen { exists, repo, origin, synced })) = &d.seen else { return };
    let (exists, repo, origin, synced) = (*exists, *repo, origin.clone(), *synced);
    row(ui, t, "", |ui| {
        if !exists {
            widgets::text(ui, "Il n'existe pas encore : il sera créé.", theme::body(theme::CAPTION), t.text2);
        }
        match (repo, origin) {
            (true, Some(url)) => {
                widgets::pill(ui, "clone git", Some(Icon::Branch), t.accent_light, t.accent_text, None);
                widgets::text(ui, &format!("synchronisé avec {url}"), theme::body(theme::CAPTION), t.text2);
            }
            (true, None) => {
                widgets::pill(ui, "dépôt git local", Some(Icon::Branch), t.face, t.text2, Some(t.line));
                widgets::text(ui, "l'historique est gardé ; rien à synchroniser", theme::body(theme::CAPTION), t.text2);
            }
            (false, _) if synced => {
                widgets::text(ui, "Un service synchronise ce dossier : Cortex n'y met pas git.", theme::body(theme::CAPTION), t.text2);
            }
            (false, _) if cortex_core::git::available() => {
                ui.checkbox(&mut d.history, egui::RichText::new("Garder l'historique de chaque changement (en faire un dépôt git)").font(theme::body(theme::CAPTION)).color(t.text1));
            }
            _ => {}
        }
    });
}

fn git_form(ui: &mut Ui, t: &Tokens, mem: &Memory, d: &mut Folders) {
    row(ui, t, "Adresse", |ui| {
        ui.add(egui::TextEdit::singleline(&mut d.url).desired_width(440.0).font(theme::mono(theme::SMALL)).hint_text("https://github.com/moi/memoire.git"));
    });
    row(ui, t, "Sous-dossier", |ui| {
        ui.add(egui::TextEdit::singleline(&mut d.subdir).desired_width(200.0).font(theme::mono(theme::SMALL)).hint_text("tout le dépôt"));
        widgets::text(ui, "Branche", theme::body(theme::SMALL), t.text2);
        ui.add(egui::TextEdit::singleline(&mut d.branch).desired_width(120.0).font(theme::mono(theme::SMALL)).hint_text("par défaut"));
    });
    let dest = mem.places.data_dir.join("repos").join(if d.name.is_empty() { "<nom>" } else { d.name.as_str() });
    row(ui, t, "", |ui| {
        widgets::wrapped(
            ui,
            &format!("Cloné dans {} ; synchronisé à l'ouverture, toutes les 15 min et après chaque écriture. Un dépôt privé : git doit déjà pouvoir y accéder (clé SSH, gestionnaire d'identifiants).", dest.display()),
            theme::body(theme::CAPTION),
            t.text2,
        );
    });
}

fn row(ui: &mut Ui, t: &Tokens, label: &str, add: impl FnOnce(&mut Ui)) {
    ui.horizontal(|ui| {
        ui.allocate_ui_with_layout(vec2(96.0, 24.0), Layout::left_to_right(Align::Center), |ui| {
            ui.set_min_width(96.0);
            widgets::text(ui, label, theme::body(theme::SMALL), t.text2);
        });
        add(ui);
    });
}

fn tab(ui: &mut Ui, t: &Tokens, label: &str, on: bool) -> egui::Response {
    crate::views::import::tab(ui, t, label, on)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names() {
        assert_eq!(name_from("git@github.com:equipe/Memoire.git"), "memoire");
        assert_eq!(name_from("https://h/x/notes-equipe/"), "notes-equipe");
        assert_eq!(name_from("C:\\Users\\moi\\Mes notes"), "mes-notes");
        assert_eq!(name_from(""), "");
        assert!(synced_by_service(Path::new("C:\\Users\\moi\\OneDrive\\Notes")));
        assert!(!synced_by_service(Path::new("/home/moi/notes")));
    }
}
