//! cortex : la commande de la mémoire (docs/etude/SECOND-CERVEAU.md §5.2), pour la personne dans un terminal et pour
//! un agent par son shell. Qui demande décide de ce qui est vu : `--agent <nom>` (ou `CORTEX_AGENT`) pour un agent ;
//! sans eux, la personne si la sortie est un terminal, sinon un agent inconnu (qui ne voit que `ai: yes`).

use std::io::{IsTerminal, Read, Write};
use std::path::PathBuf;
use std::process::ExitCode;

use cortex_core::brief::BriefRequest;
use cortex_core::config::{Config, Places};
use cortex_core::import::ClaudeImport;
use cortex_core::memory::{Error, Memory, Proposal, ReviewItem};
use cortex_core::{Query, Viewer};
use serde_json::json;

mod mcp;
mod setup;

const HELP: &str = "cortex : la mémoire des agents (Cortex)

  cortex search <texte> [--tag t]… [--domain d] [--project p] [--type t] [--lang l] [--limit n] [--json]
  cortex read <note> [--section <titre>] [--json]
  cortex snippet <nom>                    le code seul
  cortex links <note>                     liens et rétroliens
  cortex tags                             le vocabulaire et les synonymes
  cortex propose --title <t> [--domain d]… [--project p]… [--tag t]… [--type t] [--replaces <note>] < texte
  cortex brief [--cwd <dossier>] [--agent <nom>] [--budget <mots>] [--local] [--hook] [--outside] [--stats]
  cortex review                           ce qui attend dans « À relire »
  cortex accept <dossier:inbox/…> [--to <chemin>]      cortex reject <dossier:inbox/…>
  cortex import <dossier> --from claude-memory --project <nom> [--title <t>] [--path <dossier>]… [--folder <f>]
  cortex import <dossier> --from skills [--category <c>] [--folder <f>]
  cortex sync [<dossier de mémoire>]      cortex reindex      cortex check      cortex folders
  cortex mcp [--agent <nom>]              le serveur MCP (stdio) : memory_search, memory_read, memory_propose…
  cortex setup claude-code|vibe|claude-acp|mai [--remove]
                                          le briefing pour cet agent lancé hors de l'app (Claude Code : le
                                          crochet, et hors de Korin le serveur MCP)

Une note se nomme dossier:chemin (perso:domains/wifi/broadcom.md), chemin, ou nom seul.
Qui demande : --agent <nom> ou CORTEX_AGENT (un agent), --user (la personne), --local (modèle local).
Réglages : config.toml (cortex folders dit où) ; CORTEX_HOME : réglages et index dans ce dossier.
";

/// Les arguments : la commande, les mots, les options (`--x v`, répétables ; `--json` sans valeur).
struct Args {
    cmd: String,
    words: Vec<String>,
    opts: Vec<(String, String)>,
}

const FLAGS: &[&str] = &["json", "hook", "user", "local", "stats", "help", "remove", "outside"];

impl Args {
    fn parse(mut it: impl Iterator<Item = String>) -> Result<Args, String> {
        let mut a = Args { cmd: String::new(), words: Vec::new(), opts: Vec::new() };
        while let Some(x) = it.next() {
            if let Some(name) = x.strip_prefix("--") {
                let (name, inline) = match name.split_once('=') {
                    Some((n, v)) => (n.to_string(), Some(v.to_string())),
                    None => (name.to_string(), None),
                };
                if FLAGS.contains(&name.as_str()) {
                    a.opts.push((name, String::new()));
                } else {
                    let v = match inline {
                        Some(v) => v,
                        None => it.next().ok_or_else(|| format!("--{name} attend une valeur"))?,
                    };
                    a.opts.push((name, v));
                }
            } else if a.cmd.is_empty() {
                a.cmd = x;
            } else {
                a.words.push(x);
            }
        }
        Ok(a)
    }

    fn get(&self, k: &str) -> Option<&str> {
        self.opts.iter().rev().find(|(n, _)| n == k).map(|(_, v)| v.as_str())
    }

    fn all(&self, k: &str) -> Vec<String> {
        self.opts.iter().filter(|(n, _)| n == k).flat_map(|(_, v)| v.split(',').map(|s| s.trim().to_string())).filter(|s| !s.is_empty()).collect()
    }

    fn has(&self, k: &str) -> bool {
        self.opts.iter().any(|(n, _)| n == k)
    }

    fn text(&self) -> String {
        self.words.join(" ")
    }

    fn agent_name(&self) -> Option<String> {
        self.get("agent").map(str::to_string).or_else(|| std::env::var("CORTEX_AGENT").ok()).filter(|s| !s.is_empty())
    }

    fn viewer(&self) -> Viewer {
        let local = self.has("local");
        if self.has("user") {
            return Viewer::User;
        }
        match self.agent_name() {
            Some(name) => Viewer::Agent { name, local },
            None if std::io::stdout().is_terminal() => Viewer::User,
            None => Viewer::Agent { name: "inconnu".into(), local },
        }
    }
}

/// Une erreur à afficher, et le code de sortie.
struct Fail(String, u8);

impl From<Error> for Fail {
    fn from(e: Error) -> Self {
        let code = if matches!(e, Error::NotFound(_)) { 3 } else { 1 };
        Fail(e.to_string(), code)
    }
}

impl From<String> for Fail {
    fn from(e: String) -> Self {
        Fail(e, 2)
    }
}

fn open() -> Result<Memory, Fail> {
    let places = Places::detect();
    let config = Config::load(&places).map_err(|e| Fail(e, 1))?;
    let m = Memory::open(places, config)?;
    for w in &m.warnings {
        eprintln!("cortex : {w}");
    }
    Ok(m)
}

fn out(s: &str) {
    let mut o = std::io::stdout().lock();
    let _ = o.write_all(s.as_bytes());
    if !s.ends_with('\n') {
        let _ = o.write_all(b"\n");
    }
}

fn need_word(a: &Args, what: &str) -> Result<String, Fail> {
    let t = a.text();
    if t.trim().is_empty() {
        return Err(Fail(format!("cortex {} : {what} manque (cortex help)", a.cmd), 2));
    }
    Ok(t)
}

fn main() -> ExitCode {
    let args = match Args::parse(std::env::args().skip(1)) {
        Ok(a) => a,
        Err(e) => {
            eprintln!("cortex : {e}");
            return ExitCode::from(2);
        }
    };
    let hook = args.cmd == "brief" && args.has("hook");
    match run(&args) {
        Ok(()) => ExitCode::SUCCESS,
        // un crochet ne doit jamais empêcher une séance de démarrer (l'erreur va dans le journal de l'agent)
        Err(Fail(msg, _)) if hook => {
            eprintln!("cortex brief : {msg}");
            ExitCode::SUCCESS
        }
        Err(Fail(msg, code)) => {
            eprintln!("cortex : {msg}");
            ExitCode::from(code)
        }
    }
}

fn run(a: &Args) -> Result<(), Fail> {
    match a.cmd.as_str() {
        "" | "help" | "-h" => {
            out(HELP);
            Ok(())
        }
        "search" => search(a),
        "read" => read(a),
        "snippet" => {
            let m = open()?;
            let (_, code) = m.snippet(&need_word(a, "le nom")?, &a.viewer())?;
            print!("{code}");
            Ok(())
        }
        "links" => links(a),
        "tags" => tags(a),
        "propose" => propose(a),
        "brief" => brief(a),
        "review" => review(a),
        "accept" | "reject" => accept(a),
        "import" => import(a),
        "sync" => sync(a),
        "reindex" => {
            let mut m = open()?;
            let r = m.reindex()?;
            out(&format!("index refait : {} notes", r.added + r.updated));
            Ok(())
        }
        "check" => {
            let m = open()?;
            let issues = m.check()?;
            if issues.is_empty() {
                out("rien à signaler");
            }
            for i in issues {
                let note = if i.note.is_empty() { String::new() } else { format!(" {}", i.note) };
                out(&format!("{} :{note} {}", i.what, i.detail));
            }
            Ok(())
        }
        "folders" => folders(),
        "setup" => setup_cmd(a),
        "mcp" => {
            let m = open()?;
            mcp::serve(mcp::Server::new(m, a.agent_name(), a.has("local"))).map_err(|e| Fail(format!("mcp : {e}"), 1))
        }
        other => Err(Fail(format!("commande inconnue : {other} (cortex help)"), 2)),
    }
}

fn search(a: &Args) -> Result<(), Fail> {
    let m = open()?;
    let mut q = Query::new(&a.text(), a.viewer());
    q.tags = a.all("tag");
    q.domain = a.get("domain").map(str::to_string);
    q.project = a.get("project").map(str::to_string);
    q.kind = a.get("type").map(str::to_string);
    q.lang = a.get("lang").map(str::to_string);
    if let Some(n) = a.get("limit") {
        q.limit = n.parse().map_err(|_| Fail("--limit : un nombre".into(), 2))?;
    }
    // le projet du dossier courant passe devant
    if let Ok(cwd) = std::env::current_dir() {
        if let Ok(Some((meta, note))) = m.project_for(&cwd, &q.viewer) {
            q.context_project = meta.path.split('/').nth(1).map(str::to_string);
            q.context_domains = note.front.list("domains");
        }
    }
    let hits = m.search(&q)?;
    if a.has("json") {
        let v: Vec<_> = hits
            .iter()
            .map(|h| json!({"note": format!("{}:{}", h.folder, h.path), "title": h.title, "type": h.kind, "date": h.updated, "tags": h.tags, "excerpt": h.excerpt}))
            .collect();
        out(&serde_json::to_string_pretty(&v).unwrap_or_default());
        return Ok(());
    }
    if hits.is_empty() {
        out("aucun résultat");
    }
    for (i, h) in hits.iter().enumerate() {
        let tags = if h.tags.is_empty() { String::new() } else { format!(" [{}]", h.tags.join(", ")) };
        out(&format!("{}. {} ({}:{}, {}){tags}\n   {}", i + 1, h.title, h.folder, h.path, h.updated, h.excerpt));
    }
    Ok(())
}

fn read(a: &Args) -> Result<(), Fail> {
    let m = open()?;
    let v = m.read(&need_word(a, "la note")?, a.get("section"), &a.viewer())?;
    if a.has("json") {
        let links: Vec<_> = v.links.out.iter().map(|l| json!({"target": l.target, "note": l.note.as_ref().map(|n| format!("{}:{}", n.folder, n.path))})).collect();
        let back: Vec<_> = v.links.back.iter().map(|n| format!("{}:{}", n.folder, n.path)).collect();
        out(&serde_json::to_string_pretty(&json!({
            "note": v.name(), "title": v.title, "date": v.front.text("updated"), "text": v.text,
            "sections": v.sections, "links": links, "backlinks": back,
        })).unwrap_or_default());
        return Ok(());
    }
    let date = v.front.text("updated");
    out(&format!("# {} ({}{})\n", v.title, v.name(), if date.is_empty() { String::new() } else { format!(", {date}") }));
    out(v.text.trim_end());
    if a.get("section").is_none() && v.sections.len() > 1 {
        out(&format!("\nSections : {}", v.sections.join(" · ")));
    }
    let found: Vec<String> = v.links.out.iter().filter_map(|l| l.note.as_ref().map(|n| format!("{}:{}", n.folder, n.path))).collect();
    if !found.is_empty() {
        out(&format!("Liens : {}", found.join(", ")));
    }
    if !v.links.back.is_empty() {
        let back: Vec<String> = v.links.back.iter().map(|n| format!("{}:{}", n.folder, n.path)).collect();
        out(&format!("Rétroliens : {}", back.join(", ")));
    }
    Ok(())
}

fn links(a: &Args) -> Result<(), Fail> {
    let m = open()?;
    let l = m.links(&need_word(a, "la note")?, &a.viewer())?;
    out("Liens :");
    for x in &l.out {
        match &x.note {
            Some(n) => out(&format!("  [[{}]] -> {}:{} ({})", x.target, n.folder, n.path, n.title)),
            None => out(&format!("  [[{}]] -> cassé", x.target)),
        }
    }
    out("Rétroliens :");
    for n in &l.back {
        out(&format!("  {}:{} ({})", n.folder, n.path, n.title));
    }
    Ok(())
}

fn tags(a: &Args) -> Result<(), Fail> {
    let m = open()?;
    let v = m.vocabulary(&a.viewer())?;
    if a.has("json") {
        let tags: Vec<_> = v.tags.iter().map(|(t, n)| json!({"tag": t, "notes": n})).collect();
        let syn: Vec<_> = v.synonyms.iter().map(|(h, o)| json!({"tag": h, "synonyms": o})).collect();
        out(&serde_json::to_string_pretty(&json!({"tags": tags, "synonyms": syn})).unwrap_or_default());
        return Ok(());
    }
    let line: Vec<String> = v.tags.iter().map(|(t, n)| format!("{t} ({n})")).collect();
    out(&format!("Étiquettes : {}", if line.is_empty() { "aucune".into() } else { line.join(", ") }));
    for (h, o) in &v.synonyms {
        out(&format!("  {h} : {}", o.join(", ")));
    }
    Ok(())
}

fn propose(a: &Args) -> Result<(), Fail> {
    let title = a.get("title").ok_or_else(|| Fail("--title manque".into(), 2))?.to_string();
    let mut body = String::new();
    if !a.words.is_empty() {
        body = a.text();
    } else if !std::io::stdin().is_terminal() {
        std::io::stdin().read_to_string(&mut body).map_err(|e| Fail(format!("entrée : {e}"), 1))?;
    }
    if body.trim().is_empty() {
        return Err(Fail("le texte de la note manque (sur l'entrée, ou après les options)".into(), 2));
    }
    let author = match a.viewer() {
        Viewer::Agent { name, .. } => name,
        Viewer::User => "@user".to_string(),
    };
    let p = Proposal {
        title,
        body,
        kind: a.get("type").map(str::to_string),
        domains: a.all("domain"),
        projects: a.all("project"),
        tags: a.all("tag"),
        lang: a.get("lang").map(str::to_string),
        replaces: a.get("replaces").map(str::to_string),
        session: a.get("session").map(str::to_string).or_else(|| std::env::var("CORTEX_SESSION").ok()),
    };
    let mut m = open()?;
    let r = m.propose(&p, &author)?;
    if r.accepted {
        out(&format!("acceptée : {}:{}", r.folder, r.path));
    } else {
        out(&format!("proposée, à relire : {}:{}", r.folder, r.path));
    }
    Ok(())
}

/// Ce que Claude Code donne à un crochet sur l'entrée : `{"session_id": …, "cwd": …, …}`.
fn hook_input() -> (Option<PathBuf>, Option<String>) {
    if std::io::stdin().is_terminal() {
        return (None, None);
    }
    let mut s = String::new();
    let _ = std::io::stdin().read_to_string(&mut s);
    let v: serde_json::Value = serde_json::from_str(&s).unwrap_or_default();
    (v["cwd"].as_str().map(PathBuf::from), v["session_id"].as_str().map(str::to_string))
}

fn brief(a: &Args) -> Result<(), Fail> {
    let hook = a.has("hook");
    let (hook_cwd, _) = if hook { hook_input() } else { (None, None) };
    let cwd = a.get("cwd").map(PathBuf::from).or(hook_cwd).or_else(|| std::env::current_dir().ok());
    let agent = a.agent_name().unwrap_or_else(|| if hook { "claude-code".into() } else { "inconnu".into() });
    let budget = match a.get("budget") {
        Some(b) => Some(b.parse().map_err(|_| Fail("--budget : un nombre de mots".into(), 2))?),
        None => None,
    };
    // un agent lancé par l'app de Cortex : il a déjà son briefing (pas deux fois par le crochet)
    if a.has("outside") && std::env::var("CORTEX_BRIEF_GIVEN").is_ok_and(|v| !v.is_empty()) {
        return Ok(());
    }
    let m = open()?;
    // un agent lancé hors de l'app : seulement si l'utilisateur l'a voulu (cortex setup <agent>)
    if a.has("outside") && !m.config.brief.outside.contains(&agent) {
        return Ok(());
    }
    let b = m.brief(&BriefRequest { cwd, agent: agent.clone(), local: a.has("local"), budget })?;
    out(&b.text);
    if a.has("stats") {
        eprintln!(
            "cortex brief : {agent}, {} mots sur {}, projet {}, {} notes{}",
            b.words,
            b.budget,
            b.project.as_deref().unwrap_or("aucun"),
            b.notes.len(),
            if b.cut.is_empty() { String::new() } else { format!(", coupé : {}", b.cut.join(", ")) }
        );
    }
    Ok(())
}

fn split_name(s: &str) -> Result<(String, String), Fail> {
    s.split_once(':').map(|(f, p)| (f.to_string(), p.to_string())).ok_or_else(|| Fail(format!("{s} : attendu dossier:inbox/…"), 2))
}

fn review(a: &Args) -> Result<(), Fail> {
    let m = open()?;
    let items = m.review()?;
    if items.is_empty() {
        out("rien à relire");
    }
    let _ = a;
    for i in items {
        match i {
            ReviewItem::Proposal { folder, path, title, author, replaces } => {
                let r = replaces.map(|r| format!(", remplace {r}")).unwrap_or_default();
                out(&format!("proposition : {folder}:{path} « {title} » ({author}{r})"));
            }
            ReviewItem::SyncCopy { folder, path, original } => out(&format!("copie en conflit : {folder}:{path} (de {original})")),
            ReviewItem::GitConflict { folder, conflict } => out(&format!("conflit git : {folder} {}", conflict.path)),
        }
    }
    Ok(())
}

fn accept(a: &Args) -> Result<(), Fail> {
    let (folder, path) = split_name(&need_word(a, "la proposition")?)?;
    let mut m = open()?;
    if a.cmd == "reject" {
        m.reject(&folder, &path)?;
        out("refusée");
    } else {
        let (f, p) = m.accept(&folder, &path, None, a.get("to"))?;
        out(&format!("acceptée : {f}:{p}"));
    }
    Ok(())
}

fn import(a: &Args) -> Result<(), Fail> {
    let src = PathBuf::from(need_word(a, "le dossier à importer")?);
    let mut m = open()?;
    let folder = match a.get("folder") {
        Some(f) => f.to_string(),
        None => m
            .folders
            .iter()
            .find(|f| f.cfg.write && f.problem.is_none())
            .map(|f| f.cfg.name.clone())
            .ok_or_else(|| Fail("aucun dossier de mémoire où écrire".into(), 1))?,
    };
    let rep = match a.get("from") {
        Some("claude-memory") => {
            let project = a.get("project").ok_or_else(|| Fail("--project manque".into(), 2))?;
            let mut paths = a.all("path");
            if paths.is_empty() {
                // le dépôt qui contient la mémoire importée : une séance qui s'y ouvre est dans le projet
                let top = std::process::Command::new("git")
                    .arg("-C")
                    .arg(&src)
                    .args(["rev-parse", "--show-toplevel"])
                    .output()
                    .ok()
                    .filter(|o| o.status.success())
                    .map(|o| String::from_utf8_lossy(&o.stdout).trim().to_string());
                paths.extend(top);
            }
            let title = a.get("title").unwrap_or(project);
            m.import_claude_memory(&ClaudeImport { src: &src, folder: &folder, project, title, paths })?
        }
        Some("skills") => m.import_skills(&src, &folder, a.get("category"))?,
        _ => return Err(Fail("--from claude-memory ou --from skills".into(), 2)),
    };
    out(&format!(
        "importé dans « {folder} » : {} {}{}{}",
        rep.notes,
        if a.get("from") == Some("skills") { format!("compétences ({} fichiers)", rep.files) } else { "notes".into() },
        rep.summary.map(|s| format!(", résumé {s}")).unwrap_or_default(),
        if rep.skipped.is_empty() { String::new() } else { format!(", sautés : {}", rep.skipped.join(", ")) }
    ));
    Ok(())
}

fn sync(a: &Args) -> Result<(), Fail> {
    let mut m = open()?;
    let names: Vec<String> = if a.words.is_empty() {
        m.folders.iter().filter(|f| f.repo.is_some() && f.cfg.git.is_some()).map(|f| f.cfg.name.clone()).collect()
    } else {
        a.words.clone()
    };
    if names.is_empty() {
        out("aucun dossier de mémoire n'est un dépôt git déclaré (git = …)");
    }
    for n in names {
        let r = m.sync(&n)?;
        let mut line = format!("{n} : {} reçu(s), {} envoyé(s)", r.pulled, r.pushed);
        if r.committed_local {
            line.push_str(", modifications à la main enregistrées");
        }
        if let Some(o) = r.offline {
            line.push_str(&format!(", hors ligne ({o})"));
        }
        if !r.conflicts.is_empty() {
            line.push_str(&format!(", {} conflit(s) dans « À relire »", r.conflicts.len()));
        }
        out(&line);
    }
    Ok(())
}

fn folders() -> Result<(), Fail> {
    let places = Places::detect();
    out(&format!("réglages : {}", places.config_file().display()));
    out(&format!("index : {}", places.index_file().display()));
    let m = open()?;
    for f in &m.folders {
        let mut line = format!("{} : {}", f.cfg.name, f.root.display());
        if let Some(g) = &f.cfg.git {
            line.push_str(&format!(" (git {g})"));
        } else if f.repo.is_some() {
            line.push_str(" (git local)");
        }
        if !f.cfg.write {
            line.push_str(" [lecture seule]");
        }
        if f.cfg.inbox {
            line.push_str(" [propositions]");
        }
        if let Some(p) = &f.problem {
            line.push_str(&format!(" : {p}"));
        }
        out(&line);
    }
    out(&format!("{} notes dans l'index", m.index().count().map_err(Error::from)?));
    Ok(())
}

fn setup_cmd(a: &Args) -> Result<(), Fail> {
    let agent = a.text();
    if !["claude-code", "vibe", "claude-acp", "mai"].contains(&agent.as_str()) {
        return Err(Fail("cortex setup claude-code|vibe|claude-acp|mai [--remove]".into(), 2));
    }
    let remove = a.has("remove");
    // le choix (§4.4) : la liste [brief] outside de config.toml
    let places = Places::detect();
    let mut config = Config::load(&places).map_err(|e| Fail(e, 1))?;
    let had = config.brief.outside.contains(&agent);
    if remove {
        config.brief.outside.retain(|x| x != &agent);
    } else if !had {
        config.brief.outside.push(agent.clone());
    }
    if had == remove {
        config.save(&places).map_err(|e| Fail(format!("{} : {e}", places.config_file().display()), 1))?;
    }
    out(&format!(
        "{agent} : briefing {} ({})",
        if remove { "retiré" } else { "donné au début de chaque séance lancée hors de l'app" },
        places.config_file().display()
    ));
    if agent != "claude-code" {
        // les agents ACP de Korin (Vibe, claude-acp, mai-acp) : libacp (les apps, agent) écrit le briefing de
        // chaque séance par cortex brief --outside ; ils ont le serveur MCP par la séance (mcpServers)
        if !cfg!(target_os = "korin") {
            out(&format!("({agent} le reçoit par libacp, sous Korin ; ici, par l'app Cortex)"));
        }
        return Ok(());
    }
    let exe = std::env::current_exe().map_err(|e| Fail(format!("ce programme : {e}"), 1))?;
    let command = setup::hook_command(&exe);
    let file = setup::settings_file();
    let mut settings = setup::load(&file).map_err(|e| Fail(e, 1))?;
    if !remove && setup::installed(&settings, &command) {
        out(&format!("crochet déjà en place : {}", file.display()));
    } else if setup::edit(&mut settings, if remove { None } else { Some(&command) }).map_err(|e| Fail(e, 1))? {
        if let Some(dir) = file.parent() {
            std::fs::create_dir_all(dir).map_err(|e| Fail(format!("{} : {e}", dir.display()), 1))?;
        }
        let text = serde_json::to_string_pretty(&settings).unwrap_or_default() + "\n";
        cortex_core::fsutil::write_atomic(&file, text.as_bytes()).map_err(|e| Fail(format!("{} : {e}", file.display()), 1))?;
        out(&format!("{} : {}", if remove { "crochet retiré" } else { "crochet ajouté (le briefing au début de chaque séance)" }, file.display()));
    } else {
        out("aucun crochet de Cortex à retirer");
    }
    // le serveur MCP : sous Korin, /bin/claude le passe déjà (--mcp-config=/etc/cortex/mcp.json)
    if cfg!(target_os = "korin") {
        return Ok(());
    }
    let mut c = std::process::Command::new("claude");
    if remove {
        c.args(["mcp", "remove", "--scope", "user", "cortex"]);
    } else {
        c.args(["mcp", "add", "--scope", "user", "cortex", "--"]).arg(&exe).args(["mcp", "--agent", "claude-code"]);
    }
    match c.output() {
        Ok(o) if o.status.success() => out(if remove { "serveur MCP retiré (claude mcp remove)" } else { "serveur MCP ajouté (claude mcp add --scope user cortex)" }),
        Ok(o) => {
            let err = String::from_utf8_lossy(&o.stderr);
            let msg = format!("{}{}", String::from_utf8_lossy(&o.stdout).trim(), err.trim());
            if !remove && msg.contains("already exists") {
                out("serveur MCP déjà déclaré");
            } else {
                eprintln!("cortex : claude mcp : {msg}");
            }
        }
        Err(_) => out(&format!(
            "claude introuvable dans le PATH : pour le serveur MCP, lancer  claude mcp add --scope user cortex -- \"{}\" mcp --agent claude-code",
            exe.display()
        )),
    }
    Ok(())
}
