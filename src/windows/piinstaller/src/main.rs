//! Installer Korin OS, depuis Windows (docs/etude/INSTALLATEUR-PI.md) : d'abord l'appareil. Raspberry Pi : une fenêtre
//! en étapes, la carte, les réglages, les logiciels, la confirmation (deux fois pour une carte qui a déjà quelque
//! chose), puis l'écriture (card.rs). PC : la clé USB, la confirmation, puis l'image de la clé d'installation écrite
//! telle quelle et relue (pckey.rs). L'écriture se fait dans un thread à part.
#![cfg_attr(windows, windows_subsystem = "windows")]

use eframe::egui;
use korin_pi_installer::card::{self, Event, Source};
use korin_pi_installer::pckey::{self, KeyInfo};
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
        pub bus: &'static str,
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
        if std::env::var("KORIN_PI_REFUSED").is_ok() {
            return Vec::new();
        }
        vec![Disk { number: 9, size: 8 << 30, bus: "USB" }]
    }
    pub fn refused() -> Vec<(u32, String)> {
        match std::env::var("KORIN_PI_REFUSED") {
            Ok(r) => vec![(1, r)],
            Err(_) => Vec::new(),
        }
    }
}
#[cfg(not(windows))]
use disk::Disk;

#[derive(PartialEq, Clone, Copy)]
enum Target {
    Pc,
    Pi,
}

#[derive(PartialEq, Clone, Copy)]
enum Page {
    Choice,
    PcKey,
    Welcome,
    Card,
    Settings,
    Software,
    Confirm,
    Writing,
    Done,
}

enum Msg {
    /// l'index d'un modèle du Pi (« pi4 », « pi5 »)
    Index(String, Result<Index, String>),
    Key(Result<KeyInfo, String>),
    Ev(Event),
    End(Result<(), String>),
}

struct App {
    page: Page,
    target: Target,
    key: Option<KeyInfo>,
    key_err: Option<String>,
    rx: mpsc::Receiver<Msg>,
    tx: mpsc::Sender<Msg>,
    index: Option<Index>,
    index_err: Option<String>,
    disks: Vec<Disk>,
    refused: Vec<(u32, String)>,
    disk: Option<usize>,
    st: Settings,
    pw2: String,
    /// les réseaux Wi-Fi connus de Windows (lus à la première ouverture des réglages)
    known_wifi: Option<Vec<korin_pi_installer::wlan::KnownWifi>>,
    chosen: BTreeSet<String>,
    /// le filtre de la page Logiciels (nom, titre, résumé)
    filter: String,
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
        load_index(&tx, "pi4");
        let t = tx.clone();
        std::thread::spawn(move || {
            let _ = t.send(Msg::Key(pckey::load(&Repo::new(&repo_base()))));
        });
        // (KORIN_PI_PAGE : ouvrir une page, le disque 1 choisi ; les captures des essais)
        let (page, target) = match std::env::var("KORIN_PI_PAGE").as_deref() {
            Ok("welcome") => (Page::Welcome, Target::Pi),
            Ok("card") => (Page::Card, Target::Pi),
            Ok("settings") => (Page::Settings, Target::Pi),
            Ok("software") => (Page::Software, Target::Pi),
            Ok("confirm") => (Page::Confirm, Target::Pi),
            Ok("pckey") => (Page::PcKey, Target::Pc),
            Ok("pcconfirm") => (Page::Confirm, Target::Pc),
            _ => (Page::Choice, Target::Pi),
        };
        let disks = disk::list();
        let disk = if !matches!(page, Page::Choice | Page::Welcome) && !disks.is_empty() { Some(0) } else { None };
        App {
            page,
            target,
            key: None,
            key_err: None,
            rx,
            tx,
            index: None,
            index_err: None,
            disks,
            refused: disk::refused(),
            disk,
            st: Settings::default(),
            pw2: String::new(),
            known_wifi: None,
            chosen: BTreeSet::new(),
            filter: std::env::var("KORIN_PI_FILTER").unwrap_or_default(), // (KORIN_PI_FILTER : les captures des essais)
            confirm1: false,
            confirm2: false,
            step: (0, String::new()),
            progress: (0.0, String::new()),
            log: Vec::new(),
            result: None,
        }
    }

    /// le modèle du Pi : son index (rechargé s'il change ; les choix gardés)
    fn set_model(&mut self, model: &str) {
        if self.st.model == model {
            return;
        }
        self.st.model = model.to_string();
        self.index = None;
        self.index_err = None;
        load_index(&self.tx, model);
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
        // (l'ordre de l'alphabet : « Émulateurs » avec les E, pas après « Système »)
        let mut v: Vec<_> = cats.into_iter().collect();
        v.sort_by_key(|(c, _)| fold(c));
        v
    }

    /// la place prise par le système et les logiciels choisis (octets installés)
    fn needed(&self) -> u64 {
        let Some(ix) = &self.index else { return 0 };
        let chosen: Vec<String> = self.chosen.iter().cloned().collect();
        ix.closure(&chosen).map(|l| l.iter().map(|e| e.get("installed").parse::<u64>().unwrap_or(0)).sum()).unwrap_or(0)
    }

    /// la clé du PC : l'image de la fiche signée, écrite telle quelle puis relue
    fn start_pc(&mut self) {
        let Some(i) = self.disk else { return };
        let d = self.disks[i].clone();
        let Some(info) = self.key.clone() else { return };
        let tx = self.tx.clone();
        self.page = Page::Writing;
        self.log.clear();
        std::thread::spawn(move || {
            let r = (|| -> Result<(), String> {
                #[cfg(windows)]
                let mut dev = disk::open_removable(d.number)?;
                #[cfg(not(windows))]
                let mut dev = korin_pi_installer::dev::FileDev::create(&std::env::var("KORIN_PI_IMAGE").unwrap_or_else(|_| "cle.img".into()), d.size)
                    .map_err(|e| e.to_string())?;
                pckey::write(&mut dev, &Repo::new(&repo_base()), &info, None, &mut |e| {
                    let _ = tx.send(Msg::Ev(e));
                })
            })();
            let _ = tx.send(Msg::End(r));
        });
    }

    /// les disques proposés : pour le PC, les clés USB seulement (le firmware démarre une clé)
    /// relire les disques (et ceux qui ne sont pas proposés, avec la raison)
    fn rescan(&mut self) {
        self.disks = disk::list();
        self.refused = disk::refused();
        self.disk = None;
    }

    /// quand rien n'est proposé : les disques que Windows voit, et pourquoi ils ne le sont pas
    fn refused_ui(&self, ui: &mut egui::Ui) {
        let mut all = self.refused.clone();
        if self.target == Target::Pc {
            all.extend(self.disks.iter().filter(|d| d.bus != "USB").map(|d| (d.number, format!("{} : pas sur l'USB", d.describe()))));
        }
        if all.is_empty() {
            return;
        }
        egui::CollapsingHeader::new(format!("Disques vus mais pas proposés ({})", all.len())).default_open(true).show(ui, |ui| {
            for (n, why) in &all {
                ui.label(egui::RichText::new(format!("Disque {n} : {why}")).weak());
            }
        });
    }

    fn shown(&self) -> Vec<(usize, Disk)> {
        self.disks.iter().cloned().enumerate().filter(|(_, d)| self.target == Target::Pi || d.bus == "USB").collect()
    }

    fn noun(&self) -> &'static str {
        if self.target == Target::Pc {
            "clé"
        } else {
            "carte"
        }
    }

    fn start(&mut self) {
        if self.target == Target::Pc {
            return self.start_pc();
        }
        let Some(i) = self.disk else { return };
        let d = self.disks[i].clone();
        let Some(ix) = self.index.clone() else { return };	// (gardé : Réessayer)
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

/// l'index du dépôt pour ce modèle, lu dans un thread (Msg::Index)
fn load_index(tx: &mpsc::Sender<Msg>, model: &str) {
    let t = tx.clone();
    let m = model.to_string();
    std::thread::spawn(move || {
        let r = card::load_index(&Repo::new(&repo_base()), &m);
        let _ = t.send(Msg::Index(m, r));
    });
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

/// une clé de tri sans accents ni majuscules
fn fold(s: &str) -> String {
    s.to_lowercase()
        .chars()
        .map(|c| match c {
            'à' | 'â' | 'ä' => 'a',
            'é' | 'è' | 'ê' | 'ë' => 'e',
            'î' | 'ï' => 'i',
            'ô' | 'ö' => 'o',
            'ù' | 'û' | 'ü' => 'u',
            'ç' => 'c',
            c => c,
        })
        .collect()
}

fn mb(b: u64) -> String {
    if b >= 1_000_000_000 {
        gb(b)
    } else if b >= 1_000_000 {
        format!("{} Mo", (b + 500_000) / 1_000_000)
    } else {
        format!("{} Ko", (b + 999) / 1000)
    }
}

impl eframe::App for App {
    fn ui(&mut self, ui: &mut egui::Ui, _frame: &mut eframe::Frame) {
        let ctx = ui.ctx().clone();
        while let Ok(m) = self.rx.try_recv() {
            match m {
                Msg::Index(m, r) if m == self.st.model => match r {
                    Ok(i) => self.index = Some(i),
                    Err(e) => self.index_err = Some(e),
                },
                Msg::Index(..) => {}
                Msg::Key(Ok(k)) => self.key = Some(k),
                Msg::Key(Err(e)) => self.key_err = Some(e),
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
        if self.page == Page::Writing || self.index.is_none() || self.key.is_none() {
            ctx.request_repaint_after(std::time::Duration::from_millis(150));
        }

        // la barre du bas : Précédent, Suivant
        if !matches!(self.page, Page::Choice | Page::Writing | Page::Done) {
            egui::Panel::bottom("nav").show(ui, |ui| {
                ui.add_space(6.0);
                ui.horizontal(|ui| {
                    let prev = match self.page {
                        Page::Welcome | Page::PcKey => Some(Page::Choice),
                        Page::Confirm if self.target == Target::Pc => Some(Page::PcKey),
                        Page::Card => Some(Page::Welcome),
                        Page::Settings => Some(Page::Card),
                        Page::Software => Some(Page::Settings),
                        Page::Confirm => Some(Page::Software),
                        _ => None,
                    };
                    if let Some(p) = prev {
                        if ui.button("‹  Précédent").clicked() {
                            if p == Page::Choice {
                                self.disk = None;
                            }
                            self.page = p;
                            self.confirm1 = false;
                            self.confirm2 = false;
                        }
                    }
                    ui.with_layout(egui::Layout::right_to_left(egui::Align::Center), |ui| {
                        let (label, next, ok) = match self.page {
                            Page::Welcome => ("Commencer  ›", Page::Card, self.index.is_some()),
                            Page::PcKey => {
                                let fits = match (self.disk, &self.key) {
                                    (Some(i), Some(k)) => self.disks[i].size >= k.image_size && (self.disks[i].bus == "USB"),
                                    _ => false,
                                };
                                ("Suivant  ›", Page::Confirm, fits)
                            }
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
            Page::Choice => {
                title(ui, "Installer Korin OS", "Pour quel appareil ?");
                let w = ui.available_width().min(560.0);
                // (un gros bouton : le titre en gras, puis le texte, sur toute la largeur)
                let big = |ui: &mut egui::Ui, head: &str, text: &str| {
                    let mut job = egui::text::LayoutJob::default();
                    let strong = ui.visuals().strong_text_color();
                    let normal = ui.visuals().text_color();
                    job.append(head, 0.0, egui::TextFormat { font_id: egui::FontId::proportional(19.0), color: strong, ..Default::default() });
                    job.append("\n", 0.0, egui::TextFormat::default());
                    job.append(text, 0.0, egui::TextFormat { font_id: egui::FontId::proportional(14.5), color: normal, ..Default::default() });
                    job.wrap.max_width = w - 28.0;
                    job.halign = egui::Align::LEFT;
                    ui.add_sized([w, 92.0], egui::Button::new(job)).clicked()
                };
                if big(ui, "Un PC", "Une clé USB d'installation : branchée sur le PC, elle démarre Korin et l'installe sur son disque, à côté de Windows ou à sa place.") {
                    self.target = Target::Pc;
                    self.rescan();
                    self.page = Page::PcKey;
                }
                for (model, head) in [("pi4", "Un Raspberry Pi 4"), ("pi5", "Un Raspberry Pi 5")] {
                    ui.add_space(8.0);
                    if big(ui, head, "La carte microSD : le système, vos réglages et les logiciels choisis, prêts à démarrer.") {
                        self.target = Target::Pi;
                        self.set_model(model);
                        self.rescan();
                        self.page = Page::Welcome;
                    }
                }
            }
            Page::PcKey => {
                title(ui, "La clé USB", "Seules les clés USB sont proposées ; jamais le disque de Windows. Tout ce qui est sur la clé sera effacé.");
                match (&self.key, &self.key_err) {
                    (Some(k), _) => {
                        ui.label(format!("Image vérifiée : Korin OS {} pour PC — {} Mo sur la clé ({} Mo à télécharger).", k.version, k.image_size >> 20, k.size >> 20));
                    }
                    (None, Some(e)) => {
                        ui.colored_label(ui.visuals().error_fg_color, format!("La fiche de la clé ne se lit pas : {e}"));
                        if ui.button("Réessayer").clicked() {
                            self.key_err = None;
                            let t = self.tx.clone();
                            std::thread::spawn(move || {
                                let _ = t.send(Msg::Key(pckey::load(&Repo::new(&repo_base()))));
                            });
                        }
                    }
                    _ => {
                        ui.horizontal(|ui| {
                            ui.spinner();
                            ui.label("Lecture de la fiche de la clé…");
                        });
                    }
                }
                ui.add_space(6.0);
                if ui.button("Actualiser").clicked() {
                    self.rescan();
                }
                ui.add_space(6.0);
                let shown = self.shown();
                if shown.is_empty() {
                    ui.label("Aucune clé USB trouvée. Branchez la clé, puis Actualiser.");
                    self.refused_ui(ui);
                }
                let need = self.key.as_ref().map(|k| k.image_size).unwrap_or(0);
                for (i, d) in shown {
                    let small = d.size < need;
                    let mut t = d.describe();
                    if small {
                        t += &format!(" — trop petite ({} Mo au moins)", need >> 20);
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
            Page::Welcome => {
                title(ui, "Installer Korin OS", if self.st.model == "pi5" { "sur une carte SD pour Raspberry Pi 5" } else { "sur une carte SD pour Raspberry Pi 4" });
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
                            load_index(&self.tx, &self.st.model);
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
                    self.rescan();
                }
                ui.add_space(6.0);
                if self.disks.is_empty() {
                    ui.label("Aucune carte trouvée. Mettez la carte SD dans le lecteur, puis Actualiser.");
                    self.refused_ui(ui);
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
                        // un réseau que Windows connaît : son nom et sa clé copiés (demande de l'utilisateur, 09/12)
                        let known = self.known_wifi.get_or_insert_with(korin_pi_installer::wlan::known);
                        if !known.is_empty() {
                            ui.label("Réseau de ce PC");
                            let mut pick: Option<korin_pi_installer::wlan::KnownWifi> = None;
                            egui::ComboBox::from_id_salt("known_wifi").selected_text("Copier un réseau connu de Windows…").width(280.0).show_ui(ui, |ui| {
                                for w in known.iter() {
                                    match w.usable() {
                                        Ok(()) => {
                                            if ui.selectable_label(self.st.wifi_ssid == w.ssid, &w.ssid).clicked() {
                                                pick = Some(w.clone());
                                            }
                                        }
                                        Err(why) => {
                                            ui.add_enabled(false, egui::Button::selectable(false, format!("{}  ({why})", w.ssid)));
                                        }
                                    }
                                }
                            });
                            if let Some(w) = pick {
                                self.st.wifi_ssid = w.ssid;
                                self.st.wifi_key = w.key;
                            }
                            ui.end_row();
                        }
                        ui.label("Wi-Fi (facultatif)");
                        ui.add(egui::TextEdit::singleline(&mut self.st.wifi_ssid).hint_text("nom du réseau"));
                        ui.end_row();
                        ui.label("Clé du Wi-Fi");
                        ui.add(egui::TextEdit::singleline(&mut self.st.wifi_key).password(true));
                        ui.end_row();
                        ui.label("Pays du Wi-Fi (le 5 GHz en dépend)");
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
                let offered = self.offered();
                let total: usize = offered.iter().map(|(_, l)| l.len()).sum();
                ui.horizontal(|ui| {
                    ui.label(format!("{} logiciel(s) choisi(s) sur {total} — place prise : {} sur {}", self.chosen.len(), gb(need), gb(cap)));
                });
                if need + (1 << 30) >= cap {
                    ui.colored_label(ui.visuals().error_fg_color, "La carte est trop petite pour ce choix.");
                }
                // tout choisir, ne rien choisir, filtrer
                ui.horizontal(|ui| {
                    if ui.button("Tout sélectionner").clicked() {
                        for (_, l) in &offered {
                            for e in l {
                                self.chosen.insert(e.name.clone());
                            }
                        }
                    }
                    if ui.button("Tout désélectionner").clicked() {
                        self.chosen.clear();
                    }
                    ui.separator();
                    ui.label("Filtrer :");
                    ui.add(egui::TextEdit::singleline(&mut self.filter).hint_text("nom ou description").desired_width(220.0));
                    if !self.filter.is_empty() && ui.small_button("Effacer").clicked() {
                        self.filter.clear();
                    }
                });
                ui.separator();
                let f = self.filter.to_lowercase();
                let shown = |e: &korin_pi_installer::pkg::Entry| {
                    f.is_empty()
                        || e.name.to_lowercase().contains(&f)
                        || e.get("title").to_lowercase().contains(&f)
                        || e.get("summary").to_lowercase().contains(&f)
                };
                egui::ScrollArea::vertical().auto_shrink([false, false]).show(ui, |ui| {
                    for (cat, list) in &offered {
                        let list: Vec<_> = list.iter().filter(|e| shown(e)).collect();
                        if list.is_empty() {
                            continue;
                        }
                        let on = list.iter().filter(|e| self.chosen.contains(&e.name)).count();
                        let size: u64 = list.iter().filter(|e| self.chosen.contains(&e.name)).map(|e| e.get("installed").parse::<u64>().unwrap_or(0)).sum();
                        let id = ui.make_persistent_id(("cat", cat.as_str()));
                        let open = !f.is_empty();
                        let mut state = egui::collapsing_header::CollapsingState::load_with_default_open(ui.ctx(), id, false);
                        if open {
                            state.set_open(true);
                        }
                        state
                            .show_header(ui, |ui| {
                                // la case de la catégorie : cochée (tout), vide (rien), à moitié (une partie)
                                let mut all = on == list.len();
                                let r = ui.add(egui::Checkbox::new(&mut all, egui::RichText::new(cat).strong()).indeterminate(on > 0 && on < list.len()));
                                if r.changed() {
                                    for e in &list {
                                        if all {
                                            self.chosen.insert(e.name.clone());
                                        } else {
                                            self.chosen.remove(&e.name);
                                        }
                                    }
                                }
                                ui.label(egui::RichText::new(format!("{on} / {}{}", list.len(), if size > 0 { format!(" — {}", mb(size)) } else { String::new() })).weak());
                                if ui.small_button("Tout").on_hover_text("Tout sélectionner dans cette catégorie").clicked() {
                                    for e in &list {
                                        self.chosen.insert(e.name.clone());
                                    }
                                }
                                if ui.small_button("Aucun").on_hover_text("Tout désélectionner dans cette catégorie").clicked() {
                                    for e in &list {
                                        self.chosen.remove(&e.name);
                                    }
                                }
                            })
                            .body(|ui| {
                                for e in &list {
                                    let mut on = self.chosen.contains(&e.name);
                                    let name = if e.get("title").is_empty() { e.name.as_str() } else { e.get("title") };
                                    let sz = e.get("installed").parse::<u64>().unwrap_or(0);
                                    let mut job = egui::text::LayoutJob::default();
                                    let strong = ui.visuals().strong_text_color();
                                    let weak = ui.visuals().weak_text_color();
                                    let body = egui::TextStyle::Body.resolve(ui.style());
                                    job.append(name, 0.0, egui::TextFormat { font_id: body.clone(), color: strong, ..Default::default() });
                                    job.append(&format!("  {}", mb(sz)), 0.0, egui::TextFormat { font_id: body.clone(), color: weak, ..Default::default() });
                                    if !e.get("summary").is_empty() {
                                        job.append(&format!("\n{}", e.get("summary")), 0.0, egui::TextFormat { font_id: egui::FontId::proportional(body.size * 0.9), color: ui.visuals().text_color(), ..Default::default() });
                                    }
                                    job.wrap.max_width = ui.available_width() - 30.0;
                                    if ui.checkbox(&mut on, job).changed() {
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
                let n = self.noun();
                if self.target == Target::Pc {
                    title(ui, "Prêt à écrire la clé", "");
                    ui.label(format!("Clé : {}", d.describe()));
                    if let Some(k) = &self.key {
                        ui.label(format!("La clé d'installation de Korin OS {} pour PC ({} Mo à télécharger, vérifiés avant d'écrire)", k.version, k.size >> 20));
                    }
                } else {
                    title(ui, "Prêt à installer", "");
                    ui.label(format!("Carte : {}", d.describe()));
                    ui.label(format!("Korin OS {} et {} logiciel(s) choisi(s)", self.system_version(), self.chosen.len()));
                    ui.label(format!("Compte : {} ({}), appareil : {}", self.st.user, if self.st.admin { "administrateur" } else { "standard" }, self.st.hostname));
                }
                ui.add_space(10.0);
                let warn = ui.visuals().warn_fg_color;
                if d.used() {
                    ui.colored_label(warn, format!("Cette {n} n'est pas vide : tout ce qu'elle contient sera effacé."));
                    #[cfg(windows)]
                    for v in &d.volumes {
                        ui.label(format!("    {}:  {}  ({})", v.letter, if v.label.is_empty() { "sans nom" } else { &v.label }, v.fs));
                    }
                    ui.checkbox(&mut self.confirm1, format!("Oui, effacer cette {n}."));
                    ui.add_enabled_ui(self.confirm1, |ui| {
                        ui.checkbox(&mut self.confirm2, format!("Je confirme encore : ses fichiers ({}) seront perdus.", d.describe()));
                    });
                } else {
                    ui.colored_label(warn, format!("Tout ce qui est sur cette {n} sera effacé."));
                    ui.checkbox(&mut self.confirm1, format!("Oui, effacer cette {n}."));
                    self.confirm2 = self.confirm1;
                }
                ui.add_space(14.0);
                let go = if self.target == Target::Pc { "Effacer et écrire la clé" } else { "Effacer et installer" };
                if ui.add_enabled(self.confirm1 && self.confirm2, egui::Button::new(egui::RichText::new(go).strong().size(18.0))).clicked() {
                    self.start();
                }
            }
            Page::Writing => {
                let steps = if self.target == Target::Pc { pckey::STEPS } else { 5 };
                title(ui, if self.target == Target::Pc { "Écriture de la clé" } else { "Installation" }, &format!("Ne retirez pas la {}.", self.noun()));
                ui.label(egui::RichText::new(format!("Étape {} sur {} : {}", self.step.0, steps, self.step.1)).strong());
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
                    Some(Ok(())) if self.target == Target::Pc => {
                        title(ui, "La clé est prête", "");
                        ui.label("Retirez la clé et branchez-la sur le PC à installer. Démarrez-le sur la clé (Secure Boot désactivé ; F9 ouvre le menu de démarrage des portables HP), puis suivez l'installateur de Korin.");
                    }
                    Some(Ok(())) => {
                        title(ui, "La carte est prête", "");
                        ui.label("Retirez la carte, mettez-la dans le Raspberry Pi, puis allumez-le.");
                    }
                    Some(Err(e)) => {
                        title(ui, if self.target == Target::Pc { "L'écriture de la clé a échoué" } else { "L'installation a échoué" }, "");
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
                ui.horizontal(|ui| {
                    // (après un échec : la même carte, la même configuration ; une autre carte : Choisir…)
                    if matches!(self.result, Some(Err(_))) {
                        if ui.button(egui::RichText::new("Réessayer").strong()).clicked() {
                            self.result = None;
                            self.step = (0, String::new());
                            self.progress = (0.0, String::new());
                            self.start();
                        }
                        if ui.button(format!("Choisir une autre {}", self.noun())).clicked() {
                            self.result = None;
                            self.confirm1 = false;
                            self.confirm2 = false;
                            self.rescan();
                            self.page = if self.target == Target::Pc { Page::PcKey } else { Page::Card };
                        }
                    }
                    if ui.button("Fermer").clicked() {
                        ctx.send_viewport_cmd(egui::ViewportCommand::Close);
                    }
                });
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
        viewport: egui::ViewportBuilder::default().with_inner_size([760.0, 600.0]).with_min_inner_size([600.0, 480.0]).with_title("Installer Korin OS"),
        ..Default::default()
    };
    eframe::run_native("Installer Korin OS", opts, Box::new(|cc| Ok(Box::new(App::new(cc)))))
}
