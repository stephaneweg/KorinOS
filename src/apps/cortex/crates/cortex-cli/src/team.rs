//! `cortex run`, `runs`, `answer`, `tell`, `pause` : un projet confié à l'équipe, depuis un terminal (docs/etude/
//! CORTEX-EQUIPE.md §4). L'app fait la même chose : elle lance `cortex run --continue` et lit les mêmes fichiers.

use cortex_agents::prep::System;
use cortex_core::config::{Config, Places};
use cortex_team::run::{create, used_text, Coordinator, NewRun};
use cortex_team::office::{Office, OfficeServer};
use cortex_team::store::{Limits, Order, Run, Status, Store};
use cortex_team::{job, mcp, wall};

use crate::{out, Args, Fail};

fn store() -> Store {
    Store::new(&Places::detect().data_dir)
}

/// Un projet par son identifiant, ou le début.
fn find(st: &Store, id: &str) -> Result<Run, Fail> {
    let mut v = st.list();
    v.retain(|r| !id.is_empty() && r.id.starts_with(id));
    match v.len() {
        1 => Ok(v.remove(0)),
        0 => Err(Fail(format!("projet inconnu : {id} (cortex runs)"), 3)),
        _ => Err(Fail(format!("plusieurs projets commencent par {id}"), 2)),
    }
}

fn status(st: &Store, r: &Run) -> String {
    match r.status {
        Status::Running if !st.alive(&r.id) => "à reprendre".into(),
        Status::Running if r.now.is_empty() => "en cours".into(),
        Status::Running => r.now.clone(),
        Status::Paused => format!("arrêté : {}", r.reason),
        Status::Quota => "attend le quota".into(),
        Status::Waiting => "t'attend".into(),
        Status::Done => "fini".into(),
        Status::Dropped => "abandonné".into(),
    }
}

pub fn run(a: &Args) -> Result<(), Fail> {
    let st = store();
    let sys = System::detect();
    let num = |k: &str| a.get(k).map(|v| v.replace(',', ".").parse::<f64>().map_err(|_| Fail(format!("--{k} : un nombre"), 2))).transpose();
    let id = match a.get("continue") {
        Some(id) => find(&st, id)?.id,
        None => {
            let size = a.get("size").unwrap_or("change").to_string();
            let mut limits = Limits::of(&size);
            if let Some(n) = num("turns")? {
                limits.turns = n.max(0.0) as u32;
            }
            limits.hours = num("hours")?.unwrap_or(limits.hours);
            limits.cost = num("cost")?.unwrap_or(limits.cost);
            let allow = a.all("allow");
            let req = NewRun {
                title: a.get("title").unwrap_or("").into(),
                request: crate::need_word(a, "la demande")?,
                size,
                repo: match a.get("repo") {
                    Some(d) => d.into(),
                    None => std::env::current_dir().map_err(|e| Fail(e.to_string(), 1))?,
                },
                commands: (!allow.is_empty()).then_some(allow),
                limits: Some(limits),
                unconfined: a.has("unconfined"),
            };
            let mut m = crate::open()?;
            let r = create(&mut m, &st, &sys, &req)?;
            out(&format!("projet {} « {} », branche {}", r.id, r.title, r.branch));
            r.id
        }
    };
    if a.has("no-start") {
        return Ok(());
    }
    let beside = std::env::current_exe().ok();
    // (l'agent lance ce même programme pour ses outils)
    let cortex = beside.as_deref().map_or_else(|| sys.cortex(None), |p| p.to_string_lossy().into_owned());
    let mut c = Coordinator::open(crate::open()?, st, sys, cortex, &id, !a.has("quiet"))?;
    let s = c.work(a.has("once"))?;
    show(&store(), &c.run);
    match s {
        Status::Paused => Err(Fail(c.run.reason.clone(), 1)),
        _ => Ok(()),
    }
}

fn show(st: &Store, r: &Run) {
    out(&format!("{}  {}  ({}, {}, {} tours, {})", r.id, r.title, r.size, status(st, r), r.used.turns, used_text(&r.used)));
    for c in &r.calls {
        out(&format!("  appel {} de {} : {}", c.n, c.from, c.text.replace('\n', "\n    ")));
        if !c.choices.is_empty() {
            out(&format!("    choix : {}", c.choices.join(" · ")));
        }
        if !c.advice.is_empty() {
            out(&format!("    conseil : {}", c.advice));
        }
        out(&format!("    cortex answer {} {} <réponse> [--no]", r.id, c.n));
    }
}

pub fn runs(a: &Args) -> Result<(), Fail> {
    let st = store();
    if let Some(id) = a.words.first() {
        let r = find(&st, id)?;
        show(&st, &r);
        for e in st.thread(&r.id) {
            let to = if e.to.is_empty() { String::new() } else { format!(" → {}", e.to) };
            out(&format!("  {:>3} {}{to} ({}) : {}", e.n, e.from, e.kind, e.text.replace('\n', "\n      ")));
        }
        return Ok(());
    }
    let v = st.list();
    if v.is_empty() {
        out("aucun projet confié à l'équipe (cortex run <demande>)");
    }
    v.iter().for_each(|r| show(&st, r));
    Ok(())
}

/// `answer <projet> <n> [réponse] [--no]`, `tell <projet> <texte>`, `pause <projet>`.
pub fn order(a: &Args) -> Result<(), Fail> {
    let st = store();
    let r = find(&st, a.words.first().map(String::as_str).unwrap_or(""))?;
    let rest = |n: usize| a.words.iter().skip(n).cloned().collect::<Vec<_>>().join(" ");
    let o = match a.cmd.as_str() {
        "answer" => {
            let n = a.words.get(1).and_then(|n| n.parse().ok()).ok_or_else(|| Fail("cortex answer <projet> <numéro de l'appel> <réponse>".into(), 2))?;
            if !r.calls.iter().any(|c| c.n == n) {
                return Err(Fail(format!("aucun appel {n} n'attend"), 3));
            }
            Order::Answer { call: n, text: rest(2), ok: !a.has("no") }
        }
        "tell" if a.words.len() > 1 => Order::Say { text: rest(1) },
        "tell" => return Err(Fail("cortex tell <projet> <texte>".into(), 2)),
        _ => Order::Pause,
    };
    st.order(&r.id, &o)?;
    out(if st.alive(&r.id) { "transmis" } else { "noté ; le projet ne tourne pas : cortex run --continue <projet>" });
    Ok(())
}

/// `confine --check`, `confine -- <commande>…` (wall.rs).
pub fn confine(args: &[String]) -> std::process::ExitCode {
    let r = match args.first().map(String::as_str) {
        Some("--check") => wall::check(&store()).map(|()| 0),
        Some("--") => wall::run_inside(&args[1..]),
        _ => Err("cortex confine -- <commande>, ou --check".into()),
    };
    match r {
        Ok(n) => std::process::ExitCode::from(n.clamp(0, 255) as u8),
        Err(e) => {
            eprintln!("cortex confine : {e}");
            std::process::ExitCode::from(126)
        }
    }
}

pub fn login() -> Result<(), Fail> {
    let (cmd, env) = wall::login(&System::detect(), &store())?;
    let s = std::process::Command::new(&cmd[0]).args(&cmd[1..]).envs(env).status().map_err(|e| Fail(format!("{} : {e}", cmd[0]), 1))?;
    if s.success() { Ok(()) } else { Err(Fail("la connexion n'a pas abouti".into(), 1)) }
}

/// `office` seul : le serveur MCP du quotidien, pour un rôle (`--role`). Avec un mot : ce qui est proposé.
pub fn office(a: &Args) -> Result<(), Fail> {
    let places = Places::detect();
    let mut config = Config::load(&places).map_err(|e| Fail(e, 1))?;
    let office = Office::new(places.clone(), &config);
    let arg = || a.words.get(1).cloned().ok_or_else(|| Fail(format!("cortex office {} : il manque quoi", a.words[0]), 2));
    match a.words.first().map(String::as_str) {
        None => {
            let m = crate::open()?;
            let id = a.get("role").ok_or_else(|| Fail("cortex office --role <rôle> (le serveur MCP), ou list, accept, reject, open, close".into(), 2))?;
            let role = m.role(id).filter(|r| !r.office.is_empty()).ok_or_else(|| Fail(format!("« {id} » n'est pas un rôle qui lit le quotidien"), 2))?;
            let session = std::env::var("CORTEX_SESSION").unwrap_or_default();
            mcp::serve(&mut OfficeServer { office, reads: role.office, role: role.id, session }).map_err(|e| Fail(format!("office : {e}"), 1))
        }
        Some("list") => {
            let v = office.pending();
            if v.is_empty() {
                out("rien à valider");
            }
            v.iter().for_each(|p| out(&format!("{}  {}{}", p.id, p.title(), if p.source.is_empty() { String::new() } else { format!("  ({})", p.source) })));
            Ok(())
        }
        Some("accept") => {
            match office.accept(&arg()?)? {
                Some(f) => out(&format!("brouillon : {} (mail --compose)", f.display())),
                None => out("écrit"),
            }
            Ok(())
        }
        Some("reject") => Ok(office.reject(&arg()?)?),
        Some(w @ ("open" | "close")) => {
            let (what, on) = (arg()?, w == "open");
            match what.as_str() {
                "calendar" => config.office.calendar = on,
                "budget" => config.office.budget = on,
                m if on && !office.mailboxes().iter().any(|x| x == m) => {
                    return Err(Fail(format!("pas de compte de courrier « {m} ». Il y a : {}", office.mailboxes().join(", ")), 2));
                }
                m => {
                    config.office.mail.retain(|x| x != m);
                    if on {
                        config.office.mail.push(m.into());
                    }
                }
            }
            config.save(&places).map_err(|e| Fail(format!("config.toml : {e}"), 1))?;
            out(if on { "ouvert : ce que les agents en lisent part chez leur fournisseur" } else { "fermé" });
            Ok(())
        }
        Some(w) => Err(Fail(format!("cortex office {w} : inconnu"), 2)),
    }
}

/// `job <nom>`, `job add`, `job remove`, `jobs`.
pub fn job(a: &Args) -> Result<(), Fail> {
    let places = Places::detect();
    let word = |i: usize| a.words.get(i).cloned().unwrap_or_default();
    if a.cmd == "jobs" || a.words.is_empty() {
        let v = job::JobFile::list(&places);
        if v.is_empty() {
            out("aucune tâche planifiée");
        }
        for j in v {
            match j {
                Ok(j) => {
                    let when = std::fs::read_to_string(job::taskd_path(&places, &j.name)).unwrap_or_default();
                    let when = when.lines().find_map(|l| l.strip_prefix("when")).map_or("pas planifiée", |w| w.trim_start_matches([' ', '=']));
                    out(&format!("{}  {}  {when}  {}", j.name, j.role, j.dir));
                }
                Err(e) => out(&e),
            }
        }
        return Ok(());
    }
    match word(0).as_str() {
        "add" => {
            let m = crate::open()?;
            let j = job::JobFile {
                name: word(1),
                role: a.get("role").unwrap_or("").into(),
                dir: a.get("dir").unwrap_or("").into(),
                branch: a.get("branch").unwrap_or("").into(),
                minutes: a.get("minutes").unwrap_or("60").parse().map_err(|_| Fail("--minutes : un nombre".into(), 2))?,
                turns: a.get("turns").unwrap_or("60").parse().map_err(|_| Fail("--turns : un nombre".into(), 2))?,
                unconfined: a.has("unconfined"),
                prompt: a.words.iter().skip(2).cloned().collect::<Vec<_>>().join(" "),
            };
            if !job::good_name(&j.name) {
                return Err(Fail("cortex job add <nom> : a-z, 0-9, -".into(), 2));
            }
            // (relu comme taskd le fera lancer)
            let j = job::JobFile::parse(&j.name, &j.render())?;
            m.role(&j.role).ok_or_else(|| Fail(format!("pas de rôle « {} »", j.role), 2))?;
            j.save(&places)?;
            match a.get("when") {
                Some(w) if cfg!(target_os = "korin") => job::schedule(&places, &j, w)?,
                Some(_) => out(&format!("ici, planifie toi-même « cortex job {} » (cron, Planificateur de tâches)", j.name)),
                None => {}
            }
            out(&format!("{} : prête", j.name));
            Ok(())
        }
        "remove" => Ok(job::unschedule(&places, &word(1))?),
        name => {
            let j = job::JobFile::load(&places, name)?;
            let mut m = crate::open()?;
            let sys = System::detect();
            let cortex = std::env::current_exe().map_or_else(|_| sys.cortex(None), |p| p.to_string_lossy().into_owned());
            let (path, e) = match job::run(&mut m, &places, &sys, &cortex, &j) {
                Ok(p) => (p, None),
                Err((p, e)) => (p, Some(e)),
            };
            out(&std::fs::read_to_string(&path).unwrap_or_default());
            e.map_or(Ok(()), |e| Err(Fail(e, 1)))
        }
    }
}
