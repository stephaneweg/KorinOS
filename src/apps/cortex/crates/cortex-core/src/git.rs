//! git (SECOND-CERVEAU.md §2.1, §2.5) : la commande `git` (complète sous Korin ; Git for Windows, facultatif). Un
//! commit par écriture du moteur ; un dépôt déclaré par `git =` est cloné puis synchronisé (fetch, fusion, push).
//! Un conflit n'est jamais forcé : la fusion reste en cours, les notes en conflit vont dans « À relire » avec les deux
//! versions, et rien n'est poussé tant qu'il en reste. Les identifiants sont ceux de git : Cortex ne les voit pas.

use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};

/// Une erreur de git : la commande et ce qu'elle a dit.
#[derive(Debug)]
pub struct GitError(pub String);

impl std::fmt::Display for GitError {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "git : {}", self.0)
    }
}

impl std::error::Error for GitError {}

type Result<T> = std::result::Result<T, GitError>;

/// Une note en conflit : les deux versions (absente d'un côté : retirée de ce côté).
#[derive(Clone, Debug, PartialEq)]
pub struct Conflict {
    /// le chemin dans le dépôt, avec des `/`
    pub path: String,
    pub ours: Option<String>,
    pub theirs: Option<String>,
}

/// Ce que la synchronisation a fait.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct SyncReport {
    /// commits reçus
    pub pulled: usize,
    /// commits envoyés
    pub pushed: usize,
    /// les modifications faites hors du moteur, enregistrées avant de fusionner
    pub committed_local: bool,
    pub conflicts: Vec<Conflict>,
    /// le dépôt distant n'a pas répondu : on travaille sur le clone, on réessaiera
    pub offline: Option<String>,
}

/// Ce qu'a fait un commit.
#[derive(Clone, Debug, PartialEq, Eq)]
pub enum Committed {
    Done,
    /// rien n'avait changé
    Nothing,
    /// une fusion est en cours (conflits) : le changement est indexé, il entrera dans le commit de fusion
    Deferred,
}

/// git est-il là ?
/// git est là (demandé une fois : l'app s'en sert pour savoir quoi proposer).
pub fn available() -> bool {
    static AVAILABLE: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    *AVAILABLE.get_or_init(|| {
        let mut c = Command::new("git");
        no_window(&mut c);
        c.arg("--version").stdout(Stdio::null()).stderr(Stdio::null()).status().map(|s| s.success()).unwrap_or(false)
    })
}

/// Sous Windows, un programme de console lancé par l'app ouvrirait une fenêtre (et coûterait d'autant plus).
pub fn no_window(c: &mut Command) {
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        c.creation_flags(0x0800_0000); // CREATE_NO_WINDOW
    }
    #[cfg(not(windows))]
    let _ = c;
}

fn base(dir: Option<&Path>) -> Command {
    let mut c = Command::new("git");
    no_window(&mut c);
    if let Some(d) = dir {
        c.arg("-C").arg(d);
    }
    c.args(["-c", "core.quotepath=false", "-c", "core.autocrlf=false"]);
    c.env("GIT_TERMINAL_PROMPT", "0").env("GIT_MERGE_AUTOEDIT", "no").stdin(Stdio::null());
    c
}

fn run(mut c: Command, what: &str) -> Result<Output> {
    let out = c.output().map_err(|e| GitError(format!("{what} : {e}")))?;
    if out.status.success() {
        Ok(out)
    } else {
        let msg = String::from_utf8_lossy(&out.stderr).trim().to_string();
        let msg = if msg.is_empty() { String::from_utf8_lossy(&out.stdout).trim().to_string() } else { msg };
        Err(GitError(format!("{what} : {msg}")))
    }
}

/// `run`, avec `input` sur l'entrée standard.
fn run_input(mut c: Command, what: &str, input: &[u8]) -> Result<Output> {
    use std::io::Write;
    c.stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped());
    let mut child = c.spawn().map_err(|e| GitError(format!("{what} : {e}")))?;
    if let Some(mut w) = child.stdin.take() {
        // une erreur d'écriture (git sorti tôt) se voit dans son code de sortie
        let _ = w.write_all(input);
    }
    let out = child.wait_with_output().map_err(|e| GitError(format!("{what} : {e}")))?;
    if out.status.success() {
        Ok(out)
    } else {
        let msg = String::from_utf8_lossy(&out.stderr).trim().to_string();
        Err(GitError(format!("{what} : {msg}")))
    }
}

fn text(out: Output) -> String {
    String::from_utf8_lossy(&out.stdout).trim_end().to_string()
}

/// Clone un dépôt dans `dest` (qui ne doit pas exister ou être vide).
pub fn clone(url: &str, dest: &Path, branch: Option<&str>) -> Result<Repo> {
    if let Some(parent) = dest.parent() {
        std::fs::create_dir_all(parent).map_err(|e| GitError(format!("{} : {e}", parent.display())))?;
    }
    let mut c = base(None);
    c.arg("clone").arg("--quiet");
    if let Some(b) = branch {
        // une branche absente (dépôt vide) : on clone sans, elle naîtra au premier commit
        if remote_has_branch(url, b) {
            c.args(["--branch", b]);
        }
    }
    c.arg(url).arg(dest);
    run(c, "clone")?;
    let repo = Repo { root: dest.to_path_buf() };
    if let Some(b) = branch {
        if repo.unborn() {
            // un dépôt vide : la branche voulue sera la première
            let mut c = repo.cmd();
            c.args(["symbolic-ref", "HEAD", &format!("refs/heads/{b}")]);
            run(c, "symbolic-ref")?;
        }
    }
    Ok(repo)
}

fn remote_has_branch(url: &str, branch: &str) -> bool {
    let mut c = base(None);
    c.args(["ls-remote", "--heads", url, branch]);
    run(c, "ls-remote").map(|o| !text(o).is_empty()).unwrap_or(false)
}

/// Un dépôt git.
#[derive(Clone, Debug)]
pub struct Repo {
    pub root: PathBuf,
}

impl Repo {
    /// Le dépôt dont `dir` est la racine (un `.git` dedans), sinon `None` : un dossier dans un dépôt plus grand n'est
    /// pas pris pour un dépôt de mémoire sans qu'on l'ait déclaré.
    pub fn at(dir: &Path) -> Option<Repo> {
        if dir.join(".git").exists() {
            Some(Repo { root: dir.to_path_buf() })
        } else {
            None
        }
    }

    /// Le dépôt qui contient `dir` (pour `subdir`).
    pub fn containing(dir: &Path) -> Option<Repo> {
        let mut c = base(Some(dir));
        c.args(["rev-parse", "--show-toplevel"]);
        let top = text(run(c, "rev-parse").ok()?);
        if top.is_empty() {
            return None;
        }
        Some(Repo { root: PathBuf::from(top) })
    }

    /// `git init` (l'app le propose pour un dossier local qui n'est pas un dépôt).
    pub fn init(dir: &Path) -> Result<Repo> {
        std::fs::create_dir_all(dir).map_err(|e| GitError(format!("{} : {e}", dir.display())))?;
        let mut c = base(Some(dir));
        c.args(["init", "--quiet"]);
        run(c, "init")?;
        Ok(Repo { root: dir.to_path_buf() })
    }

    fn cmd(&self) -> Command {
        base(Some(&self.root))
    }

    /// `-c user.name=… -c user.email=…` quand le dépôt et la machine n'ont pas d'identité.
    fn identity(&self, c: &mut Command) {
        let mut q = self.cmd();
        q.args(["config", "user.name"]);
        if run(q, "config").map(|o| text(o).is_empty()).unwrap_or(true) {
            c.args(["-c", "user.name=Cortex", "-c", "user.email=cortex@localhost"]);
        }
    }

    /// L'adresse d'`origin` (un dossier local qui est un clone : on le synchronise avec elle).
    pub fn origin(&self) -> Option<String> {
        let mut c = self.cmd();
        c.args(["remote", "get-url", "origin"]);
        Some(text(run(c, "remote").ok()?)).filter(|u| !u.is_empty())
    }

    /// Le dépôt n'a encore aucun commit.
    pub fn unborn(&self) -> bool {
        let mut c = self.cmd();
        c.args(["rev-parse", "--verify", "--quiet", "HEAD"]);
        run(c, "rev-parse").is_err()
    }

    /// La branche courante (même sans commit).
    pub fn branch(&self) -> Result<String> {
        let mut c = self.cmd();
        c.args(["symbolic-ref", "--short", "HEAD"]);
        Ok(text(run(c, "symbolic-ref")?))
    }

    /// Une fusion est en cours.
    pub fn merging(&self) -> bool {
        let mut c = self.cmd();
        c.args(["rev-parse", "--verify", "--quiet", "MERGE_HEAD"]);
        run(c, "rev-parse").is_ok()
    }

    /// Les chemins encore en conflit.
    pub fn unmerged(&self) -> Result<Vec<String>> {
        let mut c = self.cmd();
        c.args(["diff", "--name-only", "--diff-filter=U", "-z"]);
        let out = run(c, "diff")?;
        Ok(out.stdout.split(|b| *b == 0).filter(|s| !s.is_empty()).map(|s| String::from_utf8_lossy(s).into_owned()).collect())
    }

    /// Les deux versions d'un chemin en conflit.
    pub fn conflict(&self, path: &str) -> Conflict {
        let side = |n: u8| -> Option<String> {
            let mut c = self.cmd();
            c.args(["show", &format!(":{n}:{path}")]);
            run(c, "show").ok().map(|o| String::from_utf8_lossy(&o.stdout).into_owned())
        };
        Conflict { path: path.to_string(), ours: side(2), theirs: side(3) }
    }

    /// Les conflits en cours.
    pub fn conflicts(&self) -> Result<Vec<Conflict>> {
        Ok(self.unmerged()?.iter().map(|p| self.conflict(p)).collect())
    }

    /// Enregistre ces chemins (relatifs à la racine, avec des `/` ; un chemin retiré l'est aussi) en un commit.
    pub fn commit(&self, paths: &[String], message: &str) -> Result<Committed> {
        if paths.is_empty() {
            return Ok(Committed::Nothing);
        }
        // beaucoup de chemins (un import) : par l'entrée standard, la ligne de commande de Windows est courte
        let many = paths.len() > 100 || paths.iter().map(|p| p.len() + 1).sum::<usize>() > 8000;
        let list: Vec<u8> = paths.iter().flat_map(|p| p.bytes().chain([0])).collect();
        let with_paths = |c: &mut Command| {
            if many {
                c.args(["--pathspec-from-file=-", "--pathspec-file-nul"]);
            } else {
                c.arg("--").args(paths);
            }
        };
        let go = |c: Command, what: &str| if many { run_input(c, what, &list) } else { run(c, what) };
        let mut c = self.cmd();
        c.args(["add", "-A"]);
        with_paths(&mut c);
        go(c, "add")?;
        if self.merging() {
            return Ok(Committed::Deferred);
        }
        let mut q = self.cmd();
        q.args(["diff", "--cached", "--quiet"]);
        if !many {
            q.arg("--").args(paths);
        }
        if q.status().map(|s| s.success()).unwrap_or(false) && !self.unborn() {
            return Ok(Committed::Nothing);
        }
        let mut c = self.cmd();
        self.identity(&mut c);
        c.args(["commit", "--quiet", "--no-verify", "-m", message]);
        with_paths(&mut c);
        match go(c, "commit") {
            Ok(_) => Ok(Committed::Done),
            Err(e) if e.0.contains("nothing to commit") || e.0.contains("no changes added") => Ok(Committed::Nothing),
            Err(e) => Err(e),
        }
    }

    /// Enregistre tout ce qui a changé sous `pathspec` (les modifications faites hors du moteur).
    pub fn commit_all(&self, pathspec: &str, message: &str) -> Result<bool> {
        let mut c = self.cmd();
        // ni le verrou du dossier ni les fichiers d'une écriture en cours
        c.args(["add", "-A", "--", pathspec, ":(exclude,glob)**/.cortex.lock", ":(exclude,glob)**/.*.cortex-tmp"]);
        run(c, "add")?;
        let mut q = self.cmd();
        q.args(["diff", "--cached", "--quiet"]);
        if q.status().map(|s| s.success()).unwrap_or(false) {
            return Ok(false);
        }
        let mut c = self.cmd();
        self.identity(&mut c);
        c.args(["commit", "--quiet", "--no-verify", "-m", message]);
        run(c, "commit")?;
        Ok(true)
    }

    /// Choisit le texte d'une note en conflit (une des deux versions, ou la fusion faite à la main ; `None` : la
    /// retirer), et finit la fusion quand il ne reste plus de conflit. Rend vrai si la fusion est finie.
    pub fn resolve(&self, path: &str, content: Option<&str>) -> Result<bool> {
        let file = crate::fsutil::from_slash(&self.root, path);
        match content {
            Some(t) => crate::fsutil::write_atomic(&file, t.as_bytes()).map_err(|e| GitError(format!("{path} : {e}")))?,
            None => {
                let _ = std::fs::remove_file(&file);
            }
        }
        let mut c = self.cmd();
        c.args(["add", "-A", "--", path]);
        run(c, "add")?;
        self.finish_merge()
    }

    /// Fait le commit de fusion s'il ne reste plus de conflit.
    pub fn finish_merge(&self) -> Result<bool> {
        if !self.merging() {
            return Ok(true);
        }
        if !self.unmerged()?.is_empty() {
            return Ok(false);
        }
        let mut c = self.cmd();
        self.identity(&mut c);
        c.args(["commit", "--quiet", "--no-verify", "--no-edit"]);
        run(c, "commit")?;
        Ok(true)
    }

    fn count(&self, range: &str) -> usize {
        let mut c = self.cmd();
        c.args(["rev-list", "--count", range]);
        run(c, "rev-list").ok().and_then(|o| text(o).parse().ok()).unwrap_or(0)
    }

    fn has_ref(&self, r: &str) -> bool {
        let mut c = self.cmd();
        c.args(["rev-parse", "--verify", "--quiet", r]);
        run(c, "rev-parse").is_ok()
    }

    /// Synchronise avec `origin` : enregistre ce qui a été changé à la main sous `pathspec`, reçoit, fusionne, et
    /// envoie s'il n'y a pas de conflit.
    pub fn sync(&self, branch: Option<&str>, pathspec: &str) -> Result<SyncReport> {
        let mut rep = SyncReport::default();
        if self.merging() {
            // une fusion attend encore qu'on choisisse
            if !self.finish_merge()? {
                rep.conflicts = self.conflicts()?;
                return Ok(rep);
            }
        }
        rep.committed_local = self.commit_all(pathspec, "memory : modifications hors de Cortex")?;
        let branch = match branch {
            Some(b) => b.to_string(),
            None => self.branch()?,
        };
        let mut c = self.cmd();
        c.args(["fetch", "--quiet", "origin"]);
        if let Err(e) = run(c, "fetch") {
            rep.offline = Some(e.0);
            return Ok(rep);
        }
        let remote = format!("origin/{branch}");
        if self.has_ref(&remote) {
            if self.unborn() {
                // rien d'ici encore : prendre ce qui est là-bas
                let mut c = self.cmd();
                c.args(["reset", "--quiet", "--hard", &remote]);
                run(c, "reset")?;
                rep.pulled = self.count("HEAD");
                return Ok(rep);
            }
            rep.pulled = self.count(&format!("HEAD..{remote}"));
            if rep.pulled > 0 {
                let mut c = self.cmd();
                self.identity(&mut c);
                c.args(["merge", "--quiet", "--no-edit", "--no-ff", &remote]);
                if let Err(e) = run(c, "merge") {
                    rep.conflicts = self.conflicts()?;
                    if rep.conflicts.is_empty() {
                        return Err(e);
                    }
                    return Ok(rep);
                }
            }
            rep.pushed = self.count(&format!("{remote}..HEAD"));
        } else if !self.unborn() {
            rep.pushed = self.count("HEAD");
        }
        if rep.pushed > 0 {
            let mut c = self.cmd();
            c.args(["push", "--quiet", "origin", &format!("HEAD:refs/heads/{branch}")]);
            if let Err(e) = run(c, "push") {
                rep.offline = Some(e.0);
                rep.pushed = 0;
            }
        }
        Ok(rep)
    }

    /// Le texte d'un fichier dans un commit (l'historique, « revenir à cette version »).
    pub fn show(&self, rev: &str, path: &str) -> Result<String> {
        let mut c = self.cmd();
        c.args(["show", &format!("{rev}:{path}")]);
        Ok(String::from_utf8_lossy(&run(c, "show")?.stdout).into_owned())
    }

    /// L'historique d'un chemin : (commit, date ISO, auteur, message), du plus récent au plus ancien.
    pub fn log(&self, path: &str, max: usize) -> Result<Vec<(String, String, String, String)>> {
        if self.unborn() {
            return Ok(Vec::new());
        }
        let mut c = self.cmd();
        c.args(["log", &format!("-{max}"), "--format=%H%x1f%cI%x1f%an%x1f%s", "--", path]);
        Ok(text(run(c, "log")?)
            .lines()
            .filter_map(|l| {
                let p: Vec<&str> = l.split('\u{1f}').collect();
                (p.len() == 4).then(|| (p[0].into(), p[1].into(), p[2].into(), p[3].into()))
            })
            .collect())
    }
}
