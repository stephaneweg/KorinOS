//! La clé USB d'installation du PC : la fiche signée du dépôt PC (pc/installkey.txt et .sig, tools/pc/keyinfo.py),
//! le zip de la Release téléchargé et vérifié (SHA-256), puis son image écrite telle quelle sur la clé et relue.

use crate::card::Event;
use crate::dev::BlockDev;
use crate::pkg::{self, Repo};
use sha2::{Digest, Sha256};
use std::io::Read;
use std::path::PathBuf;

pub const INFO: &str = "pc/installkey.txt";
pub const SIG: &str = "pc/installkey.sig";
const CHUNK: usize = 4 << 20; // (un multiple de 4096 : un disque brut de Windows veut des secteurs entiers)
pub const STEPS: u32 = 3;

#[derive(Clone, Debug)]
pub struct KeyInfo {
    pub version: String,
    pub file: String,
    pub size: u64,
    pub sha256: String,
    pub image: String,
    pub image_size: u64,
    pub image_sha256: String,
}

/// la fiche de la clé, vérifiée avec la clé des paquets
pub fn load(repo: &Repo) -> Result<KeyInfo, String> {
    let txt = repo.fetch(INFO, &mut |_, _| {})?;
    let sig = repo.fetch(SIG, &mut |_, _| {})?;
    pkg::verify_sig(&txt, &String::from_utf8_lossy(&sig), "la fiche de la clé")?;
    let text = String::from_utf8_lossy(&txt);
    let secs = pkg::parse_ini(&text);
    let s = secs.iter().find(|(n, _)| n == "installkey").map(|(_, s)| s).ok_or("la fiche de la clé n'a pas de [installkey]")?;
    let g = |k: &str| s.get(k).cloned().unwrap_or_default();
    let num = |k: &str| g(k).parse::<u64>().map_err(|_| format!("la fiche de la clé : {k} illisible"));
    Ok(KeyInfo {
        version: g("version"),
        file: g("file"),
        size: num("size")?,
        sha256: g("sha256"),
        image: g("image"),
        image_size: num("image_size")?,
        image_sha256: g("image_sha256"),
    })
}

fn cache_file(info: &KeyInfo) -> PathBuf {
    let d = std::env::temp_dir().join("korin-installer");
    let _ = std::fs::create_dir_all(&d);
    d.join(format!("KorinInstallKey-pc-{}.zip", info.version))
}

/// le zip : déjà là (cache, ou `local` pour les essais) s'il a le bon SHA-256, sinon téléchargé
fn get_zip(repo: &Repo, info: &KeyInfo, local: Option<PathBuf>, ev: &mut dyn FnMut(Event)) -> Result<Vec<u8>, String> {
    let path = local.unwrap_or_else(|| cache_file(info));
    if let Ok(d) = std::fs::read(&path) {
        if pkg::sha256_hex(&d) == info.sha256 {
            ev(Event::Log(format!("image déjà téléchargée : {}", path.display())));
            return Ok(d);
        }
    }
    ev(Event::Log(format!("téléchargement : {}", info.file)));
    let total = info.size;
    let data = repo.fetch(&info.file, &mut |n, _| {
        ev(Event::Progress(if total > 0 { n as f32 / total as f32 } else { 0.0 }, format!("{} Mo sur {}", n >> 20, total >> 20)));
    })?;
    if data.len() as u64 != info.size || pkg::sha256_hex(&data) != info.sha256 {
        return Err("le fichier téléchargé n'est pas celui de la fiche signée (taille ou SHA-256) : rien n'est écrit".into());
    }
    let _ = std::fs::write(cache_file(info), &data);
    Ok(data)
}

/// lire jusqu'à remplir buf (ou la fin) : le nombre d'octets lus
fn fill(r: &mut dyn Read, buf: &mut [u8]) -> Result<usize, String> {
    let mut n = 0;
    while n < buf.len() {
        let k = r.read(&mut buf[n..]).map_err(|e| format!("lecture de l'image : {e}"))?;
        if k == 0 {
            break;
        }
        n += k;
    }
    Ok(n)
}

/// la clé entière : téléchargement et vérifications avant de toucher au disque, l'image, puis sa relecture
pub fn write(dev: &mut dyn BlockDev, repo: &Repo, info: &KeyInfo, local: Option<PathBuf>, ev: &mut dyn FnMut(Event)) -> Result<(), String> {
    if dev.size() < info.image_size {
        return Err(format!("la clé est trop petite : {} Mo pour une image de {} Mo", dev.size() >> 20, info.image_size >> 20));
    }
    ev(Event::Step(1, "Télécharger l'image de la clé".into()));
    let data = get_zip(repo, info, local, ev)?;
    let mut z = zip::ZipArchive::new(std::io::Cursor::new(data)).map_err(|e| format!("zip : {e}"))?;
    {
        let e = z.by_name(&info.image).map_err(|_| format!("{} absente du zip", info.image))?;
        if e.size() != info.image_size {
            return Err("l'image du zip n'a pas la taille de la fiche signée".into());
        }
    }

    ev(Event::Step(2, "Écrire la clé".into()));
    // (la fin de la clé d'abord : une ancienne GPT de secours n'y reste pas)
    let end = (dev.size() & !4095).saturating_sub(1 << 20);
    if end >= info.image_size {
        dev.write_at(end, &vec![0u8; 1 << 20]).map_err(|e| format!("écriture : {e}"))?;
    }
    let mut r = z.by_name(&info.image).map_err(|e| format!("zip : {e}"))?;
    let mut buf = vec![0u8; CHUNK];
    let mut h = Sha256::new();
    let mut off = 0u64;
    loop {
        let n = fill(&mut r, &mut buf)?;
        if n == 0 {
            break;
        }
        h.update(&buf[..n]);
        let w = (n + 4095) & !4095;
        buf[n..w].fill(0);
        dev.write_at(off, &buf[..w]).map_err(|e| format!("écriture à {} Mo : {e}", off >> 20))?;
        off += n as u64;
        ev(Event::Progress(off as f32 / info.image_size as f32, format!("{} Mo sur {}", off >> 20, info.image_size >> 20)));
        if n < CHUNK {
            break;
        }
    }
    if off != info.image_size || pkg::hex(&h.finalize()) != info.image_sha256 {
        return Err("l'image lue dans le zip n'est pas celle de la fiche signée : la clé n'est pas utilisable".into());
    }
    dev.flush().map_err(|e| format!("écriture : {e}"))?;

    ev(Event::Step(3, "Vérifier la clé".into()));
    let mut h = Sha256::new();
    let mut off = 0u64;
    while off < info.image_size {
        let n = ((info.image_size - off) as usize).min(CHUNK);
        let w = (n + 4095) & !4095;
        dev.read_at(off, &mut buf[..w]).map_err(|e| format!("relecture à {} Mo : {e}", off >> 20))?;
        h.update(&buf[..n]);
        off += n as u64;
        ev(Event::Progress(off as f32 / info.image_size as f32, format!("{} Mo relus", off >> 20)));
    }
    if pkg::hex(&h.finalize()) != info.image_sha256 {
        return Err("la clé relue ne correspond pas à l'image : clé abîmée ou retirée trop tôt".into());
    }
    ev(Event::Log(format!("clé d'installation Korin OS {} écrite et vérifiée ({} Mo)", info.version, info.image_size >> 20)));
    Ok(())
}
