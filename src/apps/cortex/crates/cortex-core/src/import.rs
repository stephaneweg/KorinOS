//! L'import (SECOND-CERVEAU.md §13) : la mémoire de Claude Code (`.agents/memory`, `~/.claude/projects/*/memory` :
//! des notes avec `name`, `description`, `metadata.type`, et l'index `MEMORY.md`) devient les notes d'un projet ; les
//! compétences des agents (des dossiers avec un `SKILL.md`) deviennent `skills/<catégorie>/<nom>/`. Réimporter
//! remplace ce qui a été importé (git garde l'avant) ; un `_summary.md` déjà là est gardé.

use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

use crate::date;
use crate::front::Front;
use crate::fsutil::{rel_slash, safe_rel};
use crate::memory::{Error, Memory, Result};
use crate::note::{slug, Note};

/// Ce qu'un import a fait.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Imported {
    pub notes: usize,
    pub files: usize,
    /// le résumé du projet créé (`None` : il existait, il est gardé ; ou pas d'index)
    pub summary: Option<String>,
    pub skipped: Vec<String>,
}

/// Une note de la mémoire de Claude Code.
struct ClaudeNote {
    file: String,
    name: String,
    description: String,
    kind: String,
    modified: String,
    body: String,
}

fn parse_claude(file: &str, text: &str) -> ClaudeNote {
    let note = Note::parse(text);
    // `metadata:` est un bloc imbriqué, hors de ce que lit Front : ses lignes sont lues ici
    let mut kind = String::new();
    let mut modified = String::new();
    if let Some(rest) = text.strip_prefix("---") {
        for line in rest.lines().skip(1) {
            if line.trim_end() == "---" {
                break;
            }
            let t = line.trim();
            if line.starts_with(' ') {
                if let Some(v) = t.strip_prefix("type:") {
                    kind = v.trim().trim_matches('"').to_string();
                } else if let Some(v) = t.strip_prefix("modified:") {
                    modified = v.trim().trim_matches('"').to_string();
                }
            }
        }
    }
    ClaudeNote {
        file: file.to_string(),
        name: Some(note.front.text("name")).filter(|s| !s.is_empty()).unwrap_or_else(|| file.trim_end_matches(".md").to_string()),
        description: note.front.text("description"),
        kind,
        modified,
        body: note.body,
    }
}

/// La date du dernier commit d'un fichier (`AAAA-MM-JJ`), s'il est dans un dépôt.
fn git_date(path: &Path) -> Option<String> {
    let dir = path.parent()?;
    let out = Command::new("git").arg("-C").arg(dir).args(["log", "-1", "--format=%cs", "--"]).arg(path).output().ok()?;
    let s = String::from_utf8_lossy(&out.stdout).trim().to_string();
    (out.status.success() && date::parse(&s).is_some()).then_some(s)
}

fn file_date(path: &Path) -> String {
    git_date(path).unwrap_or_else(|| {
        let secs = fs::metadata(path).and_then(|m| m.modified()).map(date::secs).unwrap_or(0);
        date::iso(secs.div_euclid(86400))
    })
}

/// `[texte](autre.md)` vers une note importée devient `[[autre|texte]]`.
fn convert_links(body: &str, known: &[String]) -> String {
    let mut out = String::new();
    let mut rest = body;
    while let Some(i) = rest.find("](") {
        let Some(open) = rest[..i].rfind('[') else {
            out.push_str(&rest[..i + 2]);
            rest = &rest[i + 2..];
            continue;
        };
        let after = &rest[i + 2..];
        let Some(close) = after.find(')') else { break };
        let target = &after[..close];
        let stem = target.trim_start_matches("./").trim_end_matches(".md");
        let text = &rest[open + 1..i];
        if target.ends_with(".md") && known.iter().any(|k| k == stem) && !text.contains('[') {
            out.push_str(&rest[..open]);
            if text == stem {
                out.push_str(&format!("[[{stem}]]"));
            } else {
                out.push_str(&format!("[[{stem}|{text}]]"));
            }
        } else {
            out.push_str(&rest[..i + 2 + close + 1]);
        }
        rest = &after[close + 1..];
    }
    out.push_str(rest);
    out
}

/// Les titres de l'index `MEMORY.md` : `- [Titre](fichier.md) — …`.
fn index_titles(index: &str) -> Vec<(String, String)> {
    let mut out = Vec::new();
    for line in index.lines() {
        let t = line.trim_start_matches(['-', '*', ' ']);
        let Some(rest) = t.strip_prefix('[') else { continue };
        let Some((title, after)) = rest.split_once("](") else { continue };
        let Some((file, _)) = after.split_once(')') else { continue };
        out.push((file.trim_start_matches("./").to_string(), title.to_string()));
    }
    out
}

/// Ce qu'on demande pour importer une mémoire de Claude Code.
#[derive(Clone, Debug)]
pub struct ClaudeImport<'a> {
    /// le dossier source (`.agents/memory`)
    pub src: &'a Path,
    /// le dossier de mémoire qui reçoit
    pub folder: &'a str,
    /// le nom du projet (`korin` : `projects/korin/`)
    pub project: &'a str,
    /// le titre du projet (pour son résumé)
    pub title: &'a str,
    /// les dossiers où une séance est « dans le projet » (le `paths:` du résumé)
    pub paths: Vec<String>,
}

impl Memory {
    /// Importe une mémoire de Claude Code dans `projects/<projet>/`, en un commit.
    pub fn import_claude_memory(&mut self, req: &ClaudeImport) -> Result<Imported> {
        let project = slug(req.project);
        let mut rep = Imported::default();
        let mut entries: Vec<(String, String)> = Vec::new(); // fichier, texte
        let rd = fs::read_dir(req.src).map_err(|e| Error::Io(format!("{} : {e}", req.src.display())))?;
        for e in rd.flatten() {
            let name = e.file_name().to_string_lossy().into_owned();
            if !name.ends_with(".md") || name.starts_with('.') {
                continue;
            }
            match fs::read_to_string(e.path()) {
                Ok(t) => entries.push((name, t)),
                Err(_) => rep.skipped.push(name),
            }
        }
        entries.sort();
        let index = entries.iter().find(|(f, _)| f == "MEMORY.md").map(|(_, t)| t.clone());
        let titles = index.as_deref().map(index_titles).unwrap_or_default();
        let known: Vec<String> = entries.iter().map(|(f, _)| f.trim_end_matches(".md").to_string()).collect();
        let mut changes: Vec<(String, Option<Note>)> = Vec::new();
        for (file, text) in &entries {
            if file == "MEMORY.md" {
                continue;
            }
            let c = parse_claude(file, text);
            let title = titles
                .iter()
                .find(|(f, _)| f == file)
                .map(|(_, t)| t.clone())
                .or_else(|| {
                    let d = c.description.split(" — ").next().unwrap_or("").trim();
                    (!d.is_empty() && d.chars().count() <= 80).then(|| d.to_string())
                })
                .unwrap_or_else(|| c.name.clone());
            let day = date::parse(&c.modified).map(date::iso).unwrap_or_else(|| file_date(&req.src.join(file)));
            let (dir, kind) = match c.kind.as_str() {
                "user" => ("me".to_string(), "note"),
                "feedback" => (format!("projects/{project}"), "decision"),
                _ => (format!("projects/{project}"), "note"),
            };
            let mut front = Front::default();
            front.set_text("title", &title);
            front.set_text("type", kind);
            if !c.description.is_empty() {
                front.set_text("description", &c.description);
            }
            front.set_list("projects", std::slice::from_ref(&project));
            front.set_text("author", "claude-code");
            front.set_text("created", &day);
            front.set_text("updated", &day);
            front.set_text("source", &format!("import:{}", c.file));
            let body = convert_links(&c.body, &known);
            let path = format!("{dir}/{}", c.name.trim_end_matches(".md"));
            let path = format!("{path}.md");
            if !safe_rel(&path) {
                rep.skipped.push(c.file);
                continue;
            }
            changes.push((path, Some(Note { front, body })));
            rep.notes += 1;
        }
        // le résumé du projet : l'index MEMORY.md, s'il n'y a pas déjà un résumé
        let summary_path = format!("projects/{project}/_summary.md");
        let exists = self.read_raw(req.folder, &summary_path).is_ok();
        if let (Some(ix), false) = (&index, exists) {
            let mut front = Front::default();
            front.set_text("title", req.title);
            front.set_text("type", "summary");
            front.set_list("paths", &req.paths);
            front.set_list("domains", &[]);
            front.set_text("author", "claude-code");
            let today = date::iso(date::today());
            front.set_text("created", &today);
            front.set_text("updated", &today);
            front.set_text("source", "import:MEMORY.md");
            let body = Note::parse(ix).body;
            let body = format!(
                "Les notes du projet {}, importées de sa mémoire de Claude Code ; chacune en une ligne.\n\n{}",
                req.title,
                convert_links(&body, &known)
            );
            changes.push((summary_path.clone(), Some(Note { front, body })));
            rep.summary = Some(summary_path);
        }
        if changes.is_empty() {
            return Ok(rep);
        }
        self.write_notes(
            req.folder,
            &changes,
            &format!("memory : import de {} notes du projet {} (claude-code)", rep.notes, req.title),
            "claude-code",
        )?;
        Ok(rep)
    }

    /// Importe des compétences (les dossiers sous `src` qui ont un `SKILL.md`, ou `src` lui-même) dans
    /// `skills/<catégorie>/<nom>/`, avec tous leurs fichiers, en un commit. Sans catégorie donnée, elle vient du nom :
    /// `korin-lang-c` va dans `skills/korin/lang/`, `korin-port` dans `skills/korin/`, `pdf` dans `skills/`.
    pub fn import_skills(&mut self, src: &Path, folder: &str, category: Option<&str>) -> Result<Imported> {
        if !src.is_dir() {
            return Err(Error::Io(format!("{} n'est pas un dossier", src.display())));
        }
        let found = self.found_skills(folder, &[src.to_path_buf()], category);
        self.import_found_skills(folder, &found)
    }

    /// Les compétences trouvées sous ces dossiers, avec où elles iraient dans `folder` et si elles y sont déjà
    /// (une seule fois chacune : la première trouvée l'emporte).
    pub fn found_skills(&self, folder: &str, roots: &[PathBuf], category: Option<&str>) -> Vec<FoundSkill> {
        let mut out: Vec<FoundSkill> = Vec::new();
        for root in roots {
            for dir in find_skills(root) {
                let (name, description) = skill_name(&dir);
                let cat = match category {
                    Some(c) => c.trim_matches('/').to_string(),
                    None => skill_category(&name),
                };
                let dest = if cat.is_empty() { format!("skills/{name}") } else { format!("skills/{cat}/{name}") };
                if out.iter().any(|s| s.dest == dest || s.dir == dir) {
                    continue;
                }
                let mut files = Vec::new();
                collect(&dir, &mut files);
                let pairs: Vec<(String, PathBuf)> =
                    files.into_iter().filter_map(|f| rel_slash(&dir, &f).map(|r| (format!("{dest}/{r}"), f))).collect();
                let state = self.state_of(folder, &pairs, &format!("{dest}/SKILL.md"));
                out.push(FoundSkill { dir, name, description, dest, state });
            }
        }
        out
    }

    /// Copie ces compétences (tous leurs fichiers) en un commit ; celles qui y sont déjà, identiques, sont passées.
    pub fn import_found_skills(&mut self, folder: &str, list: &[FoundSkill]) -> Result<Imported> {
        let mut rep = Imported::default();
        let mut changes: Vec<(String, Option<Vec<u8>>)> = Vec::new();
        for s in list {
            if s.state == Found::Same {
                continue;
            }
            let mut files = Vec::new();
            collect(&s.dir, &mut files);
            for f in files {
                let Some(rel) = rel_slash(&s.dir, &f) else { continue };
                let path = format!("{}/{rel}", s.dest);
                match fs::read(&f) {
                    Ok(bytes) if safe_rel(&path) => {
                        changes.push((path, Some(bytes)));
                        rep.files += 1;
                    }
                    _ => rep.skipped.push(format!("{}/{rel}", s.name)),
                }
            }
            rep.notes += 1;
        }
        if changes.is_empty() {
            return Ok(rep);
        }
        let what = if rep.notes == 1 { "1 compétence".to_string() } else { format!("{} compétences", rep.notes) };
        self.write_files(folder, &changes, &format!("memory : import de {what}"), "@user")?;
        Ok(rep)
    }

    /// Les notes (`.md`) trouvées sous `root`, avec où elles iraient : `dest_dir/<leur chemin sous root>`.
    pub fn found_notes(&self, folder: &str, root: &Path, dest_dir: &str) -> Vec<FoundNote> {
        let dest_dir = dest_dir.trim_matches('/');
        let mut out = Vec::new();
        for (file, rel) in find_notes(root) {
            let dest = if dest_dir.is_empty() { rel.clone() } else { format!("{dest_dir}/{rel}") };
            if !safe_rel(&dest) {
                continue;
            }
            let title = note_title(&file, &rel);
            let state = self.state_of(folder, &[(dest.clone(), file.clone())], &dest);
            out.push(FoundNote { file, rel, title, dest, state });
        }
        out
    }

    /// Copie ces notes telles quelles (et les images ou pièces jointes qu'elles lient par un chemin relatif), en un
    /// commit. Une note déjà là, identique, est passée ; une note changée n'est remplacée qu'avec `replace` (git garde
    /// l'avant), sinon elle va dans `skipped`.
    pub fn import_found_notes(&mut self, folder: &str, list: &[FoundNote], replace: bool) -> Result<Imported> {
        let mut rep = Imported::default();
        let mut changes: Vec<(String, Option<Vec<u8>>)> = Vec::new();
        for n in list {
            match n.state {
                Found::Same => continue,
                Found::Changed if !replace => {
                    rep.skipped.push(n.dest.clone());
                    continue;
                }
                _ => {}
            }
            let Ok(bytes) = fs::read(&n.file) else {
                rep.skipped.push(n.rel.clone());
                continue;
            };
            // les pièces jointes : `](images/a.png)`, à côté de la note
            let text = String::from_utf8_lossy(&bytes).into_owned();
            let src_dir = n.file.parent().unwrap_or(Path::new("."));
            let dest_dir = n.dest.rsplit_once('/').map(|(d, _)| d).unwrap_or("");
            for link in attachments(&text) {
                let path = if dest_dir.is_empty() { link.clone() } else { format!("{dest_dir}/{link}") };
                if changes.iter().any(|(p, _)| *p == path) || !safe_rel(&path) {
                    continue;
                }
                let file = crate::fsutil::from_slash(src_dir, &link);
                match fs::metadata(&file) {
                    Ok(md) if md.is_file() && md.len() <= MAX_ATTACHMENT => {
                        if let Ok(b) = fs::read(&file) {
                            changes.push((path, Some(b)));
                            rep.files += 1;
                        }
                    }
                    _ => {}
                }
            }
            changes.push((n.dest.clone(), Some(bytes)));
            rep.notes += 1;
            rep.files += 1;
        }
        if changes.is_empty() {
            return Ok(rep);
        }
        let what = if rep.notes == 1 { "1 note".to_string() } else { format!("{} notes", rep.notes) };
        self.write_files(folder, &changes, &format!("memory : import de {what}"), "@user")?;
        Ok(rep)
    }

    /// Où chercher des compétences : celles de Claude Code et de Vibe, celles des projets de la mémoire (leurs
    /// `paths:`, dans `.agents/skills` et `.claude/skills`) et, sous Korin, celles du système et des apps.
    /// (libellé, dossier), ceux qui existent seulement.
    pub fn skill_places(&self) -> Vec<(String, PathBuf)> {
        let mut out: Vec<(String, PathBuf)> = Vec::new();
        let var = |k: &str| std::env::var_os(k).filter(|v| !v.is_empty()).map(PathBuf::from);
        let korin = cfg!(target_os = "korin");
        let claude = var("CLAUDE_CONFIG_DIR").unwrap_or_else(|| self.places.expand("HOME:/.claude"));
        out.push(("Claude Code".into(), claude.join("skills")));
        let vibe = var("VIBE_HOME").unwrap_or_else(|| self.places.expand(if korin { "HOME:/.local/vibe" } else { "HOME:/.vibe" }));
        out.push(("Vibe".into(), vibe.join("skills")));
        if korin {
            out.push(("claude-acp".into(), self.places.expand("HOME:/.local/claude-acp/skills")));
            out.push(("Korin OS".into(), PathBuf::from("/res/agents/skills")));
            out.push(("Les apps".into(), PathBuf::from("/apps")));
        }
        if let Ok(list) = self.list(&crate::Viewer::User, "projects/") {
            for m in list.into_iter().filter(|m| m.path.ends_with("/_summary.md")) {
                let Ok(raw) = self.read_raw(&m.folder, &m.path) else { continue };
                let note = Note::parse(&raw);
                let title = note.front.text("title");
                let title = if title.is_empty() { m.title.clone() } else { title };
                for p in note.front.list("paths") {
                    let base = self.places.expand(&p);
                    for sub in [".agents/skills", ".claude/skills"] {
                        out.push((title.clone(), crate::fsutil::from_slash(&base, sub)));
                    }
                }
            }
        }
        let mut seen: Vec<PathBuf> = Vec::new();
        out.retain(|(_, p)| {
            let keep = p.is_dir() && !seen.contains(p);
            seen.push(p.clone());
            keep
        });
        out
    }

    /// Ce que ces fichiers sont par rapport à la mémoire : `main` (le chemin du fichier principal) absent : nouveau ;
    /// tous identiques : déjà là ; sinon changé.
    fn state_of(&self, folder: &str, files: &[(String, PathBuf)], main: &str) -> Found {
        let Some(f) = self.folders.iter().find(|f| f.cfg.name == folder) else { return Found::New };
        if !crate::fsutil::from_slash(&f.root, main).is_file() {
            return Found::New;
        }
        for (rel, src) in files {
            let mine = fs::read(crate::fsutil::from_slash(&f.root, rel));
            let theirs = fs::read(src);
            match (mine, theirs) {
                (Ok(a), Ok(b)) if a == b => {}
                _ => return Found::Changed,
            }
        }
        Found::Same
    }
}

/// Ce qu'une compétence ou une note trouvée est par rapport à la mémoire.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Found {
    /// pas encore dans la mémoire
    New,
    /// déjà là, identique
    Same,
    /// déjà là, mais différente
    Changed,
}

/// Une compétence trouvée sur la machine.
#[derive(Clone, Debug, PartialEq)]
pub struct FoundSkill {
    pub dir: PathBuf,
    pub name: String,
    pub description: String,
    /// son dossier dans la mémoire (`skills/korin/lang/korin-lang-c`)
    pub dest: String,
    pub state: Found,
}

/// Une note trouvée dans un dossier.
#[derive(Clone, Debug, PartialEq)]
pub struct FoundNote {
    pub file: PathBuf,
    /// son chemin sous le dossier cherché (`wifi/broadcom.md`)
    pub rel: String,
    pub title: String,
    /// son chemin dans la mémoire
    pub dest: String,
    pub state: Found,
}

/// Les dossiers cachés où des agents rangent leurs compétences ou leur mémoire ; les autres sont passés.
const AGENT_DIRS: &[&str] = &[".agents", ".claude", ".vibe", ".codex", ".cursor", ".gemini"];
/// Ce qu'on ne fouille pas.
const SKIP_DIRS: &[&str] = &["node_modules", "target", "build", "dist", "__pycache__", "venv", "vendor"];
const MAX_DEPTH: usize = 10;
/// des notes au plus, par recherche
pub const MAX_NOTES: usize = 5000;
const MAX_NOTE: u64 = 1 << 20;
const MAX_ATTACHMENT: u64 = 16 << 20;

fn searchable(name: &str) -> bool {
    !(name.starts_with('.') && !AGENT_DIRS.contains(&name)) && !SKIP_DIRS.contains(&name)
}

/// Les dossiers de compétence (ceux qui ont un `SKILL.md`) sous `root`, ou `root` lui-même s'il en est un ; on ne
/// fouille pas l'intérieur d'une compétence.
pub fn find_skills(root: &Path) -> Vec<PathBuf> {
    fn walk(dir: &Path, depth: usize, out: &mut Vec<PathBuf>) {
        if dir.join("SKILL.md").is_file() {
            out.push(dir.to_path_buf());
            return;
        }
        if depth >= MAX_DEPTH {
            return;
        }
        let Ok(rd) = fs::read_dir(dir) else { return };
        let mut subs: Vec<PathBuf> = rd
            .flatten()
            .filter(|e| e.file_type().map(|t| t.is_dir()).unwrap_or(false) && searchable(&e.file_name().to_string_lossy()))
            .map(|e| e.path())
            .collect();
        subs.sort();
        for s in subs {
            walk(&s, depth + 1, out);
        }
    }
    let mut out = Vec::new();
    walk(root, 0, &mut out);
    out
}

/// Les notes (`.md`) sous `root` : (fichier, chemin sous `root`), triées ; `MAX_NOTES` au plus, d'un Mo au plus.
pub fn find_notes(root: &Path) -> Vec<(PathBuf, String)> {
    fn walk(root: &Path, dir: &Path, depth: usize, out: &mut Vec<(PathBuf, String)>) {
        let Ok(rd) = fs::read_dir(dir) else { return };
        let mut entries: Vec<_> = rd.flatten().collect();
        entries.sort_by_key(|e| e.file_name());
        for e in entries {
            if out.len() >= MAX_NOTES {
                return;
            }
            let name = e.file_name().to_string_lossy().into_owned();
            let Ok(t) = e.file_type() else { continue };
            let p = e.path();
            if t.is_dir() {
                if depth < MAX_DEPTH && searchable(&name) {
                    walk(root, &p, depth + 1, out);
                }
            } else if name.to_ascii_lowercase().ends_with(".md") && !name.starts_with('.') {
                let small = e.metadata().map(|m| m.len() <= MAX_NOTE).unwrap_or(false);
                if let (true, Some(rel)) = (small, rel_slash(root, &p)) {
                    out.push((p, rel));
                }
            }
        }
    }
    let mut out = Vec::new();
    walk(root, root, 0, &mut out);
    out
}

/// Le nom et la description d'une compétence : son en-tête (`name:`, `description:`), sinon le nom du dossier (sans
/// `.app` : les compétences des apps de Korin).
pub fn skill_name(dir: &Path) -> (String, String) {
    let raw = fs::read_to_string(dir.join("SKILL.md")).unwrap_or_default();
    let note = Note::parse(&raw);
    let dir_name = dir.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let named = note.front.text("name");
    let name = if named.trim().is_empty() { dir_name.trim_end_matches(".app").to_string() } else { named };
    (slug(&name), note.front.text("description"))
}

/// La catégorie qui vient du nom : `korin-lang-c` : `korin/lang` ; `korin-port` : `korin` ; `pdf` : aucune.
pub fn skill_category(name: &str) -> String {
    let parts: Vec<&str> = name.split('-').collect();
    match parts.len() {
        0 | 1 => String::new(),
        2 => parts[0].to_string(),
        _ => format!("{}/{}", parts[0], parts[1]),
    }
}

/// Le titre d'une note : son `title:`, son premier `# titre`, sinon le nom du fichier.
fn note_title(file: &Path, rel: &str) -> String {
    let raw = fs::read_to_string(file).unwrap_or_default();
    let note = Note::parse(&raw);
    let t = note.front.text("title");
    if !t.trim().is_empty() {
        return t;
    }
    if let Some(h) = note.body.lines().map(str::trim).find(|l| l.starts_with("# ")) {
        return h[2..].trim().to_string();
    }
    let name = rel.rsplit('/').next().unwrap_or(rel);
    name.strip_suffix(".md").or_else(|| name.strip_suffix(".MD")).unwrap_or(name).to_string()
}

/// Les fichiers liés par un chemin relatif (`![x](images/a.png)`, `[pdf](doc.pdf)`), sans les notes, les adresses
/// ni les ancres.
fn attachments(text: &str) -> Vec<String> {
    let mut out: Vec<String> = Vec::new();
    let mut rest = text;
    while let Some(i) = rest.find("](") {
        rest = &rest[i + 2..];
        let Some(end) = rest.find(')') else { break };
        let target = rest[..end].trim();
        // `](a.png "titre")`, `](<a b.png>)`
        let target = target.split(" \"").next().unwrap_or(target).trim().trim_start_matches('<').trim_end_matches('>');
        let target = target.split('#').next().unwrap_or("").trim_start_matches("./");
        let target = target.replace("%20", " ");
        if target.is_empty() || target.contains("://") || target.starts_with("mailto:") || target.to_ascii_lowercase().ends_with(".md") {
            continue;
        }
        if safe_rel(&target) && !out.contains(&target) {
            out.push(target);
        }
    }
    out
}

fn collect(dir: &Path, out: &mut Vec<std::path::PathBuf>) {
    let Ok(rd) = fs::read_dir(dir) else { return };
    for e in rd.flatten() {
        if e.file_name().to_string_lossy().starts_with('.') {
            continue;
        }
        let p = e.path();
        if p.is_dir() {
            collect(&p, out);
        } else {
            out.push(p);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn links_and_titles() {
        let known = vec!["armpi-mesa".to_string(), "armpi-x86-pc".to_string()];
        assert_eq!(
            convert_links("Voir [Mesa](armpi-mesa.md) et [ext](https://x.org/a.md), [[armpi-x86-pc]].", &known),
            "Voir [[armpi-mesa|Mesa]] et [ext](https://x.org/a.md), [[armpi-x86-pc]]."
        );
        assert_eq!(convert_links("[armpi-mesa](armpi-mesa.md)", &known), "[[armpi-mesa]]");
        let t = index_titles("- [Pièges FASMARM](armpi-pieges-fasmarm.md) — tailles\n* [PC](armpi-x86-pc.md)\ntexte\n");
        assert_eq!(t, vec![("armpi-pieges-fasmarm.md".into(), "Pièges FASMARM".into()), ("armpi-x86-pc.md".into(), "PC".into())]);
        let c = parse_claude("a.md", "---\nname: a\ndescription: \"x — y\"\nmetadata:\n  type: feedback\n  modified: 2026-11-11T20:25:06Z\n---\ncorps\n");
        assert_eq!((c.kind.as_str(), c.modified.as_str(), c.body.as_str()), ("feedback", "2026-11-11T20:25:06Z", "corps\n"));
    }
}
