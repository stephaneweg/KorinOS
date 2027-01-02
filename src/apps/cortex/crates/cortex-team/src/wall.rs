//! La barrière du système autour d'un agent (docs/etude/CORTEX-EQUIPE.md §4.1, §9 étape 5). L'enveloppe (cortex-agents)
//! limite ce que l'agent demande ; une commande permise (des essais, une construction) lance pourtant du code que l'agent
//! a écrit, et ce code fait ce que peut faire le compte. Sous Korin, `cortex confine` met l'agent et tout ce qu'il
//! lance dans un bac à sable du noyau (uid | UID_BAC | UID_AGENT : src/svc/vfs/access.c) : il n'écrit que dans
//! `<données>/team` et son dossier temporaire, et ne lit du compte rien d'autre. Sans retour.
//!
//! Ce que ça ne ferme pas : le réseau (le modèle est en ligne) et la session graphique. Ailleurs (Windows, Linux), ou
//! sur un Korin d'avant cette barrière, [`ready`] dit non et l'utilisateur choisit.

use std::path::{Path, PathBuf};

use cortex_agents::prep::{ClaudeAccount, System};
use cortex_agents::{Engine, Spec};

use crate::store::Store;

/// Pourquoi un projet ne part pas.
pub const WHY: &str = "cette machine n'a pas de barrière du système pour les agents : une commande permise pourrait écrire \
hors du dossier du projet. Pour continuer quand même, acceptez-le (« sans barrière », --unconfined).";

/// Les bits du bac d'un agent (src/kernel/include/korin/sched.h).
#[cfg(target_os = "korin")]
const AGENT: i64 = 0x6000_0000;

#[cfg(all(target_os = "korin", target_arch = "x86_64"))]
fn syscall(n: i64, a: i64) -> i64 {
    let r: i64;
    // SAFETY: GETUID et SETUID ne touchent à aucune mémoire du programme ; rcx et r11 sont perdus, comme le dit l'ABI.
    unsafe {
        std::arch::asm!("syscall", inlateout("rax") n => r, in("rdi") a, in("rsi") 0, in("rdx") 0, in("r10") 0, in("r8") 0, in("r9") 0,
            lateout("rcx") _, lateout("r11") _, options(nostack));
    }
    r
}

#[cfg(all(target_os = "korin", target_arch = "x86_64"))]
fn enter() -> Result<i64, String> {
    const GETUID: i64 = 0x90;
    const SETUID: i64 = 0x91;
    let u = syscall(GETUID, 0);
    if u <= 0 {
        // (l'uid 0 ne s'enferme pas : son bac n'aurait pas de dossier)
        return Err("il faut un compte ordinaire".into());
    }
    if u & AGENT == AGENT {
        return Ok(u);
    }
    let bac = u | AGENT;
    match syscall(SETUID, bac) {
        0 if syscall(GETUID, 0) == bac => Ok(bac),
        r => Err(format!("ce Korin n'a pas le bac à sable des agents ({r})")),
    }
}

#[cfg(not(all(target_os = "korin", target_arch = "x86_64")))]
fn enter() -> Result<i64, String> {
    Err(WHY.into())
}

/// Cette machine a la barrière. Essayé une fois, pour de vrai, par un autre process (on n'en ressort pas).
pub fn ready(sys: &System) -> bool {
    static READY: std::sync::OnceLock<bool> = std::sync::OnceLock::new();
    sys.korin
        && *READY.get_or_init(|| {
            let mut c = std::process::Command::new(sys.cortex(None));
            c.args(["confine", "--check"]).stdin(std::process::Stdio::null()).stdout(std::process::Stdio::null()).stderr(std::process::Stdio::null());
            c.status().is_ok_and(|s| s.success())
        })
}

/// `cortex confine --check` : entre, et regarde ce que le système laisse faire.
pub fn check(store: &Store) -> Result<(), String> {
    let team = store.desk();
    std::fs::create_dir_all(&team).map_err(|e| format!("{} : {e}", team.display()))?;
    let outside = store.data.join(format!("outside-{}", std::process::id()));
    let inside = team.join(format!("inside-{}", std::process::id()));
    std::fs::write(&outside, "x").map_err(|e| format!("{} : {e}", outside.display()))?;
    let _ = std::fs::remove_file(&outside);
    enter()?;
    let wrote = std::fs::write(&outside, "x").is_ok();
    if wrote {
        let _ = std::fs::remove_file(&outside);
        return Err("le bac à sable laisse écrire dehors".into());
    }
    std::fs::write(&inside, "x").map_err(|e| format!("le bac à sable ne laisse pas écrire dans {} : {e}", team.display()))?;
    let _ = std::fs::remove_file(&inside);
    std::fs::read_dir("/bin").map_err(|e| format!("le bac à sable ne laisse pas lire /bin : {e}"))?;
    Ok(())
}

/// `cortex confine -- <commande>…` : entre, puis lance la commande à sa place. Ne revient qu'en erreur.
pub fn run_inside(cmd: &[String]) -> Result<i32, String> {
    let (prog, args) = cmd.split_first().ok_or("cortex confine -- <commande>")?;
    let bac = enter()?;
    let tmp = PathBuf::from(format!("/tmp/{bac}"));
    let _ = std::fs::create_dir_all(&tmp);
    let mut c = std::process::Command::new(prog);
    c.args(args).env("TMPDIR", &tmp);
    #[cfg(unix)]
    {
        // (à la place de ce process : l'arrêter arrête l'agent)
        use std::os::unix::process::CommandExt;
        Err(format!("{prog} : {}", c.exec()))
    }
    #[cfg(not(unix))]
    Ok(c.status().map_err(|e| format!("{prog} : {e}"))?.code().unwrap_or(1))
}

fn claude_dir(store: &Store) -> PathBuf {
    store.desk().join("claude")
}

/// Ce que l'agent enfermé reçoit à la place du dossier du compte.
fn homes(store: &Store) -> Result<Vec<(String, String)>, String> {
    let (home, claude) = (store.desk().join("home"), claude_dir(store));
    for d in [&home, &claude] {
        std::fs::create_dir_all(d).map_err(|e| format!("{} : {e}", d.display()))?;
    }
    let text = |p: &Path| p.to_string_lossy().into_owned();
    Ok(vec![("HOME".into(), text(&home)), ("CLAUDE_CONFIG_DIR".into(), text(&claude))])
}

/// L'équipe enfermée a son propre dossier de Claude Code : elle s'y connecte une fois.
pub fn connected(sys: &System, store: &Store) -> bool {
    let mut s = sys.clone();
    s.vars.insert("CLAUDE_CONFIG_DIR".into(), claude_dir(store).to_string_lossy().into_owned());
    !matches!(s.claude_account(), ClaudeAccount::Unknown)
}

/// La commande qui la connecte (dans un terminal) et son environnement.
pub fn login(sys: &System, store: &Store) -> Result<(Vec<String>, Vec<(String, String)>), String> {
    Ok((vec![sys.cortex(None), "confine".into(), "--".into(), "claude".into(), "auth".into(), "login".into()], homes(store)?))
}

/// Met la barrière autour du lancement.
pub fn confine(spec: &mut Spec, sys: &System, cortex: &str, store: &Store) -> Result<(), String> {
    if spec.engine != Engine::ClaudeCode {
        // (l'agent intégré tourne dans Cortex même : ses commandes sont les siennes)
        return Err("sous la barrière, prenez Claude Code pour ce rôle".into());
    }
    if !connected(sys, store) {
        return Err("l'équipe n'est pas connectée à Claude : cortex team-login, une fois (elle a son propre dossier, à part du tien)".into());
    }
    let program = std::mem::replace(&mut spec.program, cortex.to_string());
    spec.args.splice(0..0, ["confine".into(), "--".into(), program]);
    spec.env.extend(homes(store)?);
    Ok(())
}
