//! Une tâche planifiée (docs/etude/AGENTS-PLANIFIES.md, CORTEX-EQUIPE.md étape 10) : `cortex job <nom>`, lancé par taskd
//! (Korin), cron ou le Planificateur de Windows. Un rôle, une consigne écrite d'avance, un tour sans personne, un compte
//! rendu. Un rôle qui écrit travaille sur une branche à part ; rien n'est fusionné ni envoyé, et un agent ne crée ni ne
//! change aucune tâche planifiée : ses fichiers sont hors de sa portée.
//!
//! `<réglages>/jobs/<nom>.job`, une clé par ligne puis la consigne après une ligne vide :
//!
//! ```text
//! role    = reviewer
//! dir     = ~/src/korin
//! branch  = agents/nuit        (un rôle qui écrit ; sans : agents/<nom>)
//! minutes = 60
//! turns   = 60
//! ```

use std::path::PathBuf;
use std::time::{Duration, Instant};

use cortex_agents::prep::{self, Plan, System};
use cortex_agents::{envelope, Agent, Event, ToolStatus};
use cortex_core::config::Places;
use cortex_core::team::{now, Tools};
use cortex_core::{date, BriefRequest, Memory};

use crate::store::Store;
use crate::{seat, tree, wall};

#[derive(Clone, Debug, PartialEq)]
pub struct JobFile {
    pub name: String,
    pub role: String,
    pub dir: String,
    pub branch: String,
    pub minutes: u64,
    pub turns: u32,
    /// sans la barrière du système : l'utilisateur l'a accepté
    pub unconfined: bool,
    pub prompt: String,
}

pub fn good_name(n: &str) -> bool {
    !n.is_empty() && n.len() <= 40 && n.chars().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '-')
}

pub fn dir(places: &Places) -> PathBuf {
    places.config_dir.join("jobs")
}

impl JobFile {
    pub fn parse(name: &str, text: &str) -> Result<JobFile, String> {
        let mut j = JobFile { name: name.into(), role: String::new(), dir: String::new(), branch: String::new(), minutes: 60, turns: 60, unconfined: false, prompt: String::new() };
        let text = text.replace("\r\n", "\n");
        let (head, body) = text.split_once("\n\n").unwrap_or((&text, ""));
        for l in head.lines().map(str::trim).filter(|l| !l.is_empty() && !l.starts_with('#')) {
            let (k, v) = l.split_once('=').ok_or_else(|| format!("{name}.job : « {l} »"))?;
            let (k, v) = (k.trim(), v.trim());
            let n = || v.parse::<u64>().ok().filter(|n| (1..=1440).contains(n)).ok_or_else(|| format!("{name}.job : {k} : un nombre de 1 à 1440"));
            match k {
                "role" => j.role = v.into(),
                "dir" => j.dir = v.into(),
                "branch" => j.branch = v.into(),
                "minutes" => j.minutes = n()?,
                "turns" => j.turns = n()? as u32,
                "unconfined" => j.unconfined = v == "yes",
                // (une clé mal écrite ne doit pas passer pour un réglage en place)
                _ => return Err(format!("{name}.job : clé inconnue « {k} »")),
            }
        }
        j.prompt = body.trim().into();
        if j.role.is_empty() || j.prompt.is_empty() {
            return Err(format!("{name}.job : il faut un rôle (role = …) et une consigne, après une ligne vide"));
        }
        Ok(j)
    }

    pub fn render(&self) -> String {
        let mut s = format!("role    = {}\n", self.role);
        for (k, v) in [("dir     ", &self.dir), ("branch  ", &self.branch)] {
            if !v.is_empty() {
                s.push_str(&format!("{k}= {v}\n"));
            }
        }
        s.push_str(&format!("minutes = {}\nturns   = {}\n", self.minutes, self.turns));
        if self.unconfined {
            s.push_str("unconfined = yes\n");
        }
        format!("{s}\n{}\n", self.prompt.trim())
    }

    pub fn load(places: &Places, name: &str) -> Result<JobFile, String> {
        if !good_name(name) {
            return Err(format!("nom de tâche planifiée : « {name} » (a-z, 0-9, -)"));
        }
        let p = dir(places).join(format!("{name}.job"));
        JobFile::parse(name, &std::fs::read_to_string(&p).map_err(|e| format!("{} : {e}", p.display()))?)
    }

    pub fn save(&self, places: &Places) -> Result<(), String> {
        let d = dir(places);
        std::fs::create_dir_all(&d).map_err(|e| format!("{} : {e}", d.display()))?;
        cortex_core::fsutil::write_atomic(&d.join(format!("{}.job", self.name)), self.render().as_bytes()).map_err(|e| e.to_string())
    }

    pub fn list(places: &Places) -> Vec<Result<JobFile, String>> {
        let mut names: Vec<String> = std::fs::read_dir(dir(places))
            .into_iter()
            .flatten()
            .flatten()
            .filter_map(|e| e.file_name().into_string().ok()?.strip_suffix(".job").map(str::to_string))
            .collect();
        names.sort();
        names.iter().map(|n| JobFile::load(places, n)).collect()
    }
}

/// Le fichier de taskd (Korin, docs/TACHES.md).
pub fn taskd_path(places: &Places, name: &str) -> PathBuf {
    places.expand("HOME:/etc/tasks").join(format!("cortex-{name}.task"))
}

/// La planifie. `when` : « daily 08:00 », « weekly mon,fri 18:30 », « every 2 h »…
pub fn schedule(places: &Places, j: &JobFile, when: &str) -> Result<(), String> {
    let when = when.trim();
    if when.is_empty() || when.contains('\n') {
        return Err("quand ? « daily 08:00 », « weekly mon,fri 18:30 », « every 2 h »".into());
    }
    let p = taskd_path(places, &j.name);
    if let Some(d) = p.parent() {
        std::fs::create_dir_all(d).map_err(|e| format!("{} : {e}", d.display()))?;
    }
    // (taskd laisse un peu plus que le délai de la tâche, qui range derrière elle)
    let text = format!(
        "name     = Cortex : {}\nenabled  = 1\nkind     = program\nrun      = /bin/cortex job {}\nwhen     = {when}\ntimeout  = {}\nnet_only = 1\nnotify   = always\n",
        j.name,
        j.name,
        j.minutes * 60 + 120
    );
    cortex_core::fsutil::write_atomic(&p, text.as_bytes()).map_err(|e| format!("{} : {e}", p.display()))?;
    tell_taskd(&j.name);
    Ok(())
}

pub fn unschedule(places: &Places, name: &str) -> Result<(), String> {
    if !good_name(name) {
        return Err(format!("tâche planifiée inconnue : {name}"));
    }
    let _ = std::fs::remove_file(taskd_path(places, name));
    tell_taskd(name);
    std::fs::remove_file(dir(places).join(format!("{name}.job"))).map_err(|e| format!("{name} : {e}"))
}

/// taskd ne relit ses fichiers qu'à l'annonce d'un changement : `tasks enable` la fait.
fn tell_taskd(name: &str) {
    if cfg!(target_os = "korin") {
        let _ = std::process::Command::new("/bin/tasks").args(["enable", &format!("cortex-{name}")]).output();
    }
}

/// Un passage, et son compte rendu.
pub fn run(mem: &mut Memory, places: &Places, sys: &System, cortex: &str, j: &JobFile) -> Result<PathBuf, (PathBuf, String)> {
    let store = Store::new(&places.data_dir);
    let mut report = format!("# {} · {}\n\nrôle : {}\n\n", j.name, date::iso(date::today()), j.role);
    let r = turn(mem, places, sys, cortex, j, &store, &mut report);
    if let Err(e) = &r {
        report.push_str(&format!("\n**Pas fini** : {e}\n"));
    }
    let d = store.data.join("jobs");
    let p = d.join(format!("{}-{}.md", j.name, now()));
    let _ = std::fs::create_dir_all(&d);
    if let Err(e) = std::fs::write(&p, &report) {
        return Err((p, e.to_string()));
    }
    r.map_or_else(|e| Err((p.clone(), e)), |()| Ok(p.clone()))
}

fn turn(mem: &mut Memory, places: &Places, sys: &System, cortex: &str, j: &JobFile, store: &Store, report: &mut String) -> Result<(), String> {
    let role = mem.role(&j.role).ok_or_else(|| format!("pas de rôle « {} »", j.role))?;
    let walled = wall::ready(sys);
    let dir = if j.dir.is_empty() { store.desk().join("home") } else { places.expand(&j.dir) };
    if j.dir.is_empty() {
        std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
    }
    let writes = role.tools >= Tools::Edit;
    // (un rôle sans fichiers ni commandes ne lance rien : la barrière n'a rien à tenir)
    if role.tools == Tools::Build && !walled && !j.unconfined {
        return Err(wall::WHY.replace("--unconfined", "unconfined = yes"));
    }
    // sous la barrière, l'agent ne lit que les dossiers de l'équipe : un dépôt passe donc par un worktree même en lecture
    let repo = if j.dir.is_empty() { None } else { tree::repo_of(&dir).ok() };
    let tree = match (&repo, writes || walled) {
        (Some(repo), true) => {
            let branch = if j.branch.is_empty() { format!("agents/{}", j.name) } else { j.branch.clone() };
            let (_, sha) = tree::head(repo)?;
            let path = store.desk().join("trees").join("jobs").join(format!("{}-{}", j.name, now()));
            Some(tree::create(repo, &path, &branch, &sha)?)
        }
        (None, true) if writes => return Err(format!("« {} » n'est pas un dépôt git : un rôle qui écrit a besoin d'une branche à lui", j.dir)),
        _ => None,
    };
    let cwd = tree.as_ref().map_or(dir.clone(), |t| t.path.clone());
    let s = seat::seat(mem, &role, None, cortex, writes && tree.is_some(), true)?;
    let mut env = s.envelope.clone();
    env.max_turns = Some(j.turns);
    let brief = if s.closed {
        s.rules.clone()
    } else {
        let b = mem.brief(&BriefRequest { cwd: Some(dir), agent: role.engine.clone(), local: false, budget: None }).map_err(|e| e.to_string())?;
        format!("{}\nPersonne n'est là pendant ce tour : termine par un compte rendu court et exact, que l'utilisateur lira plus tard.\n\n{}", s.rules, b.text)
    };
    let desk = store.desk().join("desk");
    let id = cortex_agents::new_id();
    let plan = Plan {
        agent: prep::agent(&role.engine).ok_or("moteur inconnu")?,
        cwd,
        session: id.clone(),
        resume: None,
        brief: Some(brief),
        brief_file: desk.join(format!("job-{}.md", &id[..8])),
        // (enfermé, l'agent ne lit pas la mémoire lui-même : ses outils seraient en erreur)
        memory_tools: s.memory_tools && !walled,
        cortex: cortex.into(),
        model: role.model.clone(),
        envelope: Some(env.clone()),
        mcp_args: s.mcp_args.clone(),
        servers: s.servers.clone(),
    };
    let mut spec = prep::spec(&plan, sys)?;
    // (le rôle du quotidien n'a ni fichier ni commande, et son serveur lit le calendrier : il reste hors du bac)
    if walled && !s.closed && !j.unconfined {
        wall::confine(&mut spec, sys, cortex, store)?;
    }
    let a = Agent::spawn(spec, None)?;
    let r = listen(&a, &env, j, report);
    a.stop();
    let _ = std::fs::remove_file(&plan.brief_file);
    if let (Some(t), Some(repo)) = (&tree, &repo) {
        if writes && t.commit(&format!("{} : {}", j.name, date::iso(date::today())))? {
            let d = t.diff(None)?;
            report.push_str(&format!("\n## Changements, sur la branche {}\n\n", t.branch));
            d.files.iter().for_each(|(p, a, r)| report.push_str(&format!("- {p} (+{a} -{r})\n")));
        }
        t.remove(repo)?;
    }
    r
}

fn listen(a: &Agent, env: &envelope::Envelope, j: &JobFile, report: &mut String) -> Result<(), String> {
    let (start, mut text, mut done) = (Instant::now(), String::new(), Vec::new());
    a.send(&j.prompt, &[])?;
    let end = loop {
        if start.elapsed() > Duration::from_secs(j.minutes * 60) {
            break Err(format!("plus de {} min : arrêté", j.minutes));
        }
        let Some(e) = a.recv_timeout(Duration::from_millis(500)) else { continue };
        match e {
            Event::Text(t) => text.push_str(&t),
            Event::Tool(t) if matches!(t.status, ToolStatus::Done | ToolStatus::Failed) => {
                done.push(format!("- {}{}", t.title, if t.status == ToolStatus::Failed { " (échoué)" } else { "" }));
                text.clear();
            }
            Event::Permission(p) => {
                let why = match env.judge(&p) {
                    envelope::Verdict::Deny(m) => m,
                    envelope::Verdict::Ask => "refusé".into(),
                };
                done.push(format!("- refusé : {}", p.tool.title));
                let _ = a.answer(&p.request, envelope::refusal(&p).unwrap_or("deny"), Some(&why));
            }
            Event::Limited { .. } => break Err("le quota de l'abonnement est atteint".into()),
            Event::Error(m) => break Err(m),
            Event::TurnEnd { .. } => break Ok(()),
            Event::Exited { tail, .. } => break Err(format!("l'agent s'est arrêté : {}", tail.lines().last().unwrap_or(""))),
            _ => {}
        }
    };
    report.push_str(text.trim());
    report.push_str(&format!("\n\n## Ce qui a été fait ({} min)\n\n{}\n", start.elapsed().as_secs() / 60, if done.is_empty() { "rien d'autre que répondre".into() } else { done.join("\n") }));
    end
}

/// Les comptes rendus, le dernier d'abord : (fichier, nom, quand).
pub fn reports(data: &std::path::Path) -> Vec<(PathBuf, String, i64)> {
    let mut v: Vec<(PathBuf, String, i64)> = std::fs::read_dir(Store::new(data).data.join("jobs"))
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|e| {
            let p = e.path();
            let (n, t) = p.file_stem()?.to_str()?.rsplit_once('-').map(|(n, t)| (n.to_string(), t.parse().ok()))?;
            Some((p, n, t?))
        })
        .collect();
    v.sort_by_key(|r| std::cmp::Reverse(r.2));
    v
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_file() {
        let t = "# la nuit\nrole = reviewer\ndir = ~/src\nminutes = 30\n\nRelis.\n\nPuis résume.\n";
        let j = JobFile::parse("nuit", t).unwrap();
        assert_eq!((j.role.as_str(), j.minutes, j.turns, j.prompt.as_str()), ("reviewer", 30, 60, "Relis.\n\nPuis résume."));
        assert_eq!(JobFile::parse("nuit", &j.render()).unwrap(), j);
        for bad in ["role = x\n", "role = x\ntool = build\n\ny", "\n\ny", "role = x\nminutes = 0\n\ny"] {
            assert!(JobFile::parse("n", bad).is_err(), "{bad}");
        }
        assert!(good_name("nuit-2") && !good_name("../x") && !good_name("Nuit"));
    }
}
