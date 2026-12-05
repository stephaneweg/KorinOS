//! L'import (SECOND-CERVEAU.md §13) : la mémoire de Claude Code (`.agents/memory`, `~/.claude/projects/*/memory` :
//! des notes avec `name`, `description`, `metadata.type`, et l'index `MEMORY.md`) devient les notes d'un projet ; les
//! compétences des agents (des dossiers avec un `SKILL.md`) deviennent `skills/<catégorie>/<nom>/`. Réimporter
//! remplace ce qui a été importé (git garde l'avant) ; un `_summary.md` déjà là est gardé.

use std::fs;
use std::path::Path;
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

    /// Importe des compétences (chaque sous-dossier de `src` qui a un `SKILL.md`) dans `skills/<catégorie>/<nom>/`,
    /// avec tous leurs fichiers, en un commit. Sans catégorie donnée, elle vient du nom : `korin-lang-c` va dans
    /// `skills/korin/lang/`, `korin-port` dans `skills/korin/`.
    pub fn import_skills(&mut self, src: &Path, folder: &str, category: Option<&str>) -> Result<Imported> {
        let mut rep = Imported::default();
        let mut changes: Vec<(String, Option<Vec<u8>>)> = Vec::new();
        let rd = fs::read_dir(src).map_err(|e| Error::Io(format!("{} : {e}", src.display())))?;
        let mut dirs: Vec<_> = rd.flatten().filter(|e| e.path().join("SKILL.md").is_file()).collect();
        dirs.sort_by_key(|e| e.file_name());
        // un dossier qui est lui-même une compétence
        let single = src.join("SKILL.md").is_file();
        let list: Vec<std::path::PathBuf> = if single { vec![src.to_path_buf()] } else { dirs.iter().map(|e| e.path()).collect() };
        for dir in list {
            let name = dir.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
            if name.is_empty() || name.starts_with('.') {
                continue;
            }
            let cat = match category {
                Some(c) => c.trim_matches('/').to_string(),
                None => {
                    let parts: Vec<&str> = name.split('-').collect();
                    if parts.len() >= 3 {
                        format!("{}/{}", parts[0], parts[1])
                    } else {
                        parts[0].to_string()
                    }
                }
            };
            let base = if cat.is_empty() { format!("skills/{name}") } else { format!("skills/{cat}/{name}") };
            let mut files = Vec::new();
            collect(&dir, &mut files);
            for f in files {
                let Some(rel) = rel_slash(&dir, &f) else { continue };
                match fs::read(&f) {
                    Ok(bytes) => {
                        changes.push((format!("{base}/{rel}"), Some(bytes)));
                        rep.files += 1;
                    }
                    Err(_) => rep.skipped.push(format!("{name}/{rel}")),
                }
            }
            rep.notes += 1;
        }
        if changes.is_empty() {
            return Ok(rep);
        }
        self.write_files(folder, &changes, &format!("memory : import de {} compétences", rep.notes), "@user")?;
        Ok(rep)
    }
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
