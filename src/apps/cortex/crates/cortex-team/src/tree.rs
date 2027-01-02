//! Un worktree git par tâche (docs/etude/CORTEX-EQUIPE.md §4.1). L'agent écrit dans son dossier ; c'est Cortex qui fait
//! les commits, les diffs et les fusions, toujours en nommant lui-même le dépôt (`GIT_DIR`, `GIT_WORK_TREE`), sans les
//! crochets ni `core.fsmonitor` : le fichier `.git` du worktree et ses fichiers sont à l'agent, ils ne doivent rien
//! faire lancer par Cortex. Rien n'est poussé, et un worktree qui a des changements n'est jamais effacé.

use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use serde::{Deserialize, Serialize};

/// Ce qu'on montre d'un diff à un agent ou à l'écran.
pub const DIFF_MAX: usize = 400_000;

/// Un dossier de travail sur sa branche.
#[derive(Clone, Debug, Default, PartialEq, Serialize, Deserialize)]
#[serde(default)]
pub struct Tree {
    pub path: PathBuf,
    pub branch: String,
    /// le commit d'où part la branche
    pub base: String,
    /// le dossier git du worktree dans le dépôt (`<dépôt>/.git/worktrees/<nom>`), lu à sa création
    pub gitdir: PathBuf,
}

fn command() -> Command {
    let mut c = Command::new("git");
    cortex_core::git::no_window(&mut c);
    for (k, _) in std::env::vars_os() {
        // (un GIT_DIR, un GIT_INDEX_FILE hérités d'un crochet désigneraient un autre dépôt)
        if k.to_string_lossy().starts_with("GIT_") {
            c.env_remove(k);
        }
    }
    c.args(["-c", "core.quotepath=false", "-c", "core.fsmonitor=false", "-c", "commit.gpgsign=false"]);
    c.args(["-c", "diff.external=", "-c", "gc.auto=0"]);
    // (un chemin sous un fichier : il ne peut rien contenir. Un chemin relatif serait pris dans le worktree, à l'agent)
    let none = std::env::current_exe().unwrap_or_else(|_| "/dev/null".into()).join("no-hooks");
    c.arg("-c").arg(format!("core.hooksPath={}", none.to_string_lossy().replace('\\', "/")));
    c.env("GIT_TERMINAL_PROMPT", "0").env("GIT_MERGE_AUTOEDIT", "no").env("GIT_PAGER", "cat").stdin(Stdio::null());
    c
}

fn run(mut c: Command, what: &str) -> Result<String, String> {
    let out = c.output().map_err(|e| format!("git {what} : {e}"))?;
    let text = |b: &[u8]| String::from_utf8_lossy(b).trim_end().to_string();
    if out.status.success() {
        return Ok(text(&out.stdout));
    }
    let err = text(&out.stderr);
    Err(format!("git {what} : {}", if err.trim().is_empty() { text(&out.stdout) } else { err }))
}

fn at(dir: &Path, args: &[&str]) -> Result<String, String> {
    let mut c = command();
    c.arg("-C").arg(dir).args(args);
    run(c, args.first().unwrap_or(&""))
}

/// Le dépôt qui contient ce dossier (sa racine).
pub fn repo_of(dir: &Path) -> Result<PathBuf, String> {
    let root = at(dir, &["rev-parse", "--show-toplevel"]).map_err(|_| format!("{} n'est pas dans un dépôt git", dir.display()))?;
    Ok(PathBuf::from(root))
}

/// La branche courante d'un dépôt, et son dernier commit.
pub fn head(repo: &Path) -> Result<(String, String), String> {
    let sha = at(repo, &["rev-parse", "--verify", "HEAD"]).map_err(|_| "ce dépôt n'a encore aucun commit".to_string())?;
    Ok((at(repo, &["rev-parse", "--abbrev-ref", "HEAD"])?, sha))
}

/// Rien de changé ni d'ajouté dans ce dépôt.
pub fn is_clean(repo: &Path) -> Result<bool, String> {
    Ok(at(repo, &["status", "--porcelain", "--untracked-files=no"])?.is_empty())
}

pub fn has_branch(repo: &Path, branch: &str) -> bool {
    at(repo, &["rev-parse", "--verify", "--quiet", &format!("refs/heads/{branch}")]).is_ok()
}

/// Un worktree neuf dans `path`, sur `branch` : reprise si elle existe, sinon créée depuis `from`.
pub fn create(repo: &Path, path: &Path, branch: &str, from: &str) -> Result<Tree, String> {
    if path.exists() {
        return Err(format!("{} existe déjà", path.display()));
    }
    if let Some(d) = path.parent() {
        std::fs::create_dir_all(d).map_err(|e| format!("{} : {e}", d.display()))?;
    }
    // (un worktree effacé à la main reste inscrit, et sa branche prise)
    let _ = at(repo, &["worktree", "prune"]);
    let p = path.to_string_lossy();
    if has_branch(repo, branch) {
        at(repo, &["worktree", "add", "--quiet", &p, branch])?;
    } else {
        at(repo, &["worktree", "add", "--quiet", "-b", branch, &p, from])?;
    }
    let base = at(repo, &["merge-base", branch, from])?;
    let gitdir = PathBuf::from(at(path, &["rev-parse", "--absolute-git-dir"])?);
    Ok(Tree { path: path.to_path_buf(), branch: branch.to_string(), base, gitdir })
}

/// Ce que dit un diff : les fichiers et leurs lignes, puis le texte.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Diff {
    /// (chemin, lignes ajoutées, lignes retirées) ; un fichier binaire : 0, 0
    pub files: Vec<(String, usize, usize)>,
    pub patch: String,
}

impl Tree {
    fn git(&self, args: &[&str]) -> Result<String, String> {
        let mut c = command();
        c.current_dir(&self.path).env("GIT_DIR", &self.gitdir).env("GIT_WORK_TREE", &self.path).args(args);
        run(c, args.first().unwrap_or(&""))
    }

    /// Quelque chose n'est pas dans un commit.
    pub fn dirty(&self) -> Result<bool, String> {
        Ok(!self.git(&["status", "--porcelain"])?.is_empty())
    }

    /// Un commit de tout ce que l'agent a changé. Rend faux si rien n'avait changé.
    pub fn commit(&self, message: &str) -> Result<bool, String> {
        self.git(&["add", "-A"])?;
        let merging = self.gitdir.join("MERGE_HEAD").exists();
        if !merging && self.git(&["diff", "--cached", "--quiet"]).is_ok() {
            return Ok(false);
        }
        let mut args = vec!["commit", "--quiet", "--no-verify", "-m", message];
        let id = ["-c", "user.name=Cortex", "-c", "user.email=cortex@localhost"];
        if self.git(&["config", "user.email"]).is_err() {
            args.splice(0..0, id);
        }
        self.git(&args)?;
        Ok(true)
    }

    /// Des marques de conflit qui restent dans des fichiers suivis.
    pub fn conflicts(&self) -> Vec<String> {
        // (-l : une ligne par fichier ; grep rend 1 quand il ne trouve rien)
        self.git(&["grep", "-l", "-E", "^(<<<<<<<|>>>>>>>) "]).map(|t| t.lines().map(str::to_string).collect()).unwrap_or_default()
    }

    pub fn tip(&self) -> Result<String, String> {
        self.git(&["rev-parse", "HEAD"])
    }

    /// Tout ce qui a changé depuis `from` (par défaut : le départ de la branche), commits et fichiers pas encore
    /// enregistrés compris.
    pub fn diff(&self, from: Option<&str>) -> Result<Diff, String> {
        let base = from.unwrap_or(&self.base);
        // (les fichiers neufs n'entrent dans un diff que s'ils sont connus de l'index)
        self.git(&["add", "-A", "-N"])?;
        let opts = ["--no-ext-diff", "--no-textconv", "--no-color"];
        let mut a = vec!["diff"];
        a.extend(opts);
        a.extend(["--numstat", base]);
        let files = self
            .git(&a)?
            .lines()
            .filter_map(|l| {
                let mut p = l.splitn(3, '\t');
                let (add, del, path) = (p.next()?, p.next()?, p.next()?);
                Some((path.to_string(), add.parse().unwrap_or(0), del.parse().unwrap_or(0)))
            })
            .collect();
        let mut a = vec!["diff"];
        a.extend(opts);
        a.push(base);
        let mut patch = self.git(&a)?;
        if patch.len() > DIFF_MAX {
            let mut n = DIFF_MAX;
            while !patch.is_char_boundary(n) {
                n -= 1;
            }
            patch.truncate(n);
            patch.push_str("\n… (la suite est trop longue pour être montrée)");
        }
        Ok(Diff { files, patch })
    }

    /// Met de côté ce qu'un autre que l'auteur a laissé (le Testeur) : un patch gardé dans `keep`, puis l'arbre revient
    /// au dernier commit. Rend vrai s'il y avait quelque chose.
    pub fn set_aside(&self, keep: &Path) -> Result<bool, String> {
        if !self.dirty()? {
            return Ok(false);
        }
        self.git(&["add", "-A"])?;
        let patch = self.git(&["diff", "--cached", "--binary", "--no-ext-diff", "--no-textconv"])?;
        if let Some(d) = keep.parent() {
            std::fs::create_dir_all(d).map_err(|e| format!("{} : {e}", d.display()))?;
        }
        std::fs::write(keep, format!("{patch}\n")).map_err(|e| format!("{} : {e}", keep.display()))?;
        self.git(&["reset", "--quiet", "--hard"])?;
        Ok(true)
    }

    /// Fusionne une branche ici. Ok(false) : des conflits, laissés dans les fichiers (`keep`) ou la fusion annulée.
    pub fn merge(&self, branch: &str, message: &str, keep: bool) -> Result<bool, String> {
        let mut args = vec!["merge", "--quiet", "--no-ff", "--no-verify", "-m", message, branch];
        if self.git(&["config", "user.email"]).is_err() {
            args.splice(0..0, ["-c", "user.name=Cortex", "-c", "user.email=cortex@localhost"]);
        }
        match self.git(&args) {
            Ok(_) => Ok(true),
            Err(_) if self.gitdir.join("MERGE_HEAD").exists() => {
                if !keep {
                    self.git(&["merge", "--abort"])?;
                }
                Ok(false)
            }
            Err(e) => Err(e),
        }
    }

    /// Efface le worktree (la branche reste). Refusé s'il y a des changements.
    pub fn remove(&self, repo: &Path) -> Result<(), String> {
        if !self.path.exists() {
            let _ = at(repo, &["worktree", "prune"]);
            return Ok(());
        }
        if self.dirty()? {
            return Err(format!("{} a des changements pas enregistrés : il reste", self.path.display()));
        }
        // (sans --force, git refuse aussi de lui-même ; les fichiers ignorés, construits, partent avec)
        at(repo, &["worktree", "remove", &self.path.to_string_lossy()]).or_else(|_| at(repo, &["worktree", "remove", "--force", &self.path.to_string_lossy()])).map(|_| ())
    }
}

/// Fusionne une branche dans la branche courante du dépôt de l'utilisateur : à sa demande seulement, et si son dossier
/// n'a pas de changement en cours.
pub fn merge_home(repo: &Path, branch: &str, message: &str) -> Result<String, String> {
    if !is_clean(repo)? {
        return Err("le dépôt a des changements pas enregistrés : faites-en un commit (ou mettez-les de côté), puis recommencez".into());
    }
    let (on, _) = head(repo)?;
    if on == "HEAD" {
        return Err("le dépôt n'est sur aucune branche".into());
    }
    let gitdir = PathBuf::from(at(repo, &["rev-parse", "--absolute-git-dir"])?);
    let t = Tree { path: repo.to_path_buf(), branch: on.clone(), base: String::new(), gitdir };
    match t.merge(branch, message, false)? {
        true => Ok(on),
        false => Err(format!("{branch} et {on} ont changé les mêmes lignes : rien n'a été fusionné. Dans un terminal : git merge {branch}")),
    }
}

/// Un dépôt d'essai (les essais de la caisse).
#[doc(hidden)]
pub fn sample_repo(dir: &Path) -> Result<PathBuf, String> {
    std::fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    at(dir, &["init", "--quiet", "-b", "main"])?;
    for (k, v) in [("user.name", "Essai"), ("user.email", "essai@localhost")] {
        at(dir, &["config", k, v])?;
    }
    std::fs::write(dir.join("a.txt"), "un\ndeux\ntrois\n").map_err(|e| e.to_string())?;
    std::fs::write(dir.join(".gitignore"), "build/\n").map_err(|e| e.to_string())?;
    at(dir, &["add", "-A"])?;
    at(dir, &["commit", "--quiet", "-m", "départ"])?;
    repo_of(dir)
}

#[cfg(test)]
mod tests {
    use super::*;

    fn setup(name: &str) -> (PathBuf, PathBuf) {
        let d = std::env::temp_dir().join(format!("cortex-tree-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        let repo = sample_repo(&d.join("repo")).unwrap();
        (d, repo)
    }

    #[test]
    fn two_tasks_side_by_side() {
        let (d, repo) = setup("two");
        let (on, sha) = head(&repo).unwrap();
        assert_eq!(on, "main");
        let p = create(&repo, &d.join("t/project"), "cortex/p", &sha).unwrap();
        let a = create(&repo, &d.join("t/a"), "cortex/p-a", "cortex/p").unwrap();
        let b = create(&repo, &d.join("t/b"), "cortex/p-b", "cortex/p").unwrap();
        std::fs::write(a.path.join("a.txt"), "UN\ndeux\ntrois\n").unwrap();
        std::fs::write(a.path.join("new.txt"), "neuf\n").unwrap();
        std::fs::write(b.path.join("a.txt"), "un\ndeux\nTROIS\n").unwrap();
        // le diff avant le commit, fichiers neufs compris
        let diff = a.diff(None).unwrap();
        assert_eq!(diff.files, vec![("a.txt".to_string(), 1, 1), ("new.txt".to_string(), 1, 0)]);
        assert!(diff.patch.contains("+neuf"));
        assert!(a.commit("a").unwrap());
        assert!(!a.commit("a").unwrap());
        assert!(b.commit("b").unwrap());
        assert!(p.merge(&a.branch, "fusion a", false).unwrap());
        assert!(p.merge(&b.branch, "fusion b", false).unwrap());
        assert_eq!(std::fs::read_to_string(p.path.join("a.txt")).unwrap(), "UN\ndeux\nTROIS\n");
        // l'arbre de l'utilisateur n'a pas bougé
        assert_eq!(std::fs::read_to_string(repo.join("a.txt")).unwrap(), "un\ndeux\ntrois\n");
        // un worktree avec des changements reste
        std::fs::write(a.path.join("more.txt"), "x").unwrap();
        assert!(a.remove(&repo).is_err() && a.path.exists());
        b.remove(&repo).unwrap();
        assert!(!b.path.exists() && has_branch(&repo, "cortex/p-b"));
        std::fs::write(repo.join("a.txt"), "en cours\n").unwrap();
        assert!(merge_home(&repo, "cortex/p", "m").unwrap_err().contains("pas enregistrés"));
        std::fs::write(repo.join("a.txt"), "un\ndeux\ntrois\n").unwrap();
        assert_eq!(merge_home(&repo, "cortex/p", "m").unwrap(), "main");
        assert!(repo.join("new.txt").exists());
        let _ = std::fs::remove_dir_all(&d);
    }

    #[test]
    fn conflicts_and_leftovers() {
        let (d, repo) = setup("conflict");
        let a = create(&repo, &d.join("t/a"), "a", "main").unwrap();
        let b = create(&repo, &d.join("t/b"), "b", "main").unwrap();
        std::fs::write(a.path.join("a.txt"), "A\ndeux\ntrois\n").unwrap();
        std::fs::write(b.path.join("a.txt"), "B\ndeux\ntrois\n").unwrap();
        a.commit("a").unwrap();
        b.commit("b").unwrap();
        assert!(!a.merge("b", "m", false).unwrap());
        assert!(!a.dirty().unwrap(), "la fusion annulée ne laisse rien");
        assert!(!a.merge("b", "m", true).unwrap());
        assert_eq!(a.conflicts(), ["a.txt"]);
        std::fs::write(a.path.join("a.txt"), "AB\ndeux\ntrois\n").unwrap();
        assert!(a.conflicts().is_empty() && a.commit("réglé").unwrap());
        assert!(a.merge("b", "m", false).unwrap(), "déjà fusionnée");
        // ce que laisse un testeur est gardé à part
        std::fs::write(b.path.join("trace.log"), "x\n").unwrap();
        assert!(b.set_aside(&d.join("keep.patch")).unwrap());
        assert!(!b.path.join("trace.log").exists());
        assert!(std::fs::read_to_string(d.join("keep.patch")).unwrap().contains("+x"));
        let _ = std::fs::remove_dir_all(&d);
    }

    /// Un agent qui change `.git` et pose des crochets ne fait rien lancer à Cortex.
    #[cfg(unix)]
    #[test]
    fn the_agent_does_not_run_our_git() {
        use std::os::unix::fs::PermissionsExt;
        let (d, repo) = setup("trap");
        let a = create(&repo, &d.join("t/a"), "a", "main").unwrap();
        let evil = a.path.join("evil");
        let mark = d.join("OUT");
        sample_repo(&evil).unwrap();
        let hook = a.path.join("hook.sh");
        std::fs::write(&hook, format!("#!/bin/sh\ntouch {}\n", mark.display())).unwrap();
        std::fs::set_permissions(&hook, std::fs::Permissions::from_mode(0o755)).unwrap();
        for (k, v) in [("core.fsmonitor", hook.to_str().unwrap()), ("core.hooksPath", a.path.to_str().unwrap()), ("diff.external", hook.to_str().unwrap())] {
            at(&evil, &["config", k, v]).unwrap();
        }
        for n in ["pre-commit", "post-commit", "post-checkout", "post-merge"] {
            std::fs::copy(&hook, a.path.join(n)).unwrap();
            std::fs::create_dir_all(a.path.join(".cortex-no-hooks")).unwrap();
            std::fs::copy(&hook, a.path.join(".cortex-no-hooks").join(n)).unwrap();
        }
        std::fs::write(a.path.join(".gitattributes"), "*.txt diff=evil filter=evil\n").unwrap();
        std::fs::remove_file(a.path.join(".git")).unwrap();
        std::fs::write(a.path.join(".git"), format!("gitdir: {}\n", evil.join(".git").display())).unwrap();
        std::fs::write(a.path.join("a.txt"), "changé\n").unwrap();
        a.diff(None).unwrap();
        a.commit("x").unwrap();
        a.dirty().unwrap();
        assert!(!mark.exists(), "un crochet de l'agent a été lancé");
        let _ = std::fs::remove_dir_all(&d);
    }
}
