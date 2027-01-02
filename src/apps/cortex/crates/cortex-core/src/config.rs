//! Les réglages (SECOND-CERVEAU.md §2.1, §10.2) : les dossiers de mémoire, déclarés dans `config.toml`, et les
//! emplacements de la plateforme (la seule chose qui change entre Korin, Windows et l'hôte de développement).

use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use crate::visibility::Ai;

/// Les emplacements d'une plateforme.
#[derive(Clone, Debug)]
pub struct Places {
    /// ce que `HOME:/` désigne (`None` : la plateforme le résout elle-même, comme Korin)
    pub home: Option<PathBuf>,
    /// ce que `PUBLIC:/` désigne (`None` : idem)
    pub public: Option<PathBuf>,
    /// `config.toml` (Korin : `HOME:/cortex` ; Windows : `%APPDATA%\Cortex`)
    pub config_dir: PathBuf,
    /// l'index et les clones des dépôts (Korin : `HOME:/cortex` ; Windows : `%LOCALAPPDATA%\Cortex`)
    pub data_dir: PathBuf,
    /// le dossier de mémoire par défaut (Korin : `HOME:/memory` ; Windows : `%USERPROFILE%\Documents\Memory`)
    pub default_memory: String,
}

impl Places {
    /// Les emplacements de la machine où le programme tourne.
    pub fn detect() -> Places {
        let mut p = Self::platform();
        // CORTEX_HOME : réglages et index dans ce dossier (une installation portable, les essais)
        if let Some(h) = std::env::var_os("CORTEX_HOME").filter(|v| !v.is_empty()) {
            p.config_dir = PathBuf::from(&h);
            p.data_dir = PathBuf::from(h);
        }
        p
    }

    fn platform() -> Places {
        if cfg!(target_os = "korin") {
            // vfs résout HOME:/ (le dossier du compte) et PUBLIC:/ lui-même
            return Places {
                home: None,
                public: None,
                config_dir: PathBuf::from("HOME:/cortex"),
                data_dir: PathBuf::from("HOME:/cortex"),
                default_memory: "HOME:/memory".into(),
            };
        }
        let var = |k: &str| std::env::var_os(k).filter(|v| !v.is_empty()).map(PathBuf::from);
        if cfg!(windows) {
            let home = var("USERPROFILE").unwrap_or_else(|| PathBuf::from("C:\\"));
            let public = var("PUBLIC").unwrap_or_else(|| PathBuf::from("C:\\Users\\Public"));
            let config = var("APPDATA").unwrap_or_else(|| home.join("AppData").join("Roaming")).join("Cortex");
            let data = var("LOCALAPPDATA").unwrap_or_else(|| home.join("AppData").join("Local")).join("Cortex");
            let memory = home.join("Documents").join("Memory");
            return Places {
                home: Some(home),
                public: Some(public),
                config_dir: config,
                data_dir: data,
                default_memory: memory.to_string_lossy().into_owned(),
            };
        }
        // l'hôte de développement (Linux, macOS)
        let home = var("HOME").unwrap_or_else(|| PathBuf::from("/tmp"));
        let config = var("XDG_CONFIG_HOME").unwrap_or_else(|| home.join(".config")).join("cortex");
        let data = var("XDG_DATA_HOME").unwrap_or_else(|| home.join(".local").join("share")).join("cortex");
        Places {
            public: Some(home.join("public")),
            config_dir: config,
            data_dir: data,
            default_memory: "HOME:/memory".into(),
            home: Some(home),
        }
    }

    /// Tout sous un dossier (les essais).
    pub fn under(root: &Path) -> Places {
        Places {
            home: Some(root.join("home")),
            public: Some(root.join("public")),
            config_dir: root.join("config"),
            data_dir: root.join("data"),
            default_memory: "HOME:/memory".into(),
        }
    }

    /// Un chemin des réglages en chemin du système : `HOME:/…`, `PUBLIC:/…`, `~/…`, `%VAR%` (Windows).
    pub fn expand(&self, s: &str) -> PathBuf {
        let s = s.trim();
        let alias = |prefix: &str, base: &Option<PathBuf>| -> Option<PathBuf> {
            let rest = s.get(..prefix.len()).filter(|p| p.eq_ignore_ascii_case(prefix)).map(|_| &s[prefix.len()..])?;
            let base = base.as_ref()?;
            let rest = rest.trim_start_matches(['/', '\\']);
            Some(if rest.is_empty() { base.clone() } else { join_slashes(base, rest) })
        };
        if let Some(p) = alias("HOME:", &self.home) {
            return p;
        }
        if let Some(p) = alias("PUBLIC:", &self.public) {
            return p;
        }
        if let (Some(rest), Some(home)) = (s.strip_prefix("~/"), &self.home) {
            return join_slashes(home, rest);
        }
        if cfg!(windows) && s.contains('%') {
            let mut out = String::new();
            let mut parts = s.split('%');
            out.push_str(parts.next().unwrap_or(""));
            let rest: Vec<&str> = parts.collect();
            let mut i = 0;
            while i < rest.len() {
                if i + 1 < rest.len() {
                    match std::env::var(rest[i]) {
                        Ok(v) => out.push_str(&v),
                        Err(_) => {
                            out.push('%');
                            out.push_str(rest[i]);
                            out.push('%');
                        }
                    }
                    out.push_str(rest[i + 1]);
                    i += 2;
                } else {
                    out.push('%');
                    out.push_str(rest[i]);
                    i += 1;
                }
            }
            return PathBuf::from(out);
        }
        PathBuf::from(s)
    }

    pub fn config_file(&self) -> PathBuf {
        self.config_dir.join("config.toml")
    }

    pub fn index_file(&self) -> PathBuf {
        self.data_dir.join("index.db")
    }
}

fn join_slashes(base: &Path, rest: &str) -> PathBuf {
    let mut p = base.to_path_buf();
    for part in rest.split(['/', '\\']).filter(|s| !s.is_empty()) {
        p.push(part);
    }
    p
}

/// Quand un dépôt git se synchronise.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum SyncMode {
    /// pull à l'ouverture et toutes les 15 min, push après chaque écriture
    #[default]
    Auto,
    /// le bouton « Synchroniser »
    Manual,
}

fn yes() -> bool {
    true
}

/// Un `[[folder]]` de `config.toml`.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct FolderConfig {
    pub name: String,
    /// le dossier (pour un dépôt : son clone ; absent : `<data>/repos/<nom>`)
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub path: Option<String>,
    #[serde(default = "yes")]
    pub write: bool,
    /// les propositions des agents arrivent ici
    #[serde(default)]
    pub inbox: bool,
    /// l'adresse d'un dépôt git à cloner
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub git: Option<String>,
    /// une partie du dépôt seulement (`.agents/memory`)
    #[serde(default, skip_serializing_if = "String::is_empty")]
    pub subdir: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub branch: Option<String>,
    #[serde(default)]
    pub sync: SyncMode,
    /// le `ai:` des notes du dossier qui n'en ont pas, ni leur catégorie
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub ai: Option<String>,
}

impl FolderConfig {
    pub fn local(name: &str, path: &str) -> FolderConfig {
        FolderConfig {
            name: name.into(),
            path: Some(path.into()),
            write: true,
            inbox: false,
            git: None,
            subdir: String::new(),
            branch: None,
            sync: SyncMode::Auto,
            ai: None,
        }
    }
}

/// Les réglages de « À relire » (§7.2).
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct ReviewConfig {
    /// les agents dont les propositions sont acceptées sans relire (jamais quand elles remplacent la note d'une
    /// personne)
    #[serde(default)]
    pub auto_accept: Vec<String>,
}

/// Les réglages du briefing (§4.2).
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct BriefConfig {
    /// mots au plus, par agent (`claude-code = 8000`) ; absent : le défaut de l'agent
    #[serde(default, skip_serializing_if = "std::collections::BTreeMap::is_empty")]
    pub budget: std::collections::BTreeMap<String, usize>,
    /// les agents lancés hors de l'app qui reçoivent aussi le briefing (`cortex setup <agent>`, §4.4 : demandé au
    /// premier lancement) : `cortex brief --outside` ne rend rien pour les autres
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    pub outside: Vec<String>,
}

/// La consolidation (§7.3) : à la demande seulement.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct ConsolidateConfig {
    /// l'agent qui la fait quand on la demande depuis l'app (absent : Claude Code) ; dans une séance, c'est l'agent
    /// de la séance
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub agent: Option<String>,
}

impl ConsolidateConfig {
    pub fn agent(&self) -> &str {
        self.agent.as_deref().filter(|a| !a.is_empty()).unwrap_or("claude-code")
    }
}

/// `config.toml`.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct Config {
    #[serde(default, rename = "folder")]
    pub folders: Vec<FolderConfig>,
    #[serde(default)]
    pub review: ReviewConfig,
    #[serde(default)]
    pub brief: BriefConfig,
    #[serde(default)]
    pub consolidate: ConsolidateConfig,
    #[serde(default, skip_serializing_if = "OfficeConfig::closed")]
    pub office: OfficeConfig,
}

/// `[office]` : ce que les agents du quotidien peuvent lire. **Fermé par défaut** : ce qu'un agent lit part chez son
/// fournisseur.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
pub struct OfficeConfig {
    #[serde(default)]
    pub calendar: bool,
    #[serde(default)]
    pub budget: bool,
    /// les comptes de courrier ouverts (le nom de leur dossier dans `HOME:/mail`)
    #[serde(default)]
    pub mail: Vec<String>,
}

impl OfficeConfig {
    pub fn closed(&self) -> bool {
        !self.calendar && !self.budget && self.mail.is_empty()
    }
}

impl Config {
    /// Le réglage du premier lancement : un dossier, `perso`, qui reçoit les propositions.
    pub fn default_for(places: &Places) -> Config {
        let mut f = FolderConfig::local("perso", &places.default_memory);
        f.inbox = true;
        Config { folders: vec![f], ..Config::default() }
    }

    pub fn parse(text: &str) -> Result<Config, String> {
        let c: Config = toml::from_str(text).map_err(|e| format!("config.toml : {e}"))?;
        c.check()?;
        Ok(c)
    }

    pub fn render(&self) -> String {
        toml::to_string_pretty(self).unwrap_or_default()
    }

    /// Lit `config.toml` ; absent : le réglage du premier lancement.
    pub fn load(places: &Places) -> Result<Config, String> {
        match std::fs::read_to_string(places.config_file()) {
            Ok(t) => Config::parse(&t),
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(Config::default_for(places)),
            Err(e) => Err(format!("{} : {e}", places.config_file().display())),
        }
    }

    pub fn save(&self, places: &Places) -> std::io::Result<()> {
        std::fs::create_dir_all(&places.config_dir)?;
        crate::fsutil::write_atomic(&places.config_file(), self.render().as_bytes())
    }

    pub(crate) fn check(&self) -> Result<(), String> {
        for (i, f) in self.folders.iter().enumerate() {
            if f.name.is_empty() || f.name.contains([':', '/', '\\']) {
                return Err(format!("config.toml : nom de dossier invalide « {} »", f.name));
            }
            if self.folders[..i].iter().any(|g| g.name == f.name) {
                return Err(format!("config.toml : deux dossiers nommés « {} »", f.name));
            }
            if f.path.is_none() && f.git.is_none() {
                return Err(format!("config.toml : le dossier « {} » n'a ni path ni git", f.name));
            }
            if let Some(ai) = &f.ai {
                if Ai::from_text(ai).is_none() {
                    return Err(format!("config.toml : ai invalide pour « {} »", f.name));
                }
            }
        }
        Ok(())
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn reads_the_study_example() {
        let c = Config::parse(
            r#"
[[folder]]
name = "perso"
path = "HOME:/memory"
write = true
inbox = true

[[folder]]
name = "equipe"
git = "https://example.org/memoire.git"
subdir = ".agents/memory"
branch = "main"
write = false
sync = "manual"

[review]
auto_accept = ["claude-code"]

[brief.budget]
vibe = 4000
"#,
        )
        .unwrap();
        assert_eq!(c.folders.len(), 2);
        assert!(c.folders[0].inbox && c.folders[0].write);
        assert_eq!(c.folders[1].sync, SyncMode::Manual);
        assert!(!c.folders[1].write);
        assert_eq!(c.review.auto_accept, vec!["claude-code"]);
        assert_eq!(c.brief.budget.get("vibe"), Some(&4000));
        assert_eq!(Config::parse(&c.render()).unwrap(), c);
        assert!(Config::parse("[[folder]]\nname = \"a:b\"\npath = \"x\"\n").is_err());
        assert!(Config::parse("[[folder]]\nname = \"a\"\n").is_err());
    }

    #[test]
    fn expands_aliases() {
        let p = Places::under(Path::new("/r"));
        assert_eq!(p.expand("HOME:/memory/a"), PathBuf::from("/r/home/memory/a"));
        assert_eq!(p.expand("home:/"), PathBuf::from("/r/home"));
        assert_eq!(p.expand("PUBLIC:/memory"), PathBuf::from("/r/public/memory"));
        assert_eq!(p.expand("~/x"), PathBuf::from("/r/home/x"));
        assert_eq!(p.expand("/abs/y"), PathBuf::from("/abs/y"));
        let k = Places { home: None, public: None, ..p };
        assert_eq!(k.expand("HOME:/memory"), PathBuf::from("HOME:/memory"));
    }
}
