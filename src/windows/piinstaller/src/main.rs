//! Installer Korin OS — la carte du Raspberry Pi, depuis Windows (docs/etude/INSTALLATEUR-PI.md). Une fenêtre en
//! étapes : la carte, les réglages, les logiciels, la confirmation (deux fois pour une carte qui a déjà quelque chose),
//! puis l'écriture (card.rs), dans un thread à part.
#![cfg_attr(windows, windows_subsystem = "windows")]

use eframe::egui;
use korin_pi_installer::card::{self, Event, Source};
use korin_pi_installer::pkg::{Index, Repo, REPO};
use korin_pi_installer::settings::{Settings, KEYBOARDS, LANGS};
use std::collections::BTreeSet;
use std::sync::mpsc;

#[cfg(windows)]
use korin_pi_installer::disk::{self, Disk};

#[cfg(not(windows))]
mod disk {
    //! (hors de Windows : pas de disques, l'app se montre seulement)
    #[derive(Clone, Debug)]
    pub struct Disk {
        pub number: u32,
        pub size: u64,
    }
    impl Disk {
        pub fn used(&self) -> bool {
            false
        }
        pub fn describe(&self) -> String {
            format!("Disque {}", self.number)
        }
    }
    pub fn list() -> Vec<Disk> {
        vec![Disk { number: 9, size: 8 << 30 }]
    }
}
#[cfg(not(windows))]
use disk::Disk;

#[derive(PartialEq, Clone, Copy)]
enum Page {
    Welcome,
    Card,
    Settings,
    Software,
    Confirm,
    Writing,
    Done,
}

enum Msg {
    Index(Result<Index, String>),
    Ev(Event),
    End(Result<(), String>),
}

struct App {
    page: Page,
    rx: mpsc::Receiver<Msg>,
    tx: mpsc::Sender<Msg>,
    index: Option<Index>,
    index_err: Option<String>,
    disks: Vec<Disk>,
    disk: Option<usize>,
    st: Settings,
    pw2: String,
    chosen: BTreeSet<String>,
    confirm1: bool,
    confirm2: bool,
    step: (u32, String),
    progress: (f32, String),
    log: Vec<String>,
    result: Option<Result<(), String>>,
}

impl App {
    fn new(cc: &eframe::CreationContext) -> App {
        cc.egui_ctx.all_styles_mut(|style| {
            style.spacing.item_spacing = egui::vec2(8.0, 8.0);
            for (_, f) in style.text_styles.iter_mut() {
                f.size *= 1.1;
            }
        });
        let (tx, rx) = mpsc::channel();
        let t = tx.clone();
        std::thread::spawn(move || {
            let repo = Repo::new(&repo_base());
            let _ = t.send(Msg::Index(card::load_index(&repo)));
        });
        // (KORIN_PI_PAGE : ouvrir une page, la carte 1 choisie ; les captures des essais)
        let page = match std::env::var("KORIN_PI_PAGE").as_deref() {
            Ok("card") => Page::Card,
            Ok("settings") => Page::Settings,
            Ok("software") => Page::Software,
            Ok("confirm") => Page::Confirm,
            _ => Page::Welcome,
        };
        let disks = disk::list();
        let disk = if page != Page::Welcome && !disks.is_empty() { Some(0) } else { None };
        App {
            page,
            rx,
            tx,
            index: None,
            index_err: None,
            disks,
            disk,
            st: Settings::default(),
            pw2: String::new(),
            chosen: BTreeSet::new(),
            confirm1: false,
            confirm2: false,
            step: (0, String::new()),
            progress: (0.0, String::new()),
            log: Vec::new(),
            result: None,
        }
    }

    fn system_version(&self) -> String {
        self.index.as_ref().and_then(|i| i.find("armpi")).map(|e| e.get("version").to_string()).unwrap_or_default()
    }

    /// les paquets à proposer : pas les obligatoires, ni les parties de données (nom-data-N), ni les bibliothèques
    fn offered(&self) -> Vec<(String, Vec<korin_pi_installer::pkg::Entry>)> {
        let Some(ix) = &self.index else { return Vec::new() };
        let mut cats: std::collections::BTreeMap<String, Vec<_>> = Default::default();
        for e in &ix.pkgs {
            if e.get("required") == "1" || e.name.contains("-data-") || e.get("part") != "" || e.name.starts_with("testing_") {
                continue;
            }
            let c = if e.get("category").is_empty() { "Autres".to_string() } else { e.get("category").to_string() };
            cats.entry(c).or_default().push(e.clone());
        }
        cats.into_iter().collect()
    }

    /// la place prise par le système et les logiciels choisis (octets installés)
    fn needed(&self) -> u64 {
        let Some(ix) = &self.index else { return 0 };
        let chosen: Vec<String> = self.chosen.iter().cloned().collect();
        ix.closure(&chosen).map(|l| l.iter().map(|e| e.get("installed").parse::<u64>().unwrap_or(0)).sum()).unwrap_or(0)
    }

    fn start(&mut self) {
        let Some(i) = self.disk else { return };
        let d = self.disks[i].clone();
        let Some(ix) = self.index.take() else { return };
        let st = self.st.clone();
        let chosen: Vec<String> = self.chosen.iter().cloned().collect();
        let tx = self.tx.clone();
        self.page = Page::Writing;
        self.log.clear();
        std::thread::spawn(move || {
            let r = (|| -> Result<(), String> {
                #[cfg(windows)]
                let mut dev = disk::open_removable(d.number)?;
                // (hors de Windows : une image, pour les essais ; KORIN_PI_IMAGE)
                #[cfg(not(windows))]
                let mut dev = korin_pi_installer::dev::FileDev::create(&std::env::var("KORIN_PI_IMAGE").unwrap_or_else(|_| "carte.img".into()), d.size)
                    .map_err(|e| e.to_string())?;
                let src = Source::Packages { repo: Repo::new(&repo_base()), index: ix, chosen };
                card::write(&mut dev, src, &st, &mut |e| {
                    let _ = tx.send(Msg::Ev(e));
                })
            })();
            let _ = tx.send(Msg::End(r));
        });
    }
}

/// le dépôt : celui de Korin OS, ou KORIN_PI_REPO (un dossier ou une adresse : les essais)
fn repo_base() -> String {
    std::env::var("KORIN_PI_REPO").unwrap_or_else(|_| REPO.to_string())
}

fn title(ui: &mut egui::Ui, t: &str, sub: &str) {
    ui.add_space(6.0);
    ui.heading(egui::RichText::new(t).size(24.0).strong());
    if !sub.is_empty() {
        ui.label(egui::RichText::new(sub).weak());
    }
    ui.add_space(10.0);
}

fn gb(b: u64) -> String {
    format!("{:.1} Go", b as f64 / 1e9)
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();
        while let Ok(m) = self.rx.try_recv() {
            match m {
                Msg::Index(Ok(i)) => self.index = Some(i),
                Msg::Index(Err(e)) => self.index_err = Some(e),
                Msg::Ev(Event::Step(n, t)) => {
                    self.log.push(format!("— {t}"));
                    self.step = (n, t);
                }
                Msg::Ev(Event::Progress(p, t)) => self.progress = (p, t),
                Msg::Ev(Event::Log(t)) => self.log.push(t),
                Msg::End(r) => {
                    self.result = Some(r);
                    self.page = Page::Done;
                }
            }
        }
        if self.page == Page::Writing || self.index.is_none() {
            ctx.request_repaint_after(std::time::Duration::from_millis(150));
        }

        // la barre du bas : Précédent, Suivant
        if !matches!(self.page, Page::Writing | Page::Done) {
            egui::Panel::bottom("nav").show(ui, |ui| {
                ui.add_space(6.0);
                ui.horizontal(|ui| {
                    let prev = match self.page {
                        Page::Card => Some(Page::Welcome),
                        Page::Settings => Some(Page::Card),
                        Page::Software => Some(Page::Settings),
                        Page::Confirm => Some(Page::Software),
                        _ => None,
                    };
                    if let Some(p) = prev {
                        if ui.button("‹  Précédent").clicked() {
                            self.page = p;
                            self.confirm1 = false;
                            self.confirm2 = false;
                        }
                    }
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        let (label, next, ok) = match self.page {
                            Page::Welcome => ("Commencer  ›", Page::Card, self.index.is_some()),
                            Page::Card => ("Suivant  ›", Page::Settings, self.disk.is_some()),
                            Page::Settings => ("Suivant  ›", Page::Software, self.st.check().is_empty() && self.st.password == self.pw2),
                            Page::Software => {
                                let fits = self.disk.map(|i| self.needed() + (1 << 30) < self.disks[i].size).unwrap_or(false);
                                ("Suivant  ›", Page::Confirm, fits)
                            }
                            _ => ("", Page::Confirm, false),
                        };
                        if !label.is_empty() && ui.add_enabled(ok, egui::Button::new(egui::RichText::new(label).strong())).clicked() {
                            self.page = next;
                        }
                    });
                });
                ui.add_space(6.0);
            });
        }

        egui::CentralPanel::default().show(ui, |ui| match self.page {
            Page::Welcome => {
                title(ui, "Installer Korin OS", "sur une carte SD pour Raspberry Pi 4 et Raspberry Pi 5");
                ui.label("L'installateur prépare la carte entière : une partition de démarrage (FAT32) et le système (ext4) sur tout le reste de la carte. Il règle la langue, le clavier, le Wi-Fi et votre compte, puis télécharge le système et les logiciels choisis depuis le dépôt de Korin OS.");
                ui.add_space(10.0);
                match (&self.index, &self.index_err) {
                    (Some(i), _) => {
                        ui.label(format!("Dépôt vérifié : Korin OS {} — {} logiciels.", self.system_version(), i.pkgs.len()));
                    }
                    (None, Some(e)) => {
                        ui.colored_label(ui.visuals().error_fg_color, format!("Le dépôt ne répond pas : {e}"));
                        if ui.button("Réessayer").clicked() {
                            self.index_err = None;
                            let t = self.tx.clone();
                            std::thread::spawn(move || {
                                let _ = t.send(Msg::Index(card::load_index(&Repo::new(&repo_base()))));
                            });
                        }
                    }
                    _ => {
                        ui.horizontal(|ui| {
                            ui.spinner();
                            ui.label("Lecture du dépôt…");
                        });
                    }
                }
            }
            Page::Card => {
                title(ui, "La carte", "Seuls les disques amovibles sont proposés (lecteur de cartes, clé USB) ; jamais le disque de Windows.");
                if ui.button("Actualiser").clicked() {
                    self.disks = disk::list();
                    self.disk = None;
                }
                ui.add_space(6.0);
                if self.disks.is_empty() {
                    ui.label("Aucune carte trouvée. Mettez la carte SD dans le lecteur, puis Actualiser.");
                }
                for (i, d) in self.disks.clone().iter().enumerate() {
                    let small = d.size < card::MIN_BYTES;
                    let mut t = d.describe();
                    if small {
                        t += " — trop petite (4 Go au moins)";
                    }
                    ui.add_enabled_ui(!small, |ui| {
                        if ui.radio(self.disk == Some(i), t).clicked() {
                            self.disk = Some(i);
                        }
                    });
                    #[cfg(windows)]
                    if d.used() {
                        ui.indent(i, |ui| {
                            for v in &d.volumes {
                                ui.label(egui::RichText::new(format!("{}:  {}  ({})", v.letter, if v.label.is_empty() { "sans nom" } else { &v.label }, v.fs)).weak());
                            }
                            ui.label(egui::RichText::new(format!("{} partition(s)", d.parts.len())).weak());
                        });
                    }
                }
            }
            Page::Settings => {
                title(ui, "Réglages", "Le compte, l'appareil et le réseau ; tout se change ensuite dans Korin (Réglages).");
                egui::ScrollArea::vertical().show(ui, |ui| {
                    egui::Grid::new("set").num_columns(2).spacing([16.0, 10.0]).show(ui, |ui| {
                        ui.label("Langue");
                        egui::ComboBox::from_id_salt("lang").selected_text(LANGS.iter().find(|l| l.0 == self.st.lang).map(|l| l.1).unwrap_or("")).show_ui(ui, |ui| {
                            for (k, n) in LANGS {
                                ui.selectable_value(&mut self.st.lang, k.to_string(), *n);
                            }
                        });
                        ui.end_row();
                        ui.label("Clavier");
                        egui::ComboBox::from_id_salt("keyb").selected_text(KEYBOARDS.iter().find(|l| l.0 == self.st.keyb).map(|l| l.1).unwrap_or("")).show_ui(ui, |ui| {
                            for (k, n) in KEYBOARDS {
                                ui.selectable_value(&mut self.st.keyb, k.to_string(), *n);
                            }
                        });
                        ui.end_row();
                        ui.label("Nom de l'appareil");
                        ui.text_edit_singleline(&mut self.st.hostname);
                        ui.end_row();
                        ui.label("Votre nom");
                        ui.text_edit_singleline(&mut self.st.fullname);
                        ui.end_row();
                        ui.label("Nom du compte");
                        ui.text_edit_singleline(&mut self.st.user);
                        ui.end_row();
                        ui.label("Mot de passe");
                        ui.add(egui::TextEdit::singleline(&mut self.st.password).password(true));
                        ui.end_row();
                        ui.label("Encore une fois");
                        ui.add(egui::TextEdit::singleline(&mut self.pw2).password(true));
                        ui.end_row();
                        ui.label("");
                        ui.checkbox(&mut self.st.admin, "Ce compte administre l'appareil");
                        ui.end_row();
                        ui.label("");
                        ui.checkbox(&mut self.st.autologin, "Ouvrir la session sans mot de passe au démarrage");
                        ui.end_row();
                        ui.label("Wi-Fi (facultatif)");
                        ui.add(egui::TextEdit::singleline(&mut self.st.wifi_ssid).hint_text("nom du réseau"));
                        ui.end_row();
                        ui.label("Clé du Wi-Fi");
                        ui.add(egui::TextEdit::singleline(&mut self.st.wifi_key).password(true));
                        ui.end_row();
                        ui.label("Pays du Wi-Fi");
                        ui.add(egui::TextEdit::singleline(&mut self.st.wifi_country).hint_text("BE, FR…").desired_width(60.0));
                        ui.end_row();
                    });
                    ui.add_space(8.0);
                    let mut errs = self.st.check();
                    if self.st.password != self.pw2 {
                        errs.push("Les deux mots de passe diffèrent.".into());
                    }
                    for e in errs {
                        ui.colored_label(ui.visuals().warn_fg_color, e);
                    }
                });
            }
            Page::Software => {
                title(ui, "Logiciels", "Le système de base est toujours installé ; cochez ce que vous voulez en plus (aussi possible plus tard, avec Logiciels).");
                let need = self.needed();
                let cap = self.disk.map(|i| self.disks[i].size).unwrap_or(0);
                ui.label(format!("Place prise : {} sur {}", gb(need), gb(cap)));
                if need + (1 << 30) >= cap {
                    ui.colored_label(ui.visuals().error_fg_color, "La carte est trop petite pour ce choix.");
                }
                ui.separator();
                egui::ScrollArea::vertical().show(ui, |ui| {
                    for (cat, list) in self.offered() {
                        egui::CollapsingHeader::new(egui::RichText::new(&cat).strong()).default_open(false).show(ui, |ui| {
                            for e in list {
                                let mut on = self.chosen.contains(&e.name);
                                let t = format!("{} — {}", if e.get("title").is_empty() { &e.name } else { e.get("title") }, e.get("summary"));
                                if ui.checkbox(&mut on, t).changed() {
                                    if on {
                                        self.chosen.insert(e.name.clone());
                                    } else {
                                        self.chosen.remove(&e.name);
                                    }
                                }
                            }
                        });
                    }
                });
            }
            Page::Confirm => {
                let Some(i) = self.disk else { return };
                let d = self.disks[i].clone();
                title(ui, "Prêt à installer", "");
                ui.label(format!("Carte : {}", d.describe()));
                ui.label(format!("Korin OS {} et {} logiciel(s) choisi(s)", self.system_version(), self.chosen.len()));
                ui.label(format!("Compte : {} ({}), appareil : {}", self.st.user, if self.st.admin { "administrateur" } else { "standard" }, self.st.hostname));
                ui.add_space(10.0);
                let warn = ui.visuals().warn_fg_color;
                if d.used() {
                    ui.colored_label(warn, "Cette carte n'est pas vide : tout ce qu'elle contient sera effacé.");
                    #[cfg(windows)]
                    for v in &d.volumes {
                        ui.label(format!("    {}:  {}  ({})", v.letter, if v.label.is_empty() { "sans nom" } else { &v.label }, v.fs));
                    }
                    ui.checkbox(&mut self.confirm1, "Oui, effacer cette carte.");
                    ui.add_enabled_ui(self.confirm1, |ui| {
                        ui.checkbox(&mut self.confirm2, format!("Je confirme encore : ses fichiers ({}) seront perdus.", d.describe()));
                    });
                } else {
                    ui.colored_label(warn, "Tout ce qui est sur cette carte sera effacé.");
                    ui.checkbox(&mut self.confirm1, "Oui, effacer cette carte.");
                    self.confirm2 = self.confirm1;
                }
                ui.add_space(14.0);
                if ui.add_enabled(self.confirm1 && self.confirm2, egui::Button::new(egui::RichText::new("Effacer et installer").strong().size(18.0))).clicked() {
                    self.start();
                }
            }
            Page::Writing => {
                title(ui, "Installation", "Ne retirez pas la carte.");
                ui.label(egui::RichText::new(format!("Étape {} sur 5 : {}", self.step.0, self.step.1)).strong());
                ui.add(egui::ProgressBar::new(self.progress.0).text(self.progress.1.clone()).animate(true));
                ui.separator();
                egui::ScrollArea::vertical().stick_to_bottom(true).show(ui, |ui| {
                    for l in &self.log {
                        ui.label(egui::RichText::new(l).monospace().weak());
                    }
                });
            }
            Page::Done => {
                match &self.result {
                    Some(Ok(())) => {
                        title(ui, "La carte est prête", "");
                        ui.label("Retirez la carte, mettez-la dans le Raspberry Pi, puis allumez-le.");
                    }
                    Some(Err(e)) => {
                        title(ui, "L'installation a échoué", "");
                        ui.colored_label(ui.visuals().error_fg_color, e);
                    }
                    None => {}
                }
                ui.separator();
                egui::ScrollArea::vertical().show(ui, |ui| {
                    for l in &self.log {
                        ui.label(egui::RichText::new(l).monospace().weak());
                    }
                });
                if ui.button("Fermer").clicked() {
                    ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                }
            }
        });
    }
}

fn main() -> eframe::Result<()> {
    #[cfg(windows)]
    if !disk::is_admin() {
        if disk::relaunch_admin() {
            return Ok(());
        }
    }
    let opts = eframe::NativeOptions {
        viewport: egui::ViewportBuilder::default().with_inner_size([760.0, 600.0]).with_min_inner_size([600.0, 480.0]).with_title("Installer Korin OS — Raspberry Pi"),
        ..Default::default()
    };
    eframe::run_native("Installer Korin OS", opts, Box::new(|cc| Ok(Box::new(App::new(cc)))))
}
