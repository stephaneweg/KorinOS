//! Le verrou d'écriture d'un dossier de mémoire (SECOND-CERVEAU.md §3.2) : le fichier `.cortex.lock`, créé en
//! exclusivité (`create_new`, qui marche partout : Korin, Windows, un partage), retiré à la fin. Un verrou plus vieux
//! que `STALE` est celui d'un programme arrêté en route : il est repris. Il ne protège que la machine où il est pris
//! (un dossier synchronisé par un service : §10.5).

use std::fs::{self, OpenOptions};
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant, SystemTime};

/// Le nom du fichier du verrou, à la racine du dossier.
pub const LOCK_FILE: &str = ".cortex.lock";
/// L'âge d'un verrou abandonné.
pub const STALE: Duration = Duration::from_secs(60);

/// Le verrou tenu ; le fichier est retiré quand il est lâché.
#[derive(Debug)]
pub struct FolderLock {
    path: PathBuf,
}

impl FolderLock {
    /// Prend le verrou du dossier, en attendant `wait` au plus.
    pub fn acquire(dir: &Path, who: &str, wait: Duration) -> io::Result<FolderLock> {
        let path = dir.join(LOCK_FILE);
        let start = Instant::now();
        loop {
            match OpenOptions::new().write(true).create_new(true).open(&path) {
                Ok(mut f) => {
                    let _ = writeln!(f, "{} {}", std::process::id(), who);
                    return Ok(FolderLock { path });
                }
                Err(e) if e.kind() == io::ErrorKind::AlreadyExists => {
                    let old = fs::metadata(&path)
                        .and_then(|m| m.modified())
                        .ok()
                        .and_then(|t| SystemTime::now().duration_since(t).ok())
                        .map(|age| age > STALE)
                        .unwrap_or(false);
                    if old {
                        let _ = fs::remove_file(&path);
                        continue;
                    }
                    if start.elapsed() >= wait {
                        let by = fs::read_to_string(&path).unwrap_or_default();
                        return Err(io::Error::new(
                            io::ErrorKind::WouldBlock,
                            format!("{} est pris ({})", path.display(), by.trim()),
                        ));
                    }
                    std::thread::sleep(Duration::from_millis(40));
                }
                Err(e) => return Err(e),
            }
        }
    }
}

impl Drop for FolderLock {
    fn drop(&mut self) {
        let _ = fs::remove_file(&self.path);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn exclusive_then_released() {
        let dir = std::env::temp_dir().join(format!("cortex-lock-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        let a = FolderLock::acquire(&dir, "a", Duration::ZERO).unwrap();
        let b = FolderLock::acquire(&dir, "b", Duration::from_millis(100));
        assert_eq!(b.unwrap_err().kind(), io::ErrorKind::WouldBlock);
        drop(a);
        let c = FolderLock::acquire(&dir, "c", Duration::ZERO).unwrap();
        assert!(dir.join(LOCK_FILE).exists());
        drop(c);
        assert!(!dir.join(LOCK_FILE).exists());
        let _ = fs::remove_dir_all(&dir);
    }
}
