//! Le dépôt des paquets de Korin pour le Pi (docs/PAQUETS.md) : korin-package, l'index signé de chaque modèle à sa
//! racine (index-pi4.txt et index-pi4.sig, index-pi5…), les archives dans pi/ (pi/pi4/, pi/pi5/ : celles d'un seul
//! modèle) ; un dossier local des essais peut garder l'ancienne forme (index.txt, index.sig : ECDSA P-256
//! sur SHA-256, la clé des cartes etc/pkg/onyx.pub), les archives .opk (ZIP : PKG/manifest.ini et les fichiers), et
//! la fiche de chaque paquet installé (var/pkg/db/<nom>.ini, comme mkrepo.py --db et pkg).

use sha2::{Digest, Sha256};
use std::collections::BTreeMap;
use std::io::Read;

pub const REPO: &str = "https://stephaneweg.github.io/korin-package";

/// l'index d'un modèle du Pi (« pi4 », « pi5 ») à la racine du dépôt
pub fn index_name(model: &str) -> String {
    format!("index-{model}.txt")
}

/// le modèle du Pi : « pi4 » ou « pi5 » (sinon pi4)
pub fn model_or_default(m: &str) -> &'static str {
    if m == "pi5" {
        "pi5"
    } else {
        "pi4"
    }
}
pub const KEY: &str = include_str!("../../../../skel/sd0/etc/pkg/onyx.pub");

/// une section d'un fichier « clé = valeur »
pub type Section = BTreeMap<String, String>;

/// [nom] puis « clé = valeur » ; l'ordre des sections est gardé
pub fn parse_ini(text: &str) -> Vec<(String, Section)> {
    let mut out: Vec<(String, Section)> = Vec::new();
    for line in text.lines() {
        let l = line.trim();
        if l.is_empty() || l.starts_with('#') || l.starts_with(';') {
            continue;
        }
        if l.starts_with('[') && l.ends_with(']') {
            out.push((l[1..l.len() - 1].to_string(), Section::new()));
        } else if let Some(i) = l.find('=') {
            let (k, v) = (l[..i].trim().to_string(), l[i + 1..].trim().to_string());
            if out.is_empty() {
                out.push((String::new(), Section::new()));
            }
            out.last_mut().unwrap().1.insert(k, v);
        }
    }
    out
}

pub fn sha256_hex(data: &[u8]) -> String {
    hex(&Sha256::digest(data))
}

pub fn hex(b: &[u8]) -> String {
    b.iter().map(|x| format!("{x:02x}")).collect()
}

fn unhex(s: &str) -> Option<Vec<u8>> {
    let s = s.trim();
    if s.len() % 2 != 0 {
        return None;
    }
    (0..s.len()).step_by(2).map(|i| u8::from_str_radix(&s[i..i + 2], 16).ok()).collect()
}

/// la signature de l'index, avec la clé des cartes
pub fn verify_index(index: &[u8], sig_hex: &str) -> Result<(), String> {
    verify_sig(index, sig_hex, "l'index").map_err(|e| e + " : dépôt refusé")
}

/// une signature des paquets (ECDSA P-256 sur SHA-256, en hexadécimal) : l'index, la fiche de la clé du PC
pub fn verify_sig(data: &[u8], sig_hex: &str, what: &str) -> Result<(), String> {
    use p256::ecdsa::signature::Verifier;
    use p256::pkcs8::DecodePublicKey;
    let key = p256::ecdsa::VerifyingKey::from_public_key_pem(KEY).map_err(|e| format!("clé : {e}"))?;
    let der = unhex(sig_hex).ok_or("signature illisible")?;
    let sig = p256::ecdsa::Signature::from_der(&der).map_err(|e| format!("signature : {e}"))?;
    key.verify(data, &sig).map_err(|_| format!("la signature de {what} est fausse"))
}

/// le client HTTPS : les certificats du système (Windows : son magasin ; un proxy d'entreprise qui signe le HTTPS
/// est ainsi accepté s'il l'est par Windows), 10 minutes au plus par fichier
fn agent() -> ureq::Agent {
    use ureq::tls::{RootCerts, TlsConfig};
    ureq::Agent::config_builder()
        .timeout_global(Some(std::time::Duration::from_secs(600)))
        .tls_config(TlsConfig::builder().root_certs(RootCerts::PlatformVerifier).build())
        .build()
        .into()
}

/// où lire : une adresse (https://…) ou un dossier local (un clone du dépôt, pour les essais)
pub struct Repo {
    pub base: String,
    agent: Option<ureq::Agent>,
}

impl Repo {
    pub fn new(base: &str) -> Repo {
        let agent = if base.starts_with("http") { Some(agent()) } else { None };
        Repo { base: base.trim_end_matches('/').to_string(), agent }
    }

    /// un fichier du dépôt (chemin relatif) ou une adresse complète (la Release des gros paquets)
    pub fn fetch(&self, path: &str, progress: &mut dyn FnMut(u64, u64)) -> Result<Vec<u8>, String> {
        let url = if path.contains("://") { path.to_string() } else { format!("{}/{}", self.base, path) };
        if url.starts_with("http") {
            let agent = match &self.agent {
                Some(a) => a.clone(),
                None => agent(),
            };
            let resp = agent.get(&url).call().map_err(|e| format!("{url} : {e}"))?;
            let total: u64 = resp.headers().get("content-length").and_then(|v| v.to_str().ok()).and_then(|v| v.parse().ok()).unwrap_or(0);
            let mut body = resp.into_body();
            let mut r = body.with_config().limit(4 << 30).reader();
            let mut out = Vec::with_capacity(total as usize);
            let mut buf = vec![0u8; 1 << 16];
            loop {
                let n = r.read(&mut buf).map_err(|e| format!("{url} : {e}"))?;
                if n == 0 {
                    break;
                }
                out.extend_from_slice(&buf[..n]);
                progress(out.len() as u64, total);
            }
            Ok(out)
        } else {
            let p = if url.starts_with("file://") { url[7..].to_string() } else { url };
            std::fs::read(&p).map_err(|e| format!("{p} : {e}"))
        }
    }
}

/// un paquet de l'index
#[derive(Clone, Debug)]
pub struct Entry {
    pub name: String,
    pub s: Section,
}

impl Entry {
    pub fn get(&self, k: &str) -> &str {
        self.s.get(k).map(|s| s.as_str()).unwrap_or("")
    }
    /// les noms des paquets dont il a besoin (sans « abi >= N »)
    pub fn needs(&self) -> Vec<String> {
        needs_of(self.get("needs"))
    }
}

pub fn needs_of(s: &str) -> Vec<String> {
    s.split(',')
        .map(|n| n.split_whitespace().next().unwrap_or("").to_string())
        .filter(|n| !n.is_empty() && n != "abi")
        .collect()
}

#[derive(Clone)]
pub struct Index {
    pub repo: Section,
    pub pkgs: Vec<Entry>,
}

impl Index {
    pub fn parse(text: &str) -> Index {
        let mut repo = Section::new();
        let mut pkgs = Vec::new();
        for (name, s) in parse_ini(text) {
            if name == "repo" {
                repo = s;
            } else if !name.is_empty() {
                pkgs.push(Entry { name, s });
            }
        }
        Index { repo, pkgs }
    }
    pub fn find(&self, name: &str) -> Option<&Entry> {
        self.pkgs.iter().find(|e| e.name == name)
    }
    /// les paquets à installer : les obligatoires (required = 1), les choisis et leurs besoins, dans l'ordre des besoins
    pub fn closure(&self, chosen: &[String]) -> Result<Vec<Entry>, String> {
        let mut want: Vec<String> = self.pkgs.iter().filter(|e| e.get("required") == "1").map(|e| e.name.clone()).collect();
        want.extend(chosen.iter().cloned());
        let mut out: Vec<Entry> = Vec::new();
        let mut seen = std::collections::HashSet::new();
        fn visit(ix: &Index, n: &str, seen: &mut std::collections::HashSet<String>, out: &mut Vec<Entry>) -> Result<(), String> {
            if !seen.insert(n.to_string()) {
                return Ok(());
            }
            let e = ix.find(n).ok_or(format!("paquet absent du dépôt : {n}"))?;
            for d in e.needs() {
                visit(ix, &d, seen, out)?;
            }
            // les parties (part = …) d'un paquet découpé : nom-data-N, avant lui
            out.push(e.clone());
            Ok(())
        }
        for n in &want {
            visit(self, n, &mut seen, &mut out)?;
        }
        Ok(out)
    }
}

/// une archive .opk ouverte
pub struct Opk {
    pub manifest: Section,
    pub files: Vec<(String, Vec<u8>)>,
}

pub fn read_opk(data: &[u8]) -> Result<Opk, String> {
    let mut z = zip::ZipArchive::new(std::io::Cursor::new(data)).map_err(|e| format!("archive : {e}"))?;
    let mut manifest = Section::new();
    let mut files = Vec::new();
    for i in 0..z.len() {
        let mut f = z.by_index(i).map_err(|e| format!("archive : {e}"))?;
        if f.is_dir() {
            continue;
        }
        let name = f.name().to_string();
        if name.contains("..") || name.starts_with('/') || name.contains('\\') {
            return Err(format!("archive : nom refusé {name}"));
        }
        let mut v = Vec::with_capacity(f.size() as usize);
        f.read_to_end(&mut v).map_err(|e| format!("archive : {name} : {e}"))?;
        if name == "PKG/manifest.ini" {
            for (_, s) in parse_ini(&String::from_utf8_lossy(&v)) {
                manifest.extend(s);
            }
        } else if !name.starts_with("PKG/") {
            files.push((name, v));
        }
    }
    Ok(Opk { manifest, files })
}

/// un motif de `boot =` (comme mkrepo.py matches et pkglib) : « dossier/ » (tout dedans), « * » et « ? » (le « * »
/// passe les « / »)
pub fn matches(path: &str, pat: &str) -> bool {
    if let Some(d) = pat.strip_suffix('/') {
        return path.starts_with(&format!("{d}/"));
    }
    fn m(p: &[u8], s: &[u8]) -> bool {
        match (p.first(), s.first()) {
            (None, None) => true,
            (Some(b'*'), _) => m(&p[1..], s) || (!s.is_empty() && m(p, &s[1..])),
            (Some(b'?'), Some(_)) => m(&p[1..], &s[1..]),
            (Some(a), Some(b)) if a == b => m(&p[1..], &s[1..]),
            _ => false,
        }
    }
    m(pat.as_bytes(), path.as_bytes())
}

pub fn in_patterns(path: &str, pats: &str) -> bool {
    pats.split_whitespace().any(|p| matches(path, p))
}

/// var/pkg/db/<nom>.ini : la fiche d'un paquet installé (mkrepo.py write_db)
pub fn db_entry(m: &Section, hashes: &[(String, String)]) -> String {
    let g = |k: &str| m.get(k).map(|s| s.as_str()).unwrap_or("");
    let mut l = vec![
        "# installe par l'installateur de la carte (Windows)".to_string(),
        "[package]".into(),
        format!("name = {}", g("name")),
        format!("title = {}", g("title")),
        format!("version = {}", g("version")),
        format!("category = {}", g("category")),
        format!("author = {}", g("author")),
        format!("summary = {}", g("summary")),
        "mode = manual".into(),
        format!("required = {}", g("required")),
        format!("restart = {}", g("restart")),
        format!("needs = {}", g("needs")),
        format!("config = {}", g("config")),
    ];
    if !g("boot").is_empty() {
        l.push(format!("boot = {}", g("boot")));
    }
    if !g("part").is_empty() {
        l.push(format!("part = {}", g("part")));
    }
    l.push(String::new());
    l.push("[files]".into());
    for (f, h) in hashes {
        l.push(format!("{f} = {h}"));
    }
    l.join("\n") + "\n"
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn pats() {
        assert!(matches("kernel8.img", "kernel8.img"));
        assert!(matches("init.mod", "*.mod"));
        assert!(matches("overlays/a.dtbo", "overlays/"));
        assert!(!matches("sys/init.mod2", "*.mod"));
        assert_eq!(needs_of("gcc >= 1.0, abi >= 633, bash"), vec!["gcc", "bash"]);
    }
}
