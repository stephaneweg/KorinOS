//! Le coffre à secrets de Korin (docs/KEYVAULT.md) pour les clés des agents, par la commande `secret` : lancée par
//! Cortex, elle range et relit dans l'espace de Cortex (son identité est celle du programme qui la lance), sous les
//! noms `env/NOM_API_KEY`, comme l'app Vibe.
//!
//! Le coffre ne rend un secret qu'au programme qui l'a rangé : l'app Vibe range les clés de son `.env` dans le sien
//! (et les retire du fichier), que Cortex ne peut pas lire. Cortex garde donc sa propre copie : prise dans le `.env`
//! de Vibe quand il l'y voit (avant que l'app Vibe ne l'emporte), ou donnée une fois par l'utilisateur dans
//! « Nouvelle séance » ; au lancement de vibe-acp, il la lui passe dans son environnement, comme le fait l'app Vibe.
//! Sans coffre (le Pi, Windows, Linux) : rien, les clés restent dans `.env`.

use std::io::Write;
use std::path::PathBuf;
use std::process::{Command, Stdio};

use crate::prep::System;

/// La commande `secret` de ce système.
#[derive(Clone, Debug)]
pub struct Vault {
    program: PathBuf,
}

/// L'état du coffre du compte.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum State {
    Open,
    /// fermé : le lire ouvrirait la carte du mot de passe
    Locked,
    /// pas encore créé (il naîtra au premier secret)
    None,
}

impl Vault {
    /// Le coffre, s'il y en a un (Korin sur PC).
    pub fn of(sys: &System) -> Option<Vault> {
        if !sys.korin {
            return None;
        }
        let program = sys.sys("/bin/secret");
        if !program.is_file() {
            return None;
        }
        let v = Vault { program };
        v.state().map(|_| v)
    }

    fn run(&self, args: &[&str]) -> Option<String> {
        let out = Command::new(&self.program).args(args).stdin(Stdio::null()).stderr(Stdio::null()).output().ok()?;
        out.status.success().then(|| String::from_utf8_lossy(&out.stdout).into_owned())
    }

    /// L'état ; `None` : pas de coffre (le Pi).
    pub fn state(&self) -> Option<State> {
        match self.run(&["status"])?.trim() {
            "ouvert" => Some(State::Open),
            "fermé" => Some(State::Locked),
            _ => Some(State::None),
        }
    }

    /// Les variables dont Cortex a la clé (`env/NOM` : `NOM`) ; `None` si le coffre est fermé (le lire ouvrirait la
    /// carte du mot de passe) ou illisible.
    pub fn vars(&self) -> Option<Vec<String>> {
        match self.state()? {
            State::None => return Some(Vec::new()),
            State::Locked => return None,
            State::Open => {}
        }
        Some(self.run(&["ls"])?.lines().filter_map(|l| l.strip_prefix("env/")).map(str::to_string).collect())
    }

    /// La clé d'une variable.
    pub fn get(&self, var: &str) -> Option<String> {
        self.run(&["get", &format!("env/{var}")]).filter(|v| !v.is_empty())
    }

    /// Range la clé d'une variable (passée par l'entrée standard, jamais sur la ligne de commande).
    pub fn set(&self, var: &str, value: &str) -> Result<(), String> {
        let mut c = Command::new(&self.program)
            .args(["set", &format!("env/{var}")])
            .stdin(Stdio::piped())
            .stdout(Stdio::null())
            .stderr(Stdio::piped())
            .spawn()
            .map_err(|e| format!("secret : {e}"))?;
        if let Some(mut i) = c.stdin.take() {
            i.write_all(value.as_bytes()).map_err(|e| format!("secret : {e}"))?;
        }
        let out = c.wait_with_output().map_err(|e| format!("secret : {e}"))?;
        if out.status.success() {
            Ok(())
        } else {
            Err(format!("le coffre à secrets refuse : {}", String::from_utf8_lossy(&out.stderr).trim()))
        }
    }
}

/// Un faux `secret` pour les essais (un fichier par secret), dans la racine d'essai `root`.
#[cfg(all(test, unix))]
pub(crate) fn fake(root: &std::path::Path) {
    use std::os::unix::fs::PermissionsExt;
    let bin = root.join("bin");
    std::fs::create_dir_all(&bin).unwrap();
    let store = root.join("vault");
    std::fs::create_dir_all(&store).unwrap();
    let script = format!(
        r#"#!/bin/bash
S={store}
case "$1" in
  status) echo ouvert ;;
  ls) cd "$S" && for f in *; do [ -f "$f" ] && echo "${{f//%//}}"; done ;;
  get) f="$S/${{2//\//%}}"; [ -f "$f" ] || exit 1; cat "$f" ;;
  set) cat > "$S/${{2//\//%}}" ;;
  *) exit 2 ;;
esac
"#,
        store = store.display()
    );
    let p = bin.join("secret");
    std::fs::write(&p, script).unwrap();
    std::fs::set_permissions(&p, std::fs::Permissions::from_mode(0o755)).unwrap();
}

#[cfg(all(test, unix))]
mod tests {
    use super::*;

    #[test]
    fn keeps_keys() {
        let d = std::env::temp_dir().join(format!("cortex-vault-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        fake(&d);
        let sys = System { korin: true, root: d.clone(), home: d.join("home"), vars: Default::default() };
        let v = Vault::of(&sys).unwrap();
        assert_eq!(v.state(), Some(State::Open));
        assert_eq!(v.get("MISTRAL_API_KEY"), None);
        v.set("MISTRAL_API_KEY", "m-cle").unwrap();
        assert_eq!(v.get("MISTRAL_API_KEY").as_deref(), Some("m-cle"));
        assert_eq!(v.vars().unwrap(), vec!["MISTRAL_API_KEY".to_string()]);
        // hors de Korin : pas de coffre
        assert!(Vault::of(&System { korin: false, ..sys }).is_none());
        let _ = std::fs::remove_dir_all(&d);
    }
}
