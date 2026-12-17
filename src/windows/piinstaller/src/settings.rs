//! Les réglages écrits sur la carte : les mêmes fichiers et les mêmes formats que l'installateur du PC
//! (src/bin/osinstall/osinstall.c, étape 4 « Régler l'ordinateur ») ; et ce qui fait de la carte une carte ext4 :
//! / sur la partition 2 (ext4fs), /boot sur la partition 1 (FAT32, à la demande).

use crate::pkg::hex;

#[derive(Clone, Debug)]
pub struct Settings {
    pub hostname: String,
    pub lang: String,
    pub keyb: String,
    pub user: String,
    pub fullname: String,
    pub password: String,
    /// vide : celui de l'utilisateur (s'il administre)
    pub root_password: String,
    pub autologin: bool,
    pub admin: bool,
    pub wifi_ssid: String,
    pub wifi_key: String,
    pub wifi_country: String,
    /// le modèle du Pi : « pi4 » ou « pi5 » (l'index des paquets de la carte, etc/pkg/pkg.ini)
    pub model: String,
}

impl Default for Settings {
    fn default() -> Self {
        Settings {
            hostname: "korin-pi".into(),
            lang: "fr".into(),
            keyb: "BE".into(),
            user: "user".into(),
            fullname: "Utilisateur".into(),
            password: String::new(),
            root_password: String::new(),
            autologin: true,
            admin: true,
            wifi_ssid: String::new(),
            wifi_key: String::new(),
            wifi_country: default_country(),
            model: "pi4".into(),
        }
    }
}

/// le pays du Wi-Fi par défaut : la région de Windows (« BE », « FR »…). Sans pays, la puce du Pi garde son réglage
/// « monde » : la plupart des canaux 5 GHz (52 à 140, ceux que choisissent souvent les box) y sont interdits ou en
/// écoute seule, et la connexion en 5 GHz échoue (09/12/2026 : « erreur -110 », connexion lente au démarrage)
pub fn default_country() -> String {
    #[cfg(windows)]
    {
        let mut b = [0u16; 16];
        let n = unsafe { windows_sys::Win32::Globalization::GetUserDefaultGeoName(b.as_mut_ptr(), b.len() as i32) };
        if n > 1 {
            let c = String::from_utf16_lossy(&b[..(n - 1) as usize]);
            if c.len() == 2 && c.chars().all(|x| x.is_ascii_alphabetic()) {
                return c.to_ascii_uppercase();
            }
        }
    }
    String::new()
}

/// les claviers d'options.txt (keyb=) et les langues de l'interface (res/lang)
pub const KEYBOARDS: &[(&str, &str)] = &[
    ("BE", "Belge (AZERTY)"),
    ("BE-COMMA", "Belge (AZERTY), virgule au pavé numérique"),
    ("FR", "Français (AZERTY)"),
    ("US", "Anglais américain (QWERTY)"),
];
pub const LANGS: &[(&str, &str)] = &[("fr", "Français"), ("en", "English")];

impl Settings {
    /// ce qui manque ou ne va pas (vide : bon)
    pub fn check(&self) -> Vec<String> {
        let mut e = Vec::new();
        let ok_name = |s: &str| !s.is_empty() && s.len() <= 31 && s.chars().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '-' || c == '_') && s.chars().next().is_some_and(|c| c.is_ascii_lowercase());
        if !ok_name(&self.user) {
            e.push("Le nom du compte : minuscules, chiffres, - et _, 31 caractères au plus, une lettre d'abord.".into());
        }
        if self.user == "system" || self.user == "root" {
            e.push("Ce nom de compte est réservé.".into());
        }
        if self.fullname.trim().is_empty() || self.fullname.contains(['[', ']', '\n']) {
            e.push("Le nom affiché est vide ou contient des caractères refusés.".into());
        }
        if self.admin && self.password.is_empty() {
            e.push("Un compte qui administre doit avoir un mot de passe.".into());
        }
        let host_ok = !self.hostname.is_empty() && self.hostname.len() <= 63 && self.hostname.chars().all(|c| c.is_ascii_alphanumeric() || c == '-');
        if !host_ok {
            e.push("Le nom de l'appareil : lettres, chiffres et tirets, 63 caractères au plus.".into());
        }
        if !self.wifi_ssid.is_empty() && !self.wifi_key.is_empty() && (self.wifi_key.len() < 8 || self.wifi_key.len() > 63) {
            e.push("La clé du Wi-Fi a de 8 à 63 caractères.".into());
        }
        if self.wifi_ssid.contains('\n') || self.wifi_key.contains('\n') {
            e.push("Le réseau Wi-Fi contient un retour à la ligne.".into());
        }
        e
    }
}

pub const PWHASH_ITER: u32 = 600_000; // src/svc/authd/pwhash.h

/// « pbkdf2-sha256$600000$<sel>$<empreinte> » (authd, osinstall pw_hash)
pub fn pw_hash(pw: &str) -> String {
    let mut salt = [0u8; 16];
    getrandom::getrandom(&mut salt).expect("aléa");
    let mut h = [0u8; 32];
    pbkdf2::pbkdf2_hmac::<sha2::Sha256>(pw.as_bytes(), &salt, PWHASH_ITER, &mut h);
    format!("pbkdf2-sha256${PWHASH_ITER}${}${}", hex(&salt), hex(&h))
}

/// les fichiers de /etc écrits ou complétés : (chemin, contenu) ; system.ini et options.txt partent de ceux du système
pub fn files(st: &Settings, system_ini: &str) -> Vec<(String, String)> {
    let u = &st.user;
    let mut out = Vec::new();
    // le dépôt des paquets : korin-package, l'index du modèle (pkg le lirait de toute façon ; le Pi 5 a le sien)
    out.push((
        "etc/pkg/pkg.ini".into(),
        format!(
            "# Le depot des paquets (docs/PAQUETS.md), ecrit par l'installateur. repo = une URL ou un dossier (/...),\n# index = l'index de ce modele, key = la cle publique, check = daily (pkgd regarde chaque jour) ou never\nrepo  = {}\nindex = {}\nkey   = /etc/pkg/onyx.pub\ncheck = daily\n",
            crate::pkg::REPO,
            crate::pkg::index_name(crate::pkg::model_or_default(&st.model))
        ),
    ));
    out.push((
        "etc/users.ini".into(),
        format!(
            "# comptes (installateur de la carte)\n[system]\nuid = 0\nname = Systeme\nhome = /\ngroups = admin\n[{u}]\nuid = 1000\nname = {}\nhome = /home/{u}\nshell = /bin/bash\ngroups = {}\n",
            st.fullname.trim(),
            if st.admin { "admin" } else { "users" }
        ),
    ));
    out.push((
        "etc/elevate.ini".into(),
        format!("# qui peut élever ses droits (installateur de la carte)\n[elevate]\nusers = {}\ngroups = admin\n", if st.admin { u.as_str() } else { "" }),
    ));
    let mut sh = String::from("# empreintes des mots de passe (installateur de la carte) : lisible par l'uid 0 seulement\n[shadow]\n");
    let h = if st.password.is_empty() { String::new() } else { pw_hash(&st.password) };
    if !h.is_empty() {
        sh += &format!("{u} = {h}\n");
    }
    let hv = if !st.root_password.is_empty() { pw_hash(&st.root_password) } else { h.clone() };
    if !hv.is_empty() && (st.admin || !st.root_password.is_empty()) {
        sh += &format!("system = {hv}\n");
    }
    out.push(("etc/shadow.ini".into(), sh));
    let mut sys = system_ini.trim_end().to_string();
    sys += "\n\n# installateur de la carte\n";
    if st.autologin {
        sys += &format!("autologin={u}\n");
    }
    sys += &format!("hostname={}\nlang={}\n", st.hostname, st.lang);
    out.push(("etc/system.ini".into(), sys));
    if !st.keyb.is_empty() {
        out.push(("etc/options.txt".into(), format!("keyb={}\n", st.keyb)));
    }
    if !st.wifi_ssid.is_empty() {
        let mut w = format!("# Wi-Fi (installateur de la carte)\nssid={}\n", st.wifi_ssid);
        if !st.wifi_key.is_empty() {
            w += &format!("key={}\n", st.wifi_key);
        }
        if !st.wifi_country.is_empty() {
            w += &format!("country={}\n", st.wifi_country);
        }
        out.push(("etc/wifi.txt".into(), w));
    }
    out
}

/// le dossier de l'utilisateur et ses sous-dossiers (comme osinstall)
pub fn home_dirs(st: &Settings) -> Vec<String> {
    let mut v = vec![format!("home/{}", st.user)];
    for s in ["Documents", "Images", "Musique", "Vidéos", "Téléchargements"] {
        v.push(format!("home/{}/{s}", st.user));
    }
    v
}

pub const ROOT_LINE: &str = "vfs / blk.sd0p2 ext4fs";

/// init.txt d'une carte ext4 : la ligne « vfs / … » remplacée
pub fn init_txt(old: &str) -> String {
    let mut out = String::new();
    let mut done = false;
    for l in old.lines() {
        if l.trim_start().starts_with("vfs / ") {
            out += "# / : la partition 2 en ext4 (carte faite par l'installateur ; /boot : la partition 1, FAT32)\n";
            out += ROOT_LINE;
            done = true;
        } else {
            out += l;
        }
        out.push('\n');
    }
    if !done {
        out += ROOT_LINE;
        out.push('\n');
    }
    out
}

/// initramfs.txt : ext4fs en plus (mkinitramfs refait alors les mêmes modules)
pub fn initramfs_txt(old: &str) -> String {
    if old.lines().any(|l| l.trim() == "/sys/svc/ext4fs") {
        return old.to_string();
    }
    let mut out = old.trim_end().to_string();
    out += "\n/sys/svc/ext4fs\n";
    out
}

/// mounts.txt : plus de /media/sd1 (la partition 2 est /) ; /boot à la demande
pub fn mounts_txt(old: &str) -> String {
    let mut out = String::new();
    let lines: Vec<&str> = old.lines().collect();
    for (i, l) in lines.iter().enumerate() {
        if l.contains("blk.sd0p2") || l.contains("blk.sd0p1") {
            continue;
        }
        // le commentaire juste au-dessus d'une ligne retirée
        if l.starts_with('#') && lines.get(i + 1).is_some_and(|n| n.contains("blk.sd0p2") || n.contains("blk.sd0p1")) {
            continue;
        }
        out += l;
        out.push('\n');
    }
    out += "# /boot : la partition de démarrage (FAT32 : firmware, noyau, modules), à la demande\nBOOT = blk.sd0p1, fatfs, /, ondemand\n";
    out
}

/// config.txt : la ligne « initramfs » d'une carte ext4 (root.mod porte l'init.txt de la carte ; list.mod, celui du
/// paquet, n'est plus chargé)
pub fn config_txt(old: &str, mods: &[&str]) -> String {
    let line = format!("initramfs {} 0x02000000", mods.join(","));
    let mut out = String::new();
    let mut done = false;
    for l in old.lines() {
        if l.trim_start().starts_with("initramfs ") {
            out += &line;
            done = true;
        } else {
            out += l;
        }
        out.push('\n');
    }
    if !done {
        out += &line;
        out.push('\n');
    }
    out
}

/// un module de démarrage (tools/pi/mkmod.py) : « ARMPIMOD », taille, nom sur 48 octets, contenu
pub fn module(name: &str, data: &[u8]) -> Vec<u8> {
    let mut v = b"ARMPIMOD".to_vec();
    v.extend_from_slice(&(64 + data.len() as u64).to_le_bytes());
    let mut n = name.as_bytes().to_vec();
    n.resize(48, 0);
    v.extend_from_slice(&n);
    v.extend_from_slice(data);
    v
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn edits() {
        let i = init_txt("# x\nsd sd0\nvfs / blk.sd0p1 fatfs\n");
        assert!(i.contains("sd sd0\n") && i.contains(ROOT_LINE) && !i.contains("sd0p1"));
        let m = mounts_txt("/tmp = ram:1024M, ramfs\n# la partition personnelle (exFAT), en lecture et ecriture\n/media/sd1 = blk.sd0p2, fatfs\n");
        assert!(m.contains("/tmp") && !m.contains("sd1") && !m.contains("exFAT") && m.contains("BOOT = blk.sd0p1"));
        let c = config_txt("a\ninitramfs init.mod,list.mod 0x02000000\nb\n", &["init.mod", "root.mod"]);
        assert!(c.contains("initramfs init.mod,root.mod 0x02000000\nb"));
    }
}
