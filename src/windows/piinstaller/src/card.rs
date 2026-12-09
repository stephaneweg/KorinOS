//! La carte entière : téléchargement et vérification des paquets (avant de toucher au disque), la table MBR, / en
//! ext4 (partition 2, le reste de la carte), les fichiers des paquets et leurs fiches, les réglages, puis la partition
//! de démarrage en FAT32 (partition 1 : firmware, noyau, modules, config.txt).

use crate::dev::{BlockDev, PartCache};
use crate::ext4::Ext4;
use crate::fat32::{mbr, Fat32, SECTOR};
use crate::pkg::{self, Entry, Index, Repo};
use crate::settings::{self, Settings};
use std::path::{Path, PathBuf};

pub const BOOT_START: u64 = 8192; // secteurs (4 Mio)
pub const BOOT_SECTORS: u64 = 1024 * 1024; // 512 Mio
pub const MIN_BYTES: u64 = 4 << 30; // une carte de 4 Go au moins

/// les modules de démarrage d'une carte ext4 (config.txt) : root.mod remplace list.mod (l'init.txt du paquet)
pub const MODS: &[&str] = &["init.mod", "root.mod", "appkit.mod", "sd.mod", "vfs.mod", "ext4fs.mod", "fatfs.mod"];

pub enum Event {
    /// étape (1 à 5), son texte
    Step(u32, String),
    /// avancement de l'étape (0 à 1), texte
    Progress(f32, String),
    Log(String),
}

pub enum Source {
    /// une carte construite (build/sdroot) et ses fichiers de démarrage (build/pkgboot) : les essais
    Tree { root: PathBuf, boot: PathBuf },
    /// le dépôt (en ligne ou un dossier) : ces paquets et leurs besoins
    Packages { repo: Repo, index: Index, chosen: Vec<String> },
}

/// l'index du dépôt pour ce modèle (« pi4 », « pi5 »), vérifié ; un dossier local sans index-<modèle>.txt : son
/// index.txt (l'ancienne forme, les essais)
pub fn load_index(repo: &Repo, model: &str) -> Result<Index, String> {
    let name = pkg::index_name(pkg::model_or_default(model));
    let (idx, sig) = match repo.fetch(&name, &mut |_, _| {}) {
        Ok(i) => (i, repo.fetch(&name.replace(".txt", ".sig"), &mut |_, _| {})?),
        Err(e) if repo.base.starts_with("http") => return Err(e),
        Err(_) => (repo.fetch("index.txt", &mut |_, _| {})?, repo.fetch("index.sig", &mut |_, _| {})?),
    };
    pkg::verify_index(&idx, &String::from_utf8_lossy(&sig))?;
    let ix = Index::parse(&String::from_utf8_lossy(&idx));
    if ix.repo.get("board").map(|s| s.as_str()) != Some("armpi") {
        return Err("ce dépôt n'est pas celui du Raspberry Pi (board = armpi)".into());
    }
    Ok(ix)
}

fn cache_dir() -> PathBuf {
    let d = std::env::temp_dir().join("korin-pi-installer");
    let _ = std::fs::create_dir_all(&d);
    d
}

/// les archives des paquets, téléchargées et vérifiées (SHA-256 de l'index) avant tout : (entrée, fichier local)
pub fn download(repo: &Repo, list: &[Entry], ev: &mut dyn FnMut(Event)) -> Result<Vec<(Entry, PathBuf)>, String> {
    let total: u64 = list.iter().map(|e| e.get("size").parse::<u64>().unwrap_or(0)).sum();
    let mut done = 0u64;
    let mut out = Vec::new();
    for e in list {
        let file = e.get("file");
        let want = e.get("sha256").to_string();
        let local = cache_dir().join(format!("{}-{}.opk", e.name, e.get("version")));
        let ok = std::fs::read(&local).ok().is_some_and(|d| pkg::sha256_hex(&d) == want);
        if !ok {
            ev(Event::Log(format!("téléchargement : {} {}", e.name, e.get("version"))));
            let base = done;
            let data = repo.fetch(file, &mut |n, _| {
                ev(Event::Progress(if total > 0 { (base + n) as f32 / total as f32 } else { 0.0 }, format!("{} : {} Mo", e.name, n >> 20)));
            })?;
            if pkg::sha256_hex(&data) != want {
                return Err(format!("{} : l'archive téléchargée n'est pas celle de l'index (SHA-256)", e.name));
            }
            std::fs::write(&local, &data).map_err(|er| format!("{} : {er}", local.display()))?;
        }
        done += e.get("size").parse::<u64>().unwrap_or(0);
        ev(Event::Progress(if total > 0 { done as f32 / total as f32 } else { 1.0 }, e.name.clone()));
        out.push((e.clone(), local));
    }
    Ok(out)
}

fn walk(dir: &Path, base: &Path, out: &mut Vec<String>) -> std::io::Result<()> {
    let mut ents: Vec<_> = std::fs::read_dir(dir)?.collect::<Result<_, _>>()?;
    ents.sort_by_key(|e| e.file_name());
    for e in ents {
        let p = e.path();
        if e.file_type()?.is_dir() {
            walk(&p, base, out)?;
        } else {
            out.push(p.strip_prefix(base).unwrap().to_string_lossy().replace('\\', "/"));
        }
    }
    Ok(())
}

fn now_secs() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0)
}

/// écrire la carte. Le disque doit déjà être ouvert en écriture exclusive (disk.rs) ; tout y est effacé.
pub fn write(dev: &mut dyn BlockDev, src: Source, st: &Settings, ev: &mut dyn FnMut(Event)) -> Result<(), String> {
    let size = dev.size();
    if size < MIN_BYTES {
        return Err(format!("carte trop petite : {} Mo (4 Go au moins)", size >> 20));
    }
    let errs = st.check();
    if !errs.is_empty() {
        return Err(errs.join("\n"));
    }
    // 1. les paquets, avant de toucher à la carte
    ev(Event::Step(1, "Télécharger le système et les logiciels".into()));
    let pkgs: Vec<(Entry, PathBuf)> = match &src {
        Source::Packages { repo, index, chosen } => {
            let list = index.closure(chosen)?;
            ev(Event::Log(format!("{} paquets : {}", list.len(), list.iter().map(|e| e.name.as_str()).collect::<Vec<_>>().join(" "))));
            download(repo, &list, ev)?
        }
        Source::Tree { .. } => Vec::new(),
    };

    // 2. les partitions
    ev(Event::Step(2, "Préparer la carte".into()));
    let sectors = size / SECTOR;
    let root_start = BOOT_START + BOOT_SECTORS;
    let root_sectors = ((sectors - root_start) / 2048) * 2048; // (des Mio entiers)
    let mut sig = [0u8; 4];
    getrandom::getrandom(&mut sig).map_err(|e| e.to_string())?;
    let sig = u32::from_le_bytes(sig);
    let mut head = vec![0u8; 1 << 20]; // le premier Mio : la table, le reste à zéro
    head[..512].copy_from_slice(&mbr((BOOT_START, BOOT_SECTORS), (root_start, root_sectors), sig));
    dev.write_at(0, &head).map_err(|e| format!("écriture de la table des partitions : {e}"))?;
    // les débuts des deux partitions à zéro (une ancienne signature ne doit pas être prise pour la nouvelle)
    let zero = vec![0u8; 1 << 20];
    dev.write_at(BOOT_START * SECTOR, &zero).map_err(|e| e.to_string())?;
    dev.write_at(root_start * SECTOR, &zero).map_err(|e| e.to_string())?;
    ev(Event::Log(format!(
        "partitions : KORINBOOT {} Mo (FAT32), KORIN OS {} Mo (ext4)",
        BOOT_SECTORS * SECTOR >> 20,
        root_sectors * SECTOR >> 20
    )));

    // 3. / en ext4 : les fichiers
    ev(Event::Step(3, "Installer le système".into()));
    let mut fat = Fat32::new();
    let root_mod_src: Option<String>;
    {
        let cache = PartCache::new(&mut *dev, root_start * SECTOR, root_sectors * SECTOR);
        let mut fs = Ext4::format(cache, "KORIN OS").map_err(|e| e.to_string())?;
        match &src {
            Source::Tree { root, boot } => {
                let mut files = Vec::new();
                walk(root, root, &mut files).map_err(|e| format!("{} : {e}", root.display()))?;
                let n = files.len();
                for (i, f) in files.iter().enumerate() {
                    let data = std::fs::read(root.join(f)).map_err(|e| format!("{f} : {e}"))?;
                    fs.file(f, &data).map_err(|e| e.to_string())?;
                    if i % 64 == 0 {
                        ev(Event::Progress(i as f32 / n as f32, f.clone()));
                    }
                }
                let mut bf = Vec::new();
                walk(boot, boot, &mut bf).map_err(|e| format!("{} : {e}", boot.display()))?;
                for f in bf {
                    fat.add(&f, std::fs::read(boot.join(&f)).map_err(|e| format!("{f} : {e}"))?);
                }
            }
            Source::Packages { .. } => {
                let n = pkgs.len();
                for (i, (e, local)) in pkgs.iter().enumerate() {
                    ev(Event::Progress(i as f32 / n as f32, format!("{} {}", e.name, e.get("version"))));
                    let data = std::fs::read(local).map_err(|er| format!("{} : {er}", local.display()))?;
                    let opk = pkg::read_opk(&data).map_err(|er| format!("{} : {er}", e.name))?;
                    let boot = opk.manifest.get("boot").cloned().unwrap_or_default();
                    let mut hashes = Vec::new();
                    for (f, d) in &opk.files {
                        hashes.push((f.clone(), pkg::sha256_hex(d)));
                        if pkg::in_patterns(f, &boot) {
                            fat.add(f, d.clone());
                        } else {
                            fs.file(f, d).map_err(|er| er.to_string())?;
                        }
                    }
                    let db = pkg::db_entry(&opk.manifest, &hashes);
                    fs.file(&format!("var/pkg/db/{}.ini", e.name), db.as_bytes()).map_err(|er| er.to_string())?;
                    ev(Event::Log(format!("{} {} : {} fichiers", e.name, e.get("version"), opk.files.len())));
                }
            }
        }

        // 4. les réglages et ce qui fait de / une racine ext4
        ev(Event::Step(4, "Régler le système".into()));
        let rd = |fs: &mut Ext4, p: &str| fs.read(p).map(|v| String::from_utf8_lossy(&v).into_owned()).unwrap_or_default();
        let init = settings::init_txt(&rd(&mut fs, "etc/init.txt"));
        fs.file("etc/init.txt", init.as_bytes()).map_err(|e| e.to_string())?;
        root_mod_src = Some(init);
        let irf = settings::initramfs_txt(&rd(&mut fs, "etc/initramfs.txt"));
        fs.file("etc/initramfs.txt", irf.as_bytes()).map_err(|e| e.to_string())?;
        let mounts = settings::mounts_txt(&rd(&mut fs, "etc/mounts.txt"));
        fs.file("etc/mounts.txt", mounts.as_bytes()).map_err(|e| e.to_string())?;
        let sys_ini = rd(&mut fs, "etc/system.ini");
        for (p, c) in settings::files(st, &sys_ini) {
            fs.file(&p, c.as_bytes()).map_err(|e| e.to_string())?;
        }
        for d in settings::home_dirs(st) {
            fs.mkdirs(&d).map_err(|e| e.to_string())?;
        }
        ev(Event::Log(format!("compte {} ({}), appareil {}, clavier {}, langue {}", st.user, if st.admin { "administre" } else { "standard" }, st.hostname, st.keyb, st.lang)));
        let written = fs.finish().map_err(|e| e.to_string())?;
        ev(Event::Log(format!("ext4 : {} Mo écrits", written >> 20)));
    }

    // 5. la partition de démarrage
    ev(Event::Step(5, "Rendre la carte démarrable".into()));
    let init = root_mod_src.unwrap_or_default();
    fat.add("root.mod", settings::module("init.txt", init.as_bytes()));
    for m in MODS {
        if !fat.has(m) {
            return Err(format!("le système n'a pas le module de démarrage {m} (une version trop ancienne ?)"));
        }
    }
    let cfg = String::from_utf8_lossy(fat.get("config.txt").ok_or("le système n'a pas de config.txt")?).into_owned();
    fat.add("config.txt", settings::config_txt(&cfg, MODS).into_bytes());
    let img = fat.image(BOOT_SECTORS, "KORINBOOT", sig ^ (now_secs() as u32)).map_err(|e| e.to_string())?;
    dev.write_at(BOOT_START * SECTOR, &img).map_err(|e| format!("partition de démarrage : {e}"))?;
    dev.flush().map_err(|e| format!("fin de l'écriture : {e}"))?;
    ev(Event::Log(format!("démarrage : {} Mo écrits", img.len() >> 20)));
    ev(Event::Progress(1.0, "Terminé".into()));
    Ok(())
}
