//! La table des partitions (MBR : le firmware du Pi 4 ne lit que lui) et la partition de démarrage en FAT32, faite
//! d'un coup en mémoire : les fichiers connus d'avance sont rangés à la suite (dossiers d'abord), avec leurs noms
//! longs (VFAT). Seule la partie occupée est écrite ; le reste est marqué libre dans la FAT.

use std::collections::BTreeMap;

pub const SECTOR: u64 = 512;

/// le premier secteur du disque : deux partitions, la première FAT32 (LBA, 0x0C), la seconde Linux (0x83, ext4)
pub fn mbr(p1: (u64, u64), p2: (u64, u64), signature: u32) -> [u8; 512] {
    let mut s = [0u8; 512];
    s[440..444].copy_from_slice(&signature.to_le_bytes());
    let mut entry = |i: usize, start: u64, count: u64, ty: u8, boot: bool| {
        let e = &mut s[446 + i * 16..446 + i * 16 + 16];
        e[0] = if boot { 0x80 } else { 0 };
        e[1..4].copy_from_slice(&[0xFE, 0xFF, 0xFF]); // CHS : au-delà (LBA seulement)
        e[4] = ty;
        e[5..8].copy_from_slice(&[0xFE, 0xFF, 0xFF]);
        e[8..12].copy_from_slice(&(start as u32).to_le_bytes());
        e[12..16].copy_from_slice(&(count as u32).to_le_bytes());
    };
    entry(0, p1.0, p1.1, 0x0C, true);
    entry(1, p2.0, p2.1, 0x83, false);
    s[510] = 0x55;
    s[511] = 0xAA;
    s
}

enum Node {
    File(Vec<u8>),
    Dir(BTreeMap<String, Node>),
}

/// l'arbre de la partition, puis son image
pub struct Fat32 {
    root: BTreeMap<String, Node>,
}

impl Default for Fat32 {
    fn default() -> Self {
        Self::new()
    }
}

impl Fat32 {
    pub fn new() -> Fat32 {
        Fat32 { root: BTreeMap::new() }
    }

    /// « overlays/x.dtbo » : les dossiers sont créés
    pub fn add(&mut self, path: &str, data: Vec<u8>) {
        let parts: Vec<&str> = path.split('/').filter(|p| !p.is_empty()).collect();
        let mut d = &mut self.root;
        for p in &parts[..parts.len() - 1] {
            let n = d.entry(p.to_string()).or_insert_with(|| Node::Dir(BTreeMap::new()));
            d = match n {
                Node::Dir(m) => m,
                Node::File(_) => panic!("fat32 : {p} est un fichier"),
            };
        }
        d.insert(parts[parts.len() - 1].to_string(), Node::File(data));
    }

    pub fn has(&self, path: &str) -> bool {
        let mut d = &self.root;
        let parts: Vec<&str> = path.split('/').filter(|p| !p.is_empty()).collect();
        for (i, p) in parts.iter().enumerate() {
            match d.get(*p) {
                Some(Node::Dir(m)) if i + 1 < parts.len() => d = m,
                Some(_) if i + 1 == parts.len() => return true,
                _ => return false,
            }
        }
        false
    }

    pub fn get(&self, path: &str) -> Option<&[u8]> {
        let mut d = &self.root;
        let parts: Vec<&str> = path.split('/').filter(|p| !p.is_empty()).collect();
        for (i, p) in parts.iter().enumerate() {
            match d.get(*p) {
                Some(Node::Dir(m)) if i + 1 < parts.len() => d = m,
                Some(Node::File(v)) if i + 1 == parts.len() => return Some(v),
                _ => return None,
            }
        }
        None
    }

    /// l'image des `sectors` secteurs de la partition (seule la partie occupée, arrondie à 4096 octets) ; label : 11
    /// caractères au plus
    pub fn image(&self, sectors: u64, label: &str, serial: u32) -> Result<Vec<u8>, String> {
        let spc: u64 = 8; // 4 Kio par cluster
        let reserved: u64 = 32;
        let nfats: u64 = 2;
        // la taille d'une FAT (formule de Microsoft, fatgen103)
        let tmp1 = sectors - reserved;
        let tmp2 = (256 * spc + nfats) / 2;
        let fatsz = tmp1.div_ceil(tmp2);
        let data_start = reserved + nfats * fatsz;
        let clusters = (sectors - data_start) / spc;
        if clusters < 65525 {
            return Err(format!("partition de démarrage trop petite pour FAT32 ({clusters} clusters)"));
        }
        let csize = (spc * SECTOR) as usize;
        // les clusters : la racine (2), puis chaque dossier et chaque fichier à la suite
        let mut fat: Vec<u32> = vec![0x0FFF_FFF8, 0x0FFF_FFFF];
        let mut data: Vec<u8> = Vec::new();
        let alloc = |bytes: &[u8], fat: &mut Vec<u32>, data: &mut Vec<u8>| -> u32 {
            let n = bytes.len().div_ceil(csize).max(1);
            let first = fat.len() as u32;
            for i in 0..n {
                fat.push(if i + 1 == n { 0x0FFF_FFFF } else { first + i as u32 + 1 });
            }
            data.extend_from_slice(bytes);
            data.resize((fat.len() - 2) * csize, 0);
            first
        };
        // les dossiers : leur taille dépend des entrées, leurs entrées des clusters des enfants : on réserve d'abord
        // les clusters de chaque dossier (taille connue), puis on remplit
        fn dir_entries_len(m: &BTreeMap<String, Node>, root: bool) -> usize {
            let mut n = if root { 1 } else { 2 }; // le nom du volume ; « . » et « .. »
            for name in m.keys() {
                n += 1 + if needs_lfn(name) { name.encode_utf16().count().div_ceil(13) } else { 0 };
            }
            (n + 1) * 32 // une entrée vide à la fin
        }
        // parcours : (chemin, cluster du dossier, cluster du parent)
        struct Pending<'a> {
            map: &'a BTreeMap<String, Node>,
            cluster: u32,
            parent: u32,
            root: bool,
        }
        let root_len = dir_entries_len(&self.root, true);
        let root_cl = alloc(&vec![0u8; root_len], &mut fat, &mut data);
        let mut queue = vec![Pending { map: &self.root, cluster: root_cl, parent: 0, root: true }];
        let mut qi = 0;
        while qi < queue.len() {
            let (map, cl, parent, root) = (queue[qi].map, queue[qi].cluster, queue[qi].parent, queue[qi].root);
            qi += 1;
            let mut ents: Vec<u8> = Vec::new();
            if root {
                let mut e = [0u8; 32];
                let mut l = [b' '; 11];
                for (i, c) in label.bytes().take(11).enumerate() {
                    l[i] = c.to_ascii_uppercase();
                }
                e[..11].copy_from_slice(&l);
                e[11] = 0x08;
                ents.extend_from_slice(&e);
            } else {
                ents.extend_from_slice(&short_entry(b".          ", 0x10, cl, 0));
                ents.extend_from_slice(&short_entry(b"..         ", 0x10, parent, 0));
            }
            let mut shorts: Vec<[u8; 11]> = Vec::new();
            for (name, node) in map {
                let sn = short_name(name, &shorts);
                shorts.push(sn);
                let (attr, first, size) = match node {
                    Node::File(v) => {
                        let c = if v.is_empty() { 0 } else { alloc(v, &mut fat, &mut data) };
                        (0x20u8, c, v.len() as u32)
                    }
                    Node::Dir(m) => {
                        let c = alloc(&vec![0u8; dir_entries_len(m, false)], &mut fat, &mut data);
                        queue.push(Pending { map: m, cluster: c, parent: if root { 0 } else { cl }, root: false });
                        (0x10u8, c, 0)
                    }
                };
                if needs_lfn(name) {
                    ents.extend_from_slice(&lfn_entries(name, &sn));
                }
                ents.extend_from_slice(&short_entry(&sn, attr, first, size));
            }
            let off = (cl as usize - 2) * csize;
            data[off..off + ents.len()].copy_from_slice(&ents);
        }
        let used = fat.len() as u64 - 2;
        if used > clusters {
            return Err("la partition de démarrage est trop petite pour ses fichiers".into());
        }
        // le secteur de démarrage, FSInfo, la copie
        let mut img = vec![0u8; ((data_start * SECTOR) as usize) + data.len()];
        let mut bs = [0u8; 512];
        bs[0..3].copy_from_slice(&[0xEB, 0x58, 0x90]);
        bs[3..11].copy_from_slice(b"KORINOS ");
        bs[11..13].copy_from_slice(&(SECTOR as u16).to_le_bytes());
        bs[13] = spc as u8;
        bs[14..16].copy_from_slice(&(reserved as u16).to_le_bytes());
        bs[16] = nfats as u8;
        bs[21] = 0xF8;
        bs[24..26].copy_from_slice(&63u16.to_le_bytes());
        bs[26..28].copy_from_slice(&255u16.to_le_bytes());
        bs[32..36].copy_from_slice(&(sectors as u32).to_le_bytes());
        bs[36..40].copy_from_slice(&(fatsz as u32).to_le_bytes());
        bs[44..48].copy_from_slice(&root_cl.to_le_bytes());
        bs[48..50].copy_from_slice(&1u16.to_le_bytes()); // FSInfo
        bs[50..52].copy_from_slice(&6u16.to_le_bytes()); // la copie
        bs[64] = 0x80;
        bs[66] = 0x29;
        bs[67..71].copy_from_slice(&serial.to_le_bytes());
        let mut l = [b' '; 11];
        for (i, c) in label.bytes().take(11).enumerate() {
            l[i] = c.to_ascii_uppercase();
        }
        bs[71..82].copy_from_slice(&l);
        bs[82..90].copy_from_slice(b"FAT32   ");
        bs[510] = 0x55;
        bs[511] = 0xAA;
        let mut fsi = [0u8; 512];
        fsi[0..4].copy_from_slice(&0x4161_5252u32.to_le_bytes());
        fsi[484..488].copy_from_slice(&0x6141_7272u32.to_le_bytes());
        fsi[488..492].copy_from_slice(&((clusters - used) as u32).to_le_bytes());
        fsi[492..496].copy_from_slice(&((used + 2) as u32).to_le_bytes());
        fsi[508..512].copy_from_slice(&0xAA55_0000u32.to_le_bytes());
        img[0..512].copy_from_slice(&bs);
        img[512..1024].copy_from_slice(&fsi);
        img[6 * 512..7 * 512].copy_from_slice(&bs);
        img[7 * 512..8 * 512].copy_from_slice(&fsi);
        // les deux FAT (le reste de chacune : des zéros, libre)
        for k in 0..nfats {
            let base = ((reserved + k * fatsz) * SECTOR) as usize;
            for (i, v) in fat.iter().enumerate() {
                img[base + i * 4..base + i * 4 + 4].copy_from_slice(&v.to_le_bytes());
            }
        }
        let ds = (data_start * SECTOR) as usize;
        img[ds..ds + data.len()].copy_from_slice(&data);
        img.resize(img.len().div_ceil(4096) * 4096, 0);
        Ok(img)
    }
}

const SHORT_OK: &[u8] = b"!#$%&'()-@^_`{}~";

fn short_char(c: char) -> Option<u8> {
    if c.is_ascii_alphanumeric() || (c.is_ascii() && SHORT_OK.contains(&(c as u8))) {
        Some(c.to_ascii_uppercase() as u8)
    } else {
        None
    }
}

/// le nom tel quel en 8.3 majuscules ? sinon il lui faut des entrées de nom long
fn needs_lfn(name: &str) -> bool {
    let (base, ext) = match name.rfind('.') {
        Some(i) if i > 0 => (&name[..i], &name[i + 1..]),
        _ => (name, ""),
    };
    !(base.len() <= 8
        && ext.len() <= 3
        && !base.is_empty()
        && base.chars().chain(ext.chars()).all(|c| short_char(c).is_some() && !c.is_ascii_lowercase()))
}

/// le nom court (8.3) : le nom lui-même s'il le permet, sinon BASE~N.EXT unique dans le dossier
fn short_name(name: &str, taken: &[[u8; 11]]) -> [u8; 11] {
    let (base, ext) = match name.rfind('.') {
        Some(i) if i > 0 => (&name[..i], &name[i + 1..]),
        _ => (name, ""),
    };
    let b: Vec<u8> = base.chars().filter_map(short_char).collect();
    let e: Vec<u8> = ext.chars().filter_map(short_char).take(3).collect();
    let mut s = [b' '; 11];
    for (i, c) in e.iter().enumerate() {
        s[8 + i] = *c;
    }
    if !base.is_empty() && base.len() <= 8 && ext.len() <= 3 && base.chars().chain(ext.chars()).all(|c| short_char(c).is_some()) {
        for (i, c) in b.iter().take(8).enumerate() {
            s[i] = *c;
        }
        if !taken.contains(&s) {
            return s;
        }
    }
    for n in 1..1_000_000u32 {
        let tail = format!("~{n}");
        let keep = 8 - tail.len();
        let mut t = s;
        for i in 0..8 {
            t[i] = b' ';
        }
        let bb: Vec<u8> = if b.is_empty() { b"X".to_vec() } else { b.clone() };
        let k = bb.len().min(keep);
        t[..k].copy_from_slice(&bb[..k]);
        t[k..k + tail.len()].copy_from_slice(tail.as_bytes());
        if !taken.contains(&t) {
            return t;
        }
    }
    s
}

fn short_entry(name: &[u8; 11], attr: u8, cluster: u32, size: u32) -> [u8; 32] {
    let mut e = [0u8; 32];
    e[..11].copy_from_slice(name);
    e[11] = attr;
    // 1er janvier 2026, midi
    let date: u16 = ((2026 - 1980) << 9) | (1 << 5) | 1;
    let time: u16 = 12 << 11;
    e[14..16].copy_from_slice(&time.to_le_bytes());
    e[16..18].copy_from_slice(&date.to_le_bytes());
    e[18..20].copy_from_slice(&date.to_le_bytes());
    e[20..22].copy_from_slice(&((cluster >> 16) as u16).to_le_bytes());
    e[22..24].copy_from_slice(&time.to_le_bytes());
    e[24..26].copy_from_slice(&date.to_le_bytes());
    e[26..28].copy_from_slice(&(cluster as u16).to_le_bytes());
    e[28..32].copy_from_slice(&size.to_le_bytes());
    e
}

fn lfn_entries(name: &str, short: &[u8; 11]) -> Vec<u8> {
    let mut sum: u8 = 0;
    for c in short {
        sum = (sum >> 1 | sum << 7).wrapping_add(*c);
    }
    let u: Vec<u16> = name.encode_utf16().collect();
    let n = u.len().div_ceil(13);
    let mut out = Vec::new();
    for k in (0..n).rev() {
        let mut e = [0u8; 32];
        e[0] = (k as u8 + 1) | if k + 1 == n { 0x40 } else { 0 };
        e[11] = 0x0F;
        e[13] = sum;
        let pos = [1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30];
        for (j, p) in pos.iter().enumerate() {
            let i = k * 13 + j;
            let v: u16 = if i < u.len() {
                u[i]
            } else if i == u.len() {
                0
            } else {
                0xFFFF
            };
            e[*p..*p + 2].copy_from_slice(&v.to_le_bytes());
        }
        out.extend_from_slice(&e);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn names() {
        assert!(!needs_lfn("CONFIG.TXT"));
        assert!(needs_lfn("config.txt"));
        assert!(needs_lfn("bcm2711-rpi-4-b.dtb"));
        let s = short_name("kernel_2712.img", &[]);
        assert_eq!(&s, b"KERNEL~1IMG");
        let s2 = short_name("kernel8.img", &[]);
        assert_eq!(&s2, b"KERNEL8 IMG");
    }
}
