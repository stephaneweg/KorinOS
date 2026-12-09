//! La sonde des dossiers de mémoire : le système la prévient quand un fichier y change (un agent, la synchronisation,
//! un autre éditeur) et l'app relit alors l'index, au lieu de parcourir les dossiers toutes les 3 s. Sous Korin, qui
//! n'a pas de sonde, l'app garde ce parcours.

use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

/// Le temps sans changement avant de relire (une copie ou un `git pull` en font beaucoup d'un coup).
const QUIET: Duration = Duration::from_millis(250);

pub struct Probe {
    roots: Vec<PathBuf>,
    /// le dernier changement qui n'a pas encore été relu
    pending: Arc<Mutex<Option<Instant>>>,
    #[cfg(not(target_os = "korin"))]
    _watcher: notify::RecommendedWatcher,
}

impl Probe {
    /// Une sonde sur ces dossiers (`ignore` : des débuts de chemins, comme celui de l'index et de son journal) ; aucune
    /// si le système n'en a pas ou si aucun dossier n'a pu être suivi.
    #[cfg(not(target_os = "korin"))]
    pub fn new(roots: Vec<PathBuf>, ignore: Vec<PathBuf>, ctx: &egui::Context) -> Option<Probe> {
        use notify::{EventKind, RecursiveMode, Watcher};
        let pending: Arc<Mutex<Option<Instant>>> = Arc::default();
        let (p, ctx) = (pending.clone(), ctx.clone());
        let mut watcher = notify::recommended_watcher(move |ev: notify::Result<notify::Event>| {
            let Ok(ev) = ev else {
                // des événements perdus (trop d'un coup) : relire par prudence
                *p.lock().unwrap() = Some(Instant::now());
                ctx.request_repaint_after(QUIET);
                return;
            };
            if matches!(ev.kind, EventKind::Access(_)) || ev.paths.iter().all(|f| ignored(f, &ignore)) {
                return;
            }
            *p.lock().unwrap() = Some(Instant::now());
            ctx.request_repaint_after(QUIET);
        })
        .ok()?;
        let mut any = false;
        for r in &roots {
            match watcher.watch(r, RecursiveMode::Recursive) {
                Ok(()) => any = true,
                Err(e) => crate::trace(|| format!("sonde : {} : {e}", r.display())),
            }
        }
        any.then_some(Probe { roots, pending, _watcher: watcher })
    }

    #[cfg(target_os = "korin")]
    pub fn new(_roots: Vec<PathBuf>, _ignore: Vec<PathBuf>, _ctx: &egui::Context) -> Option<Probe> {
        None
    }

    /// Les dossiers suivis.
    pub fn roots(&self) -> &[PathBuf] {
        &self.roots
    }

    /// Un fichier a changé et c'est calme depuis : il faut relire l'index (une fois). Sinon, l'image suivante viendra
    /// quand ce sera calme.
    pub fn take(&self, ctx: &egui::Context) -> bool {
        let mut p = self.pending.lock().unwrap();
        match *p {
            Some(at) if at.elapsed() >= QUIET => {
                *p = None;
                true
            }
            Some(at) => {
                ctx.request_repaint_after(QUIET - at.elapsed());
                false
            }
            None => false,
        }
    }
}

/// Un changement qui ne compte pas : git, le verrou et les fichiers temporaires de Cortex, ce qui commence par un
/// chemin de `ignore` (`…/index.db` : aussi `…/index.db-journal`).
pub fn ignored(f: &Path, ignore: &[PathBuf]) -> bool {
    let s = f.to_string_lossy();
    if ignore.iter().any(|i| s.starts_with(&*i.to_string_lossy())) {
        return true;
    }
    if f.components().any(|c| c.as_os_str() == ".git") {
        return true;
    }
    let name = f.file_name().map(|n| n.to_string_lossy()).unwrap_or_default();
    name == cortex_core::lock::LOCK_FILE || name.ends_with(".cortex-tmp")
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn ignores_own_files() {
        let ig = vec![PathBuf::from("/data/index.db")];
        assert!(ignored(Path::new("/m/.git/index"), &ig));
        assert!(ignored(Path::new("/m/a/.cortex.lock"), &ig));
        assert!(ignored(Path::new("/m/a/.note.md.cortex-tmp"), &ig));
        assert!(ignored(Path::new("/data/index.db-journal"), &ig));
        assert!(!ignored(Path::new("/m/a/note.md"), &ig));
        assert!(!ignored(Path::new("/m/tags.md"), &ig));
        assert!(!ignored(Path::new("/data/repos/equipe/note.md"), &ig));
    }
}
