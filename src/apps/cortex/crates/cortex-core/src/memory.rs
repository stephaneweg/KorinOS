//! Le moteur (SECOND-CERVEAU.md §5.1) : les dossiers de mémoire, l'index tenu à jour depuis les fichiers, la
//! lecture filtrée par lecteur, l'écriture sous le verrou avec un commit git, les propositions des agents et « À
//! relire » (§7), la synchronisation des dépôts. La commande, le serveur MCP et l'app ne font que l'appeler.

use std::collections::HashMap;
use std::fs;
use std::path::{Path, PathBuf};
use std::time::Duration;

use crate::config::{Config, FolderConfig, Places};
use crate::date;
use crate::front::Front;
use crate::fsutil::{from_slash, rel_slash, safe_rel, write_atomic};
use crate::git::{self, Conflict, Repo, SyncReport};
use crate::index::{self, Hit, Index, Meta, NoteRow, Query};
use crate::lock::FolderLock;
use crate::note::{code_blocks, slug, Note};
use crate::secrets;
use crate::tags::Synonyms;
use crate::visibility::{default_for, Ai, Viewer};

/// Une erreur du moteur, avec un message pour la personne ou l'agent.
#[derive(Debug)]
pub enum Error {
    /// un fichier ou un dossier
    Io(String),
    Index(index::Error),
    Git(git::GitError),
    /// la note n'existe pas, ou ce lecteur ne la voit pas (sans dire laquelle des deux)
    NotFound(String),
    /// le dossier est en lecture seule
    ReadOnly(String),
    /// le moteur refuse (un secret dans une proposition…)
    Refused(String),
    Invalid(String),
}

impl std::fmt::Display for Error {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        match self {
            Error::Io(m) | Error::Invalid(m) => write!(f, "{m}"),
            Error::Index(e) => write!(f, "{e}"),
            Error::Git(e) => write!(f, "{e}"),
            Error::NotFound(n) => write!(f, "note introuvable : {n}"),
            Error::ReadOnly(d) => write!(f, "le dossier « {d} » est en lecture seule"),
            Error::Refused(m) => write!(f, "refusé : {m}"),
        }
    }
}

impl std::error::Error for Error {}

impl From<index::Error> for Error {
    fn from(e: index::Error) -> Self {
        Error::Index(e)
    }
}

impl From<git::GitError> for Error {
    fn from(e: git::GitError) -> Self {
        Error::Git(e)
    }
}

fn io(path: &Path, e: std::io::Error) -> Error {
    Error::Io(format!("{} : {e}", path.display()))
}

pub type Result<T> = std::result::Result<T, Error>;

/// Un dossier de mémoire ouvert.
#[derive(Clone, Debug)]
pub struct Folder {
    pub cfg: FolderConfig,
    /// là où sont les notes (le clone, plus `subdir`)
    pub root: PathBuf,
    /// le dépôt git, s'il y en a un
    pub repo: Option<Repo>,
    /// `root` relatif à la racine du dépôt (`""` ou `.agents/memory`)
    pub repo_rel: String,
    /// le `ai:` du dossier (réglages)
    pub ai: Option<Ai>,
    /// le dossier n'a pas pu être ouvert (clone impossible…) : pourquoi
    pub problem: Option<String>,
}

impl Folder {
    pub fn name(&self) -> &str {
        &self.cfg.name
    }

    /// Le chemin d'une note dans le dépôt.
    /// Le chemin d'une note dans le dépôt (le dossier de mémoire peut être une partie du dépôt : `subdir`).
    pub fn repo_path(&self, rel: &str) -> String {
        if self.repo_rel.is_empty() {
            rel.to_string()
        } else {
            format!("{}/{rel}", self.repo_rel)
        }
    }
}

/// Ce qu'un passage de l'index a fait.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Refreshed {
    pub added: usize,
    pub updated: usize,
    pub removed: usize,
}

/// Une note lue pour un lecteur.
#[derive(Clone, Debug)]
pub struct NoteView {
    pub folder: String,
    pub path: String,
    pub title: String,
    pub front: Front,
    /// le texte (sans l'en-tête), ou celui de la section demandée
    pub text: String,
    /// les titres des sections de la note
    pub sections: Vec<String>,
    pub links: Links,
}

impl NoteView {
    /// Le nom complet, `dossier:chemin`.
    pub fn name(&self) -> String {
        format!("{}:{}", self.folder, self.path)
    }
}

/// Un lien d'une note : sa cible écrite et la note trouvée (`None` : lien cassé).
#[derive(Clone, Debug, PartialEq)]
pub struct LinkTo {
    pub target: String,
    pub note: Option<Meta>,
}

/// Les liens d'une note et ses rétroliens.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Links {
    pub out: Vec<LinkTo>,
    pub back: Vec<Meta>,
}

/// Le vocabulaire (§2.4) : les étiquettes et leur nombre de notes, les synonymes.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Vocabulary {
    pub tags: Vec<(String, i64)>,
    pub synonyms: Vec<(String, Vec<String>)>,
}

/// Une proposition d'un agent (§7, `memory_propose`).
#[derive(Clone, Debug, Default)]
pub struct Proposal {
    pub title: String,
    pub body: String,
    pub kind: Option<String>,
    pub domains: Vec<String>,
    pub projects: Vec<String>,
    pub tags: Vec<String>,
    pub lang: Option<String>,
    /// la note qu'elle corrige ou remplace
    pub replaces: Option<String>,
    /// la séance d'où elle vient
    pub session: Option<String>,
}

/// Où est allée une proposition.
#[derive(Clone, Debug, PartialEq)]
pub struct Proposed {
    pub folder: String,
    pub path: String,
    /// acceptée sans relire (l'agent est dans `review.auto_accept`)
    pub accepted: bool,
}

/// D'où vient le `ai:` d'une note.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum AiOrigin {
    /// son en-tête
    Own,
    /// la catégorie (le dossier relatif) dont le `_summary.md` ou le `_category.md` le dit
    Category(String),
    /// le réglage du dossier de mémoire (`ai =` de config.toml)
    Folder,
    /// la règle par défaut (§2.3 : `personal/` et les catégories inconnues privées, le reste pour l'IA)
    Default,
}

/// Ce qui attend dans « À relire ».
#[derive(Clone, Debug, PartialEq)]
pub enum ReviewItem {
    /// une proposition d'agent dans `inbox/`
    Proposal { folder: String, path: String, title: String, author: String, replaces: Option<String> },
    /// une copie en conflit d'un service de synchronisation (« note (1).md »)
    SyncCopy { folder: String, path: String, original: String },
    /// une note en conflit dans un dépôt git
    GitConflict { folder: String, conflict: Conflict },
}

/// Un point relevé par `check`.
#[derive(Clone, Debug, PartialEq)]
pub struct Issue {
    pub what: &'static str,
    /// la note (`dossier:chemin`), vide pour un point d'ensemble
    pub note: String,
    pub detail: String,
}

/// Le moteur ouvert.
pub struct Memory {
    pub places: Places,
    pub config: Config,
    pub folders: Vec<Folder>,
    index: Index,
    synonyms: Synonyms,
    /// ce qui n'a pas empêché d'ouvrir, mais qu'il faut dire (un dossier introuvable, un clone raté…)
    pub warnings: Vec<String>,
    /// le temps d'attente du verrou d'un dossier
    pub lock_wait: Duration,
}

/// Le nom donné aux écritures dans les verrous et les commits.
fn who(author: &str) -> String {
    if author.is_empty() {
        "cortex".into()
    } else {
        author.trim_start_matches('@').to_string()
    }
}

/// « note (1).md », « note (conflicted copy 2026-12-04).md », « note.sync-conflict-20261204-1200.md » : le nom de
/// l'original, si c'est une copie en conflit d'un service de synchronisation.
fn conflict_original(file: &str) -> Option<String> {
    let stem = file.strip_suffix(".md")?;
    if let Some(i) = stem.find(".sync-conflict-") {
        return Some(format!("{}.md", &stem[..i]));
    }
    let open = stem.rfind(" (")?;
    let inner = stem[open + 2..].strip_suffix(')')?;
    let lower = inner.to_lowercase();
    if inner.chars().all(|c| c.is_ascii_digit())
        || lower.contains("conflict")
        || lower.contains("conflit")
        || lower.contains("copie en conflit")
    {
        return Some(format!("{}.md", &stem[..open]));
    }
    None
}

impl Memory {
    /// Ouvre la mémoire de ces réglages : les dossiers (un dépôt déclaré et absent est cloné), l'index (créé s'il
    /// manque), puis un passage de l'index.
    pub fn open(places: Places, config: Config) -> Result<Memory> {
        fs::create_dir_all(&places.data_dir).map_err(|e| io(&places.data_dir, e))?;
        let index = Index::open(&places.index_file())?;
        Self::with_index(places, config, index)
    }

    /// Comme `open`, avec un index en mémoire (essais, ou un disque en lecture seule).
    pub fn open_in_memory(places: Places, config: Config) -> Result<Memory> {
        Self::with_index(places, config, Index::open_in_memory()?)
    }

    fn with_index(places: Places, config: Config, index: Index) -> Result<Memory> {
        let mut m = Memory {
            places,
            config,
            folders: Vec::new(),
            index,
            synonyms: Synonyms::default(),
            warnings: Vec::new(),
            lock_wait: Duration::from_secs(10),
        };
        m.folders = m.config.folders.clone().into_iter().map(|c| m.open_folder(c)).collect();
        for f in &m.folders {
            if let Some(p) = &f.problem {
                m.warnings.push(format!("dossier « {} » : {p}", f.name()));
            }
        }
        // un dossier retiré des réglages sort de l'index
        let names: Vec<String> = m.folders.iter().map(|f| f.cfg.name.clone()).collect();
        for old in m.index.folders()? {
            if !names.contains(&old) {
                m.index.remove_folder(&old)?;
            }
        }
        m.refresh()?;
        Ok(m)
    }

    fn open_folder(&self, cfg: FolderConfig) -> Folder {
        let base = match &cfg.path {
            Some(p) => self.places.expand(p),
            None => self.places.data_dir.join("repos").join(&cfg.name),
        };
        let mut problem = None;
        let mut repo = None;
        if let Some(url) = &cfg.git {
            if base.join(".git").exists() {
                repo = Repo::at(&base);
            } else {
                let empty = fs::read_dir(&base).map(|mut d| d.next().is_none()).unwrap_or(true);
                if !empty {
                    problem = Some(format!("{} existe et n'est pas un clone de {url}", base.display()));
                } else {
                    match git::clone(url, &base, cfg.branch.as_deref()) {
                        Ok(r) => repo = Some(r),
                        Err(e) => problem = Some(e.to_string()),
                    }
                }
            }
        } else {
            repo = Repo::at(&base);
        }
        let root = if cfg.subdir.is_empty() { base.clone() } else { from_slash(&base, &cfg.subdir) };
        if problem.is_none() && !root.exists() {
            if cfg.write {
                if let Err(e) = fs::create_dir_all(&root) {
                    problem = Some(format!("{} : {e}", root.display()));
                }
            } else {
                problem = Some(format!("{} n'existe pas", root.display()));
            }
        }
        let ai = cfg.ai.as_deref().and_then(Ai::from_text);
        Folder { repo_rel: cfg.subdir.trim_matches('/').to_string(), cfg, root, repo, ai, problem }
    }

    fn folder(&self, name: &str) -> Result<&Folder> {
        self.folders.iter().find(|f| f.cfg.name == name).ok_or_else(|| Error::Invalid(format!("pas de dossier « {name} »")))
    }

    fn folder_names(&self) -> Vec<String> {
        self.folders.iter().map(|f| f.cfg.name.clone()).collect()
    }

    pub fn synonyms(&self) -> &Synonyms {
        &self.synonyms
    }

    pub fn index(&self) -> &Index {
        &self.index
    }

    // ---- l'index tenu à jour -----------------------------------------------------------------------------------

    /// Refait tout l'index depuis les fichiers.
    pub fn reindex(&mut self) -> Result<Refreshed> {
        for f in self.index.folders()? {
            self.index.remove_folder(&f)?;
        }
        self.refresh()
    }

    /// Relit ce qui a changé dans les dossiers depuis le dernier passage (date et taille des fichiers).
    pub fn refresh(&mut self) -> Result<Refreshed> {
        // les synonymes d'abord : s'ils ont changé, toutes les étiquettes sont à refaire
        let mut syn = Synonyms::default();
        let mut sig = String::new();
        for f in &self.folders {
            if let Ok(t) = fs::read_to_string(f.root.join("tags.md")) {
                syn.add_file(&t);
                sig.push_str(&t);
            }
        }
        let sig = format!("{:016x}", fnv(sig.as_bytes()));
        let all = self.index.get_kv("synonyms")?.as_deref() != Some(sig.as_str());
        self.synonyms = syn;
        let mut rep = Refreshed::default();
        self.index.begin()?;
        let res = (|| -> Result<()> {
            for i in 0..self.folders.len() {
                let r = self.refresh_folder(i, all)?;
                rep.added += r.added;
                rep.updated += r.updated;
                rep.removed += r.removed;
            }
            self.index.set_kv("synonyms", &sig)?;
            Ok(())
        })();
        self.index.end()?;
        res?;
        Ok(rep)
    }

    fn refresh_folder(&mut self, i: usize, all: bool) -> Result<Refreshed> {
        let f = self.folders[i].clone();
        let mut rep = Refreshed::default();
        if f.problem.is_some() {
            return Ok(rep);
        }
        let mut files = Vec::new();
        walk(&f.root, &f.root, &mut files);
        let known = self.index.stats(&f.cfg.name)?;
        let mut changed_category = false;
        let mut seen = std::collections::HashSet::new();
        for (rel, mtime, size) in &files {
            seen.insert(rel.clone());
            let fresh = known.get(rel).map(|(m, s)| m == mtime && s == size).unwrap_or(false);
            if fresh && !all {
                continue;
            }
            let path = from_slash(&f.root, rel);
            let Ok(text) = fs::read_to_string(&path) else { continue }; // un fichier pas encore descendu : plus tard
            let row = self.row(&f, rel, &text, *mtime, *size);
            if is_category(rel) {
                changed_category = true;
            }
            if known.contains_key(rel) {
                rep.updated += 1;
            } else {
                rep.added += 1;
            }
            self.index.upsert(&row)?;
        }
        for rel in known.keys() {
            if !seen.contains(rel) {
                if is_category(rel) {
                    changed_category = true;
                }
                self.index.remove(&f.cfg.name, rel)?;
                rep.removed += 1;
            }
        }
        if changed_category || rep.added + rep.updated > 0 {
            self.resolve_ai(&f)?;
        }
        Ok(rep)
    }

    /// Recalcule le `ai:` hérité de chaque note du dossier (§2.3).
    fn resolve_ai(&mut self, f: &Folder) -> Result<()> {
        let cats = self.index.category_ai(&f.cfg.name)?;
        for (path, own, cur) in self.index.own_ai(&f.cfg.name)? {
            let ai = inherited_ai(&path, &own, &cats, f.ai.as_ref());
            if ai != cur {
                self.index.set_ai(&f.cfg.name, &path, &ai)?;
            }
        }
        Ok(())
    }

    /// La ligne de l'index d'une note.
    fn row(&self, f: &Folder, rel: &str, text: &str, mtime: i64, size: i64) -> NoteRow {
        let note = Note::parse(text);
        let file = rel.rsplit('/').next().unwrap_or(rel);
        let stem = file.trim_end_matches(".md");
        let fm = &note.front;
        let mut kind = fm.text("type");
        if file == "SKILL.md" {
            // une compétence (format des compétences des agents : name, description)
            kind = "skill".into();
        } else if kind.is_empty() {
            kind = if file == "_summary.md" { "summary".into() } else { "note".into() };
        }
        let day = date::iso(mtime.div_euclid(86400));
        let valid = !matches!(fm.text("valid").to_lowercase().as_str(), "false" | "no" | "non");
        let mut lang = fm.text("lang");
        if lang.is_empty() && kind == "snippet" {
            lang = code_blocks(&note.body).first().map(|c| c.lang.clone()).unwrap_or_default();
        }
        let mut domains: Vec<String> = fm.list("domains").iter().map(|d| d.trim().to_lowercase()).collect();
        let mut projects: Vec<String> = fm.list("projects").iter().map(|p| p.trim().to_lowercase()).collect();
        let parts: Vec<&str> = rel.split('/').collect();
        if parts.len() > 2 && parts[0] == "domains" {
            for d in &parts[1..parts.len() - 1] {
                domains.push(d.to_lowercase());
            }
        }
        if parts.len() > 2 && parts[0] == "projects" {
            projects.push(parts[1].to_lowercase());
        }
        dedup(&mut domains);
        dedup(&mut projects);
        let conflict_of = conflict_original(file)
            .map(|o| match rel.rsplit_once('/') {
                Some((dir, _)) => format!("{dir}/{o}"),
                None => o,
            })
            .filter(|o| from_slash(&f.root, o).exists())
            .unwrap_or_default();
        let title = match (file, fm.text("name")) {
            ("SKILL.md", n) if fm.text("title").is_empty() && !n.is_empty() => n,
            ("SKILL.md", _) if fm.text("title").is_empty() => {
                rel.rsplit('/').nth(1).unwrap_or(stem).to_string()
            }
            _ => note.title(stem),
        };
        NoteRow {
            folder: f.cfg.name.clone(),
            path: rel.to_string(),
            title,
            kind,
            author: fm.text("author"),
            created: Some(fm.text("created")).filter(|s| !s.is_empty()).unwrap_or_else(|| day.clone()),
            updated: Some(fm.text("updated")).filter(|s| !s.is_empty()).unwrap_or(day),
            valid,
            ai_own: Ai::from_value(fm.get("ai")).map(|a| a.encode()).unwrap_or_default(),
            ai: String::new(), // résolu après le passage (resolve_ai)
            lang,
            tags: self.synonyms.canonical_all(&note.tags()),
            domains,
            projects,
            links: note.links().into_iter().map(|l| l.target).collect(),
            sections: note.sections().into_iter().map(|s| (s.heading, s.start, s.len)).collect(),
            conflict_of,
            body: note.body,
            mtime,
            size,
        }
    }

    // ---- lire --------------------------------------------------------------------------------------------------

    /// Trouve une note par son nom : `dossier:chemin`, `chemin` (le premier dossier qui l'a), avec ou sans `.md`, ou
    /// un nom de fichier seul comme un lien d'Obsidian. Un agent ne trouve pas ce qu'il ne voit pas.
    pub fn resolve(&self, name: &str, viewer: &Viewer) -> Result<Meta> {
        let name = name.trim().trim_start_matches('/');
        let (folders, rest) = match name.split_once(':') {
            Some((f, r)) if self.folders.iter().any(|x| x.cfg.name == f) => (vec![f.to_string()], r),
            _ => (self.folder_names(), name),
        };
        let path = if rest.ends_with(".md") { rest.to_string() } else { format!("{rest}.md") };
        for f in &folders {
            if let Some(m) = self.index.meta(f, &path)? {
                if Ai::decode(&m.ai).allows(viewer) {
                    return Ok(m);
                }
            }
        }
        for m in self.index.find_by_name(rest, &folders)? {
            if folders.contains(&m.folder) && Ai::decode(&m.ai).allows(viewer) {
                return Ok(m);
            }
        }
        Err(Error::NotFound(name.to_string()))
    }

    /// Le texte d'une note, ou d'une de ses sections, avec ses liens.
    pub fn read(&self, name: &str, section: Option<&str>, viewer: &Viewer) -> Result<NoteView> {
        let m = self.resolve(name, viewer)?;
        let f = self.folder(&m.folder)?;
        let path = from_slash(&f.root, &m.path);
        let text = fs::read_to_string(&path).map_err(|e| io(&path, e))?;
        let note = Note::parse(&text);
        let body = match section {
            Some(s) => note
                .section_text(s)
                .ok_or_else(|| Error::NotFound(format!("{}:{} § {s}", m.folder, m.path)))?
                .to_string(),
            None => note.body.clone(),
        };
        let links = self.links_of(&m, viewer)?;
        Ok(NoteView {
            folder: m.folder.clone(),
            path: m.path.clone(),
            title: m.title.clone(),
            sections: note.sections().into_iter().map(|s| s.heading).collect(),
            front: note.front,
            text: body,
            links,
        })
    }

    /// Le texte complet d'une note (en-tête compris), pour l'éditeur : seulement pour la personne.
    pub fn read_raw(&self, folder: &str, path: &str) -> Result<String> {
        let f = self.folder(folder)?;
        let p = from_slash(&f.root, path);
        fs::read_to_string(&p).map_err(|e| io(&p, e))
    }

    /// Les liens et rétroliens d'une note.
    pub fn links(&self, name: &str, viewer: &Viewer) -> Result<Links> {
        let m = self.resolve(name, viewer)?;
        self.links_of(&m, viewer)
    }

    fn resolve_link(&self, from_folder: &str, target: &str, viewer: &Viewer) -> Option<Meta> {
        // un lien sans dossier cherche d'abord dans le dossier de la note
        let mut order = vec![from_folder.to_string()];
        order.extend(self.folder_names().into_iter().filter(|f| f != from_folder));
        let (folders, rest) = match target.split_once(':') {
            Some((f, r)) if self.folders.iter().any(|x| x.cfg.name.eq_ignore_ascii_case(f)) => (vec![f.to_string()], r),
            _ => (order, target),
        };
        self.index
            .find_by_name(rest, &folders)
            .ok()?
            .into_iter()
            .find(|m| folders.contains(&m.folder) && Ai::decode(&m.ai).allows(viewer))
    }

    fn links_of(&self, m: &Meta, viewer: &Viewer) -> Result<Links> {
        let mut out = Vec::new();
        for target in self.index.links_of(&m.folder, &m.path)? {
            let note = self.resolve_link(&m.folder, &target, viewer);
            out.push(LinkTo { target, note });
        }
        let pp = m.path.trim_end_matches(".md").to_lowercase();
        let stem = pp.rsplit('/').next().unwrap_or(&pp).to_string();
        // les liens par le chemin, par le nom du fichier, ou par le titre (à la Obsidian)
        let mut names = vec![pp.clone(), stem, format!("{}:{pp}", m.folder.to_lowercase())];
        let title = m.title.to_lowercase();
        if !title.is_empty() && !names.contains(&title) {
            names.push(title);
        }
        let mut back = Vec::new();
        for src in self.index.linking_to(&names)? {
            if !Ai::decode(&src.ai).allows(viewer) || (src.folder == m.folder && src.path == m.path) {
                continue;
            }
            // le lien de cette note mène-t-il bien ici (deux notes du même nom) ?
            let hits = self.index.links_of(&src.folder, &src.path)?.into_iter().any(|t| {
                names.contains(&t)
                    && self
                        .resolve_link(&src.folder, &t, &Viewer::User)
                        .map(|r| r.folder == m.folder && r.path == m.path)
                        .unwrap_or(false)
            });
            if hits {
                back.push(src);
            }
        }
        Ok(Links { out, back })
    }

    /// Cherche (§3.2). Les étiquettes de la requête passent par les synonymes.
    pub fn search(&self, q: &Query) -> Result<Vec<Hit>> {
        let mut q = q.clone();
        q.tags = self.synonyms.canonical_all(&q.tags);
        Ok(self.index.search(&q)?)
    }

    /// Le code d'un bout de code : sa langue et son texte (le premier bloc de code de la note).
    pub fn snippet(&self, name: &str, viewer: &Viewer) -> Result<(String, String)> {
        let v = self.read(name, None, viewer)?;
        let block = code_blocks(&v.text).into_iter().next().ok_or_else(|| Error::NotFound(format!("{} : pas de bloc de code", v.name())))?;
        let lang = Some(v.front.text("lang")).filter(|l| !l.is_empty()).unwrap_or(block.lang);
        Ok((lang, block.code))
    }

    /// Le vocabulaire.
    pub fn vocabulary(&self, viewer: &Viewer) -> Result<Vocabulary> {
        Ok(Vocabulary { tags: self.index.tag_counts(viewer)?, synonyms: self.synonyms.groups.clone() })
    }

    /// Les notes d'un lecteur dont le chemin commence par `prefix` (l'arbre de l'app).
    pub fn list(&self, viewer: &Viewer, prefix: &str) -> Result<Vec<Meta>> {
        Ok(self.index.list(viewer, prefix)?)
    }

    /// Ce qu'un lecteur verrait d'une note (le badge « vu par l'IA »).
    pub fn visibility(&self, folder: &str, path: &str) -> Result<Ai> {
        let m = self.index.meta(folder, path)?.ok_or_else(|| Error::NotFound(format!("{folder}:{path}")))?;
        Ok(Ai::decode(&m.ai))
    }

    // ---- écrire ------------------------------------------------------------------------------------------------

    /// Écrit une note (créée ou remplacée) sous le verrou du dossier, la met dans l'index, et fait un commit si le
    /// dossier est un dépôt.
    pub fn write(&mut self, folder: &str, path: &str, note: &Note, author: &str) -> Result<()> {
        self.write_notes(folder, &[(path.to_string(), Some(note.clone()))], &format!("memory : {} ({})", note_title(note, path), who(author)), author)
    }

    /// Retire une note.
    pub fn delete(&mut self, folder: &str, path: &str, author: &str) -> Result<()> {
        self.write_notes(folder, &[(path.to_string(), None)], &format!("memory : retire {path} ({})", who(author)), author)
    }

    /// Plusieurs écritures de notes (`None` : retirer) en un seul commit.
    pub fn write_notes(&mut self, folder: &str, changes: &[(String, Option<Note>)], message: &str, author: &str) -> Result<()> {
        for (path, _) in changes {
            if !path.ends_with(".md") {
                return Err(Error::Invalid(format!("chemin de note invalide : {path}")));
            }
        }
        let files: Vec<(String, Option<Vec<u8>>)> =
            changes.iter().map(|(p, n)| (p.clone(), n.as_ref().map(|n| n.render().into_bytes()))).collect();
        self.write_files(folder, &files, message, author)
    }

    /// Plusieurs écritures de fichiers quelconques (les fichiers joints d'une compétence…) en un seul commit.
    pub fn write_files(&mut self, folder: &str, changes: &[(String, Option<Vec<u8>>)], message: &str, author: &str) -> Result<()> {
        self.write_files_ex(folder, changes, message, author, true)
    }

    /// Enregistre une note que la personne est en train d'écrire (l'app, à chaque pause) : le fichier et l'index,
    /// sans commit ; `commit_note` fait le commit quand elle quitte la note (un commit par passage, pas par pause).
    pub fn save(&mut self, folder: &str, path: &str, note: &Note, author: &str) -> Result<()> {
        if !path.ends_with(".md") {
            return Err(Error::Invalid(format!("chemin de note invalide : {path}")));
        }
        self.write_files_ex(folder, &[(path.to_string(), Some(note.render().into_bytes()))], "", author, false)
    }

    /// Le commit d'une note enregistrée par `save` (rien si le dossier n'est pas un dépôt ou si rien n'a changé) ;
    /// vrai si un commit a été fait.
    pub fn commit_note(&mut self, folder: &str, path: &str, title: &str, author: &str) -> Result<bool> {
        let f = self.folder(folder)?.clone();
        let Some(repo) = &f.repo else { return Ok(false) };
        let message = format!("memory : {title} ({})", who(author));
        Ok(matches!(repo.commit(&[f.repo_path(path)], &message)?, crate::git::Committed::Done))
    }

    /// L'historique git d'une note : (commit, date ISO, auteur, message), du plus récent ; vide hors d'un dépôt.
    pub fn history(&self, folder: &str, path: &str, max: usize) -> Result<Vec<(String, String, String, String)>> {
        let f = self.folder(folder)?;
        match &f.repo {
            Some(r) => Ok(r.log(&f.repo_path(path), max)?),
            None => Ok(Vec::new()),
        }
    }

    /// D'où vient le `ai:` d'une note (le badge « hérité de… » de l'app).
    pub fn ai_origin(&self, folder: &str, path: &str) -> Result<(Ai, AiOrigin)> {
        let f = self.folder(folder)?;
        let own = self.index.own_ai(folder)?.into_iter().find(|(p, _, _)| p == path).map(|(_, own, _)| own).unwrap_or_default();
        if !own.is_empty() {
            return Ok((Ai::decode(&own), AiOrigin::Own));
        }
        let cats = self.index.category_ai(folder)?;
        let mut dir = path.rsplit_once('/').map(|(d, _)| d).unwrap_or("");
        loop {
            if let Some(ai) = cats.get(dir) {
                if !(path.ends_with("/_summary.md") || path.ends_with("/_category.md")) || dir != path.rsplit_once('/').map_or("", |(d, _)| d) {
                    return Ok((Ai::decode(ai), AiOrigin::Category(dir.to_string())));
                }
            }
            if dir.is_empty() {
                break;
            }
            dir = dir.rsplit_once('/').map(|(d, _)| d).unwrap_or("");
        }
        Ok(match &f.ai {
            Some(ai) => (ai.clone(), AiOrigin::Folder),
            None => (default_for(path), AiOrigin::Default),
        })
    }

    fn write_files_ex(&mut self, folder: &str, changes: &[(String, Option<Vec<u8>>)], message: &str, author: &str, commit: bool) -> Result<()> {
        let f = self.folder(folder)?.clone();
        if !f.cfg.write {
            return Err(Error::ReadOnly(folder.into()));
        }
        if let Some(p) = &f.problem {
            return Err(Error::Io(format!("dossier « {folder} » : {p}")));
        }
        for (path, _) in changes {
            if !safe_rel(path) {
                return Err(Error::Invalid(format!("chemin invalide : {path}")));
            }
        }
        let lock = FolderLock::acquire(&f.root, &who(author), self.lock_wait).map_err(|e| io(&f.root, e))?;
        let mut repo_paths = Vec::new();
        for (path, note) in changes {
            let file = from_slash(&f.root, path);
            match note {
                Some(bytes) => write_atomic(&file, bytes).map_err(|e| io(&file, e))?,
                None => match fs::remove_file(&file) {
                    Ok(()) => {}
                    Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
                    Err(e) => return Err(io(&file, e)),
                },
            }
            repo_paths.push(f.repo_path(path));
        }
        let committed = match &f.repo {
            Some(r) if commit => r.commit(&repo_paths, message).map(|_| ()),
            _ => Ok(()),
        };
        drop(lock);
        // l'index suit les fichiers, même si git a échoué ; en une transaction (un import : des milliers de notes)
        let i = self.folders.iter().position(|x| x.cfg.name == folder).unwrap();
        self.index.begin()?;
        let res = self.refresh_folder(i, false);
        self.index.end()?;
        res?;
        committed?;
        Ok(())
    }

    /// Écrit des fichiers et met l'index à jour, sans commit : un import par morceaux (`import::CopyJob`) les
    /// enregistre à la fin par `commit_files`.
    pub fn write_files_uncommitted(&mut self, folder: &str, changes: &[(String, Option<Vec<u8>>)], author: &str) -> Result<()> {
        self.write_files_ex(folder, changes, "", author, false)
    }

    /// Le commit de ces chemins (du dossier) ; rien hors d'un dépôt.
    pub fn commit_files(&mut self, folder: &str, paths: &[String], message: &str) -> Result<()> {
        let f = self.folder(folder)?.clone();
        let Some(repo) = &f.repo else { return Ok(()) };
        let _lock = FolderLock::acquire(&f.root, "commit", self.lock_wait).map_err(|e| io(&f.root, e))?;
        let repo_paths: Vec<String> = paths.iter().map(|p| f.repo_path(p)).collect();
        repo.commit(&repo_paths, message)?;
        Ok(())
    }

    /// Crée une note de la personne : l'en-tête de départ (titre, genre, auteur, dates), le chemin dérivé du titre
    /// dans `dir` s'il n'est pas donné. Rend son chemin.
    pub fn create(&mut self, folder: &str, dir: &str, title: &str, kind: &str, body: &str, author: &str) -> Result<String> {
        let f = self.folder(folder)?;
        let dir = dir.trim_matches('/');
        let path = unique_path(&f.root, dir, &slug(title));
        let today = date::iso(date::today());
        let mut front = Front::default();
        front.set_text("title", title);
        front.set_text("type", if kind.is_empty() { "note" } else { kind });
        front.set_text("author", author);
        front.set_text("created", &today);
        front.set_text("updated", &today);
        let note = Note { front, body: body.to_string() };
        self.write(folder, &path, &note, author)?;
        Ok(path)
    }

    // ---- propositions et « À relire » (§7) ---------------------------------------------------------------------

    /// Le dossier qui reçoit les propositions : celui marqué `inbox`, sinon le premier où l'on peut écrire.
    fn inbox_folder(&self) -> Result<&Folder> {
        self.folders
            .iter()
            .find(|f| f.cfg.inbox && f.cfg.write && f.problem.is_none())
            .or_else(|| self.folders.iter().find(|f| f.cfg.write && f.problem.is_none()))
            .ok_or_else(|| Error::ReadOnly("aucun dossier".into()))
    }

    /// Une proposition d'agent : refusée si elle contient un secret ; sinon une note dans `inbox/`, ou acceptée tout
    /// de suite si l'agent est de confiance et qu'elle ne remplace pas la note d'une personne.
    pub fn propose(&mut self, p: &Proposal, agent: &str) -> Result<Proposed> {
        if p.title.trim().is_empty() {
            return Err(Error::Invalid("une proposition a besoin d'un titre".into()));
        }
        if let Some(why) = secrets::find(&format!("{}\n{}", p.title, p.body)) {
            return Err(Error::Refused(format!("la proposition contient ce qui ressemble à un secret ({why}) ; rien n'est écrit")));
        }
        let viewer = Viewer::agent(agent);
        let replaces = match &p.replaces {
            Some(r) => {
                let m = self.resolve(r, &viewer)?;
                Some(m)
            }
            None => None,
        };
        let today = date::iso(date::today());
        let mut front = Front::default();
        front.set_text("title", p.title.trim());
        front.set_text("type", p.kind.as_deref().unwrap_or("note"));
        if !p.domains.is_empty() {
            front.set_list("domains", &p.domains);
        }
        if !p.projects.is_empty() {
            front.set_list("projects", &p.projects);
        }
        if !p.tags.is_empty() {
            front.set_list("tags", &p.tags);
        }
        if let Some(l) = &p.lang {
            front.set_text("lang", l);
        }
        front.set_text("author", agent);
        front.set_text("created", &today);
        front.set_text("updated", &today);
        front.set("ai", Ai::Yes.to_value());
        if let Some(m) = &replaces {
            front.set_text("replaces", &format!("{}:{}", m.folder, m.path));
        }
        if let Some(s) = &p.session {
            front.set_text("session", s);
        }
        let mut body = p.body.clone();
        if !body.ends_with('\n') {
            body.push('\n');
        }
        let note = Note { front, body };
        let f = self.inbox_folder()?.clone();
        let path = unique_path(&f.root, "inbox", &format!("{today}-{}", slug(&p.title)));
        let human_replaced = replaces.as_ref().map(|m| m.author.starts_with('@')).unwrap_or(false);
        self.write(&f.cfg.name, &path, &note, agent)?;
        if self.config.review.auto_accept.iter().any(|a| a == agent) && !human_replaced {
            let (folder, path) = self.accept(&f.cfg.name, &path, None, None)?;
            return Ok(Proposed { folder, path, accepted: true });
        }
        Ok(Proposed { folder: f.cfg.name.clone(), path, accepted: false })
    }

    /// Ce qui attend dans « À relire » : les propositions, les copies en conflit, les conflits git.
    pub fn review(&self) -> Result<Vec<ReviewItem>> {
        let mut out = Vec::new();
        for m in self.index.list(&Viewer::User, "inbox/")? {
            let raw = self.read_raw(&m.folder, &m.path).unwrap_or_default();
            let n = Note::parse(&raw);
            out.push(ReviewItem::Proposal {
                folder: m.folder,
                path: m.path,
                title: m.title,
                author: m.author,
                replaces: Some(n.front.text("replaces")).filter(|s| !s.is_empty()),
            });
        }
        for m in self.index.list(&Viewer::User, "")? {
            if !m.conflict_of.is_empty() {
                out.push(ReviewItem::SyncCopy { folder: m.folder, path: m.path, original: m.conflict_of });
            }
        }
        for f in &self.folders {
            if let Some(r) = &f.repo {
                if r.merging() {
                    for c in r.conflicts()? {
                        out.push(ReviewItem::GitConflict { folder: f.cfg.name.clone(), conflict: c });
                    }
                }
            }
        }
        Ok(out)
    }

    /// Accepte une proposition, telle quelle ou corrigée (`body`), à sa place (`dest` ; sinon la note qu'elle
    /// remplace, ou `projects/<projet>/`, `domains/<domaine>/`, `domains/divers/` d'après son en-tête). Rend le dossier
    /// et le chemin de la note.
    pub fn accept(&mut self, folder: &str, inbox_path: &str, body: Option<&str>, dest: Option<&str>) -> Result<(String, String)> {
        if !inbox_path.starts_with("inbox/") {
            return Err(Error::Invalid(format!("{inbox_path} n'est pas une proposition")));
        }
        let raw = self.read_raw(folder, inbox_path)?;
        let mut note = Note::parse(&raw);
        if let Some(b) = body {
            note.body = b.to_string();
        }
        let replaces = note.front.text("replaces");
        note.front.remove("replaces");
        note.front.set_text("updated", &date::iso(date::today()));
        let author = note.front.text("author");
        let (dfolder, dpath) = if let Some(d) = dest {
            match d.split_once(':') {
                Some((f, p)) => (f.to_string(), p.to_string()),
                None => (folder.to_string(), d.to_string()),
            }
        } else if let Some((f, p)) = replaces.split_once(':') {
            // remplacer : garder la date de création de l'original
            if let Ok(old) = self.read_raw(f, p) {
                let created = Note::parse(&old).front.text("created");
                if !created.is_empty() {
                    note.front.set_text("created", &created);
                }
            }
            (f.to_string(), p.to_string())
        } else {
            let dir = match (note.front.list("projects").first(), note.front.list("domains").first()) {
                (Some(p), _) => format!("projects/{}", slug(p)),
                (None, Some(d)) => format!("domains/{}", slug(d)),
                _ => "domains/divers".to_string(),
            };
            let f = self.folder(folder)?;
            (folder.to_string(), unique_path(&f.root, &dir, &slug(&note.title("note"))))
        };
        let message = format!("memory : {} ({})", note_title(&note, &dpath), who(&author));
        if dfolder == folder {
            self.write_notes(folder, &[(dpath.clone(), Some(note)), (inbox_path.to_string(), None)], &message, &author)?;
        } else {
            self.write_notes(&dfolder, &[(dpath.clone(), Some(note))], &message, &author)?;
            self.write_notes(folder, &[(inbox_path.to_string(), None)], &message, &author)?;
        }
        Ok((dfolder, dpath))
    }

    /// Refuse une proposition (git en garde la trace).
    pub fn reject(&mut self, folder: &str, inbox_path: &str) -> Result<()> {
        if !inbox_path.starts_with("inbox/") {
            return Err(Error::Invalid(format!("{inbox_path} n'est pas une proposition")));
        }
        let title = self.index.meta(folder, inbox_path)?.map(|m| m.title).unwrap_or_default();
        self.write_notes(folder, &[(inbox_path.to_string(), None)], &format!("memory : refusé « {title} »"), "@user")
    }

    /// Règle une copie en conflit d'un service de synchronisation : `text` devient l'original (une des deux
    /// versions, ou leur fusion), la copie est retirée.
    pub fn resolve_copy(&mut self, folder: &str, copy: &str, text: &str) -> Result<()> {
        let m = self.index.meta(folder, copy)?.ok_or_else(|| Error::NotFound(copy.into()))?;
        if m.conflict_of.is_empty() {
            return Err(Error::Invalid(format!("{copy} n'est pas une copie en conflit")));
        }
        let note = Note::parse(text);
        self.write_notes(
            folder,
            &[(m.conflict_of.clone(), Some(note)), (copy.to_string(), None)],
            &format!("memory : conflit réglé sur {}", m.conflict_of),
            "@user",
        )
    }

    // ---- contrôle ----------------------------------------------------------------------------------------------

    /// Ce qui mérite d'être regardé (`cortex check`) : liens cassés, résumés trop longs, étiquettes hors du
    /// vocabulaire de `tags.md`, compétences sans description, ce qui attend dans « À relire ».
    pub fn check(&self) -> Result<Vec<Issue>> {
        let mut out = Vec::new();
        let user = Viewer::User;
        let all = self.index.list(&user, "")?;
        for m in &all {
            for l in self.links_of(m, &user)?.out {
                if l.note.is_none() {
                    out.push(Issue { what: "lien cassé", note: format!("{}:{}", m.folder, m.path), detail: format!("[[{}]]", l.target) });
                }
            }
            if m.path.ends_with("/_summary.md") {
                let raw = self.read_raw(&m.folder, &m.path).unwrap_or_default();
                let n = Note::parse(&raw);
                let words = n.body.split_whitespace().count();
                let budget = n.front.text("budget").parse::<usize>().ok().unwrap_or(if m.path.starts_with("projects/") { 6000 } else { 1500 });
                if words > budget {
                    out.push(Issue { what: "résumé trop long", note: format!("{}:{}", m.folder, m.path), detail: format!("{words} mots pour {budget}") });
                }
            }
            if m.kind == "skill" {
                let raw = self.read_raw(&m.folder, &m.path).unwrap_or_default();
                if Note::parse(&raw).front.text("description").trim().is_empty() {
                    out.push(Issue { what: "compétence sans description", note: format!("{}:{}", m.folder, m.path), detail: String::new() });
                }
            }
        }
        if !self.synonyms.groups.is_empty() {
            for (tag, n) in self.index.tag_counts(&user)? {
                if !self.synonyms.groups.iter().any(|(h, _)| *h == tag) {
                    out.push(Issue { what: "étiquette hors vocabulaire", note: String::new(), detail: format!("{tag} ({n} notes)") });
                }
            }
        }
        let waiting = self.review()?.len();
        if waiting > 0 {
            out.push(Issue { what: "à relire", note: String::new(), detail: format!("{waiting} élément(s)") });
        }
        Ok(out)
    }

    // ---- git ---------------------------------------------------------------------------------------------------

    /// Synchronise un dossier qui est un dépôt (`git =`), puis relit ce qui a changé.
    pub fn sync(&mut self, folder: &str) -> Result<SyncReport> {
        self.commit_tasks()?;
        let f = self.folder(folder)?.clone();
        let repo = f.repo.as_ref().ok_or_else(|| Error::Invalid(format!("« {folder} » n'est pas un dépôt git")))?;
        let rep = {
            let _lock = FolderLock::acquire(&f.root, "sync", self.lock_wait).map_err(|e| io(&f.root, e))?;
            let spec = if f.repo_rel.is_empty() { ".".to_string() } else { f.repo_rel.clone() };
            repo.sync(f.cfg.branch.as_deref(), &spec)?
        };
        self.refresh()?;
        // (une tâche changée des deux côtés : le plus récent, sans rien demander)
        if rep.conflicts.iter().any(|c| c.path.contains("tasks/")) && self.settle_tasks(folder, &rep.conflicts)? == 0 {
            let pulled = rep.pulled;
            return self.sync(folder).map(|r| SyncReport { pulled: pulled + r.pulled, ..r });
        }
        Ok(rep)
    }

    /// Les dossiers à synchroniser d'eux-mêmes (`sync = "auto"`).
    pub fn auto_sync_folders(&self) -> Vec<String> {
        self.folders
            .iter()
            .filter(|f| f.cfg.git.is_some() && f.cfg.sync == crate::config::SyncMode::Auto && f.repo.is_some())
            .map(|f| f.cfg.name.clone())
            .collect()
    }

    /// Règle une note en conflit dans un dépôt (`None` : la retirer) ; la fusion se finit quand il n'en reste plus.
    /// Rend vrai si la fusion est finie (on peut alors synchroniser pour envoyer).
    pub fn resolve_conflict(&mut self, folder: &str, repo_path: &str, text: Option<&str>) -> Result<bool> {
        let f = self.folder(folder)?.clone();
        let repo = f.repo.as_ref().ok_or_else(|| Error::Invalid(format!("« {folder} » n'est pas un dépôt git")))?;
        let done = repo.resolve(repo_path, text)?;
        self.refresh()?;
        Ok(done)
    }

    /// Ajoute un dossier de mémoire et l'enregistre dans `config.toml` : un dossier local (un clone y garde son
    /// `origin`, synchronisé avec lui) ou un dépôt à cloner (`git`, dans `<data>/repos/<nom>` sans `path`). Rien n'est
    /// enregistré s'il ne s'ouvre pas (un clone qui échoue). Avec `inbox`, c'est lui qui reçoit les propositions.
    pub fn add_folder(&mut self, mut cfg: FolderConfig) -> Result<()> {
        cfg.name = cfg.name.trim().to_string();
        if cfg.git.is_none() {
            if let Some(p) = &cfg.path {
                cfg.git = Repo::at(&self.places.expand(p)).and_then(|r| r.origin());
            }
        }
        let mut config = self.config.clone();
        if cfg.inbox {
            for f in &mut config.folders {
                f.inbox = false;
            }
        }
        config.folders.push(cfg.clone());
        config.check().map_err(Error::Invalid)?;
        let folder = self.open_folder(cfg);
        if let Some(p) = &folder.problem {
            return Err(Error::Io(format!("dossier « {} » : {p}", folder.name())));
        }
        config.save(&self.places).map_err(|e| io(&self.places.config_file(), e))?;
        if folder.cfg.inbox {
            for f in &mut self.folders {
                f.cfg.inbox = false;
            }
        }
        self.config = config;
        self.folders.push(folder);
        self.refresh()?;
        Ok(())
    }

    /// Retire un dossier de la mémoire (de `config.toml` et de l'index) ; ses fichiers restent où ils sont.
    pub fn remove_folder(&mut self, name: &str) -> Result<()> {
        self.folder(name)?;
        if self.folders.len() == 1 {
            return Err(Error::Invalid("la mémoire garde au moins un dossier".into()));
        }
        let mut config = self.config.clone();
        config.folders.retain(|f| f.name != name);
        if !config.folders.iter().any(|f| f.inbox) {
            if let Some(f) = config.folders.iter_mut().find(|f| f.write) {
                f.inbox = true;
            }
        }
        config.save(&self.places).map_err(|e| io(&self.places.config_file(), e))?;
        self.folders.retain(|f| f.cfg.name != name);
        for f in &mut self.folders {
            f.cfg.inbox = config.folders.iter().any(|c| c.name == f.cfg.name && c.inbox);
        }
        self.config = config;
        self.index.remove_folder(name)?;
        Ok(())
    }

    /// `git init` d'un dossier local (pas sur un dossier synchronisé par un service : l'app le vérifie).
    pub fn git_init(&mut self, folder: &str) -> Result<()> {
        let i = self.folders.iter().position(|f| f.cfg.name == folder).ok_or_else(|| Error::Invalid(format!("pas de dossier « {folder} »")))?;
        if self.folders[i].repo.is_some() {
            return Ok(());
        }
        let root = self.folders[i].root.clone();
        let repo = Repo::init(&root)?;
        repo.commit_all(".", "memory : début de l'historique")?;
        self.folders[i].repo = Some(repo);
        Ok(())
    }
}

fn note_title(note: &Note, path: &str) -> String {
    let stem = path.rsplit('/').next().unwrap_or(path).trim_end_matches(".md");
    note.title(stem)
}

fn is_category(rel: &str) -> bool {
    rel.ends_with("_summary.md") || rel.ends_with("_category.md")
}

fn dedup(v: &mut Vec<String>) {
    let mut seen = Vec::new();
    v.retain(|x| {
        if x.is_empty() || seen.contains(x) {
            false
        } else {
            seen.push(x.clone());
            true
        }
    });
}

/// Le `ai:` d'une note : le sien, sinon celui de sa catégorie la plus proche, du dossier, la règle par défaut.
fn inherited_ai(path: &str, own: &str, cats: &HashMap<String, String>, folder: Option<&Ai>) -> String {
    if !own.is_empty() {
        return own.to_string();
    }
    let mut dir = path.rsplit_once('/').map(|(d, _)| d).unwrap_or("");
    loop {
        if let Some(ai) = cats.get(dir) {
            return ai.clone();
        }
        if dir.is_empty() {
            break;
        }
        dir = dir.rsplit_once('/').map(|(d, _)| d).unwrap_or("");
    }
    folder.cloned().unwrap_or_else(|| default_for(path)).encode()
}

/// Un chemin libre `dir/base.md` (sinon `base-2.md`, `base-3.md`…).
fn unique_path(root: &Path, dir: &str, base: &str) -> String {
    let join = |name: &str| if dir.is_empty() { name.to_string() } else { format!("{dir}/{name}") };
    let mut path = join(&format!("{base}.md"));
    let mut n = 2;
    while from_slash(root, &path).exists() {
        path = join(&format!("{base}-{n}.md"));
        n += 1;
    }
    path
}

/// Les fichiers `.md` d'un dossier, sans ce qui est caché (`.git`, `.obsidian`, `.cortex.lock`…).
fn walk(root: &Path, dir: &Path, out: &mut Vec<(String, i64, i64)>) {
    let Ok(rd) = fs::read_dir(dir) else { return };
    for e in rd.flatten() {
        let name = e.file_name().to_string_lossy().into_owned();
        if name.starts_with('.') {
            continue;
        }
        let Ok(md) = e.metadata() else { continue };
        let p = e.path();
        if md.is_dir() {
            walk(root, &p, out);
        } else if name.ends_with(".md") {
            if let Some(rel) = rel_slash(root, &p) {
                let mtime = md.modified().map(date::secs).unwrap_or(0);
                out.push((rel, mtime, md.len() as i64));
            }
        }
    }
}

/// FNV-1a 64 bits : une signature de texte, sans dépendance.
fn fnv(b: &[u8]) -> u64 {
    let mut h: u64 = 0xcbf29ce484222325;
    for x in b {
        h ^= *x as u64;
        h = h.wrapping_mul(0x100000001b3);
    }
    h
}
