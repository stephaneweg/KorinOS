//! `cortex run`, `runs`, `answer`, `tell`, `pause` : un projet confié à l'équipe, depuis un terminal (docs/etude/
//! CORTEX-EQUIPE.md §4). L'app fait la même chose : elle lance `cortex run --continue` et lit les mêmes fichiers.

use cortex_agents::prep::System;
use cortex_core::config::Places;
use cortex_team::run::{create, used_text, Coordinator, NewRun};
use cortex_team::store::{Limits, Order, Run, Status, Store};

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
