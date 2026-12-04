//! Petits outils de fichiers.

use std::fs;
use std::io::{self, Write};
use std::path::Path;

/// Écrit un fichier sans jamais laisser une moitié : un fichier à côté, puis un renommage. Sur un partage ou un
/// système qui refuse de renommer sur un fichier existant, on retire d'abord l'ancien.
pub fn write_atomic(path: &Path, data: &[u8]) -> io::Result<()> {
    if let Some(dir) = path.parent() {
        if !dir.as_os_str().is_empty() {
            fs::create_dir_all(dir)?;
        }
    }
    let name = path.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default();
    let tmp = path.with_file_name(format!(".{name}.cortex-tmp"));
    {
        let mut f = fs::File::create(&tmp)?;
        f.write_all(data)?;
        f.sync_all()?;
    }
    match fs::rename(&tmp, path) {
        Ok(()) => Ok(()),
        Err(_) if path.exists() => {
            fs::remove_file(path)?;
            fs::rename(&tmp, path)
        }
        Err(e) => {
            let _ = fs::remove_file(&tmp);
            Err(e)
        }
    }
}

/// Un chemin relatif avec des `/`, quel que soit le système.
pub fn rel_slash(base: &Path, path: &Path) -> Option<String> {
    let rel = path.strip_prefix(base).ok()?;
    let parts: Vec<String> = rel.components().map(|c| c.as_os_str().to_string_lossy().into_owned()).collect();
    Some(parts.join("/"))
}

/// Le chemin système d'un chemin de note (`a/b.md`) sous un dossier.
pub fn from_slash(base: &Path, rel: &str) -> std::path::PathBuf {
    let mut p = base.to_path_buf();
    for part in rel.split('/').filter(|s| !s.is_empty()) {
        p.push(part);
    }
    p
}

/// Un chemin de note acceptable : relatif, sans `..`, sans `\`, sans `:`, sans partie cachée.
pub fn safe_rel(rel: &str) -> bool {
    !rel.is_empty()
        && !rel.starts_with('/')
        && !rel.contains(['\\', ':'])
        && rel.split('/').all(|p| !p.is_empty() && p != "." && p != ".." && !p.starts_with('.'))
}
