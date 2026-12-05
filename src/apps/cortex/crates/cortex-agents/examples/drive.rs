//! Mène une séance d'un vrai agent depuis la ligne de commande (les essais : tools/cortex/sessiontest.py) :
//!
//!     drive claude|acp PROGRAMME DOSSIER [--brief FICHIER] [--prefix TEXTE] [--mcp NOM=COMMANDE,ARG...]
//!           [--session ID] [--resume ID] [--deny] MESSAGE...
//!
//! Un message par tour ; chaque accord demandé est donné (« Oui ») sauf avec --deny. Une ligne par événement.

use std::time::Duration;

use cortex_agents::{Agent, Engine, Event, McpServer, Spec};

fn main() {
    let mut a: Vec<String> = std::env::args().skip(1).collect();
    if a.len() < 4 {
        eprintln!("drive claude|acp PROGRAMME DOSSIER [options] MESSAGE...");
        std::process::exit(2);
    }
    let engine = if a.remove(0) == "claude" { Engine::ClaudeCode } else { Engine::Acp };
    let program = a.remove(0);
    let mut spec = Spec::new(engine, program, a.remove(0));
    let mut deny = false;
    let mut messages = Vec::new();
    while !a.is_empty() {
        let x = a.remove(0);
        match x.as_str() {
            "--brief" => spec.system_prompt_file = Some(a.remove(0).into()),
            "--prefix" => spec.first_prompt_prefix = Some(a.remove(0)),
            "--session" => spec.session_id = Some(a.remove(0)),
            "--resume" => spec.resume = Some(a.remove(0)),
            "--model" => spec.model = Some(a.remove(0)),
            "--arg" => spec.args.push(a.remove(0)),
            "--deny" => deny = true,
            "--mcp" => {
                let v = a.remove(0);
                let (name, cmd) = v.split_once('=').expect("NOM=COMMANDE");
                let mut parts = cmd.split(',').map(str::to_string);
                spec.mcp.push(McpServer { name: name.into(), command: parts.next().unwrap(), args: parts.collect(), env: vec![] });
            }
            _ => messages.push(x),
        }
    }
    let agent = Agent::spawn(spec, None).unwrap_or_else(|e| {
        eprintln!("drive : {e}");
        std::process::exit(1)
    });
    for m in messages {
        println!("> {m}");
        agent.send(&m, &[]).unwrap();
        loop {
            let Some(e) = agent.recv_timeout(Duration::from_secs(120)) else {
                println!("! délai dépassé");
                std::process::exit(1);
            };
            match &e {
                Event::Text(t) => println!("texte {t:?}"),
                Event::Permission(p) => {
                    println!("accord? {} {:?}", p.tool.title, p.options.iter().map(|o| &o.label).collect::<Vec<_>>());
                    let o = if deny { p.options.iter().find(|o| !o.kind.allows()) } else { p.options.first() };
                    agent.answer(&p.request, o.map(|o| o.id.as_str()).unwrap_or(""), Some("non merci")).unwrap();
                }
                Event::Exited { .. } => {
                    println!("{e:?}");
                    std::process::exit(1);
                }
                _ => println!("{e:?}"),
            }
            if matches!(e, Event::TurnEnd { .. }) {
                break;
            }
        }
    }
    agent.stop();
}
