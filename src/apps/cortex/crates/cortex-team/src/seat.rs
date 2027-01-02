//! Un rôle mis au travail hors d'un projet confié (docs/etude/CORTEX-EQUIPE.md §2, étapes 2 à 4) : une séance lancée à la
//! main, ou une tâche planifiée (job.rs). Ce que le rôle donne à l'agent : ses consignes, ses droits, ses outils ; et le
//! worktree de la tâche, quand elle change un dépôt.

use std::path::{Path, PathBuf};

use cortex_agents::envelope::{proven, Envelope, Level};
use cortex_agents::prep::{self, MEMORY_TOOLS, TASK_TOOLS, TEAM_SERVER};
use cortex_agents::McpServer;
use cortex_core::team::{Role, Task, Tools};
use cortex_core::Memory;

use crate::store::Store;
use crate::tree::{self, Tree};
use crate::{office, prompts};

/// De quoi compléter un `prep::Plan`.
#[derive(Clone, Debug)]
pub struct Seat {
    /// mis devant le briefing
    pub rules: String,
    pub envelope: Envelope,
    pub mcp_args: Vec<String>,
    pub servers: Vec<McpServer>,
    pub memory_tools: bool,
    /// il lit le quotidien : pas de briefing, rien d'autre que ses consignes
    pub closed: bool,
}

/// Les droits d'un rôle. `own_tree` : le dossier est une branche à lui. `unattended` : personne ne répond.
pub fn seat(mem: &Memory, role: &Role, task: Option<&Task>, cortex: &str, own_tree: bool, unattended: bool) -> Result<Seat, String> {
    let a = prep::agent(&role.engine).ok_or_else(|| format!("rôle {} : moteur inconnu « {} »", role.title, role.engine))?;
    let closed = !role.office.is_empty();
    if (closed || unattended) && !proven(a.engine) {
        return Err(format!("rôle {} : on ne sait pas limiter {} à coup sûr ; prenez Claude Code", role.title, a.label));
    }
    let level = match role.tools {
        Tools::None => Level::None,
        Tools::Read => Level::Read,
        Tools::Edit => Level::Edit,
        Tools::Build => Level::Build,
    };
    let commands = mem.spaces().into_iter().find(|s| s.id == role.space).map(|s| s.commands).unwrap_or_default();
    let mut rules = prompts::role(role);
    if let Some(t) = task {
        rules.push_str(&format!("\n# Ta tâche\n\nTu travailles à la tâche {} « {} ». Suis-la avec task_update : ce que tu as fait, puis review.\n", t.id, t.title));
    }
    if own_tree {
        rules.push_str("\nCe dossier est une branche à part, faite pour cette tâche : change-le librement. Les commits sont faits par Cortex ; pas de push.\n");
    }
    let mut env = Envelope { level, web: role.web, commands: [commands, role.commands.clone()].concat(), own_tree, unattended, closed, ..Default::default() };
    if closed {
        let names = office::tool_names(&role.office);
        env.mcp = names.iter().map(|t| (office::SERVER.to_string(), t.to_string())).collect();
        let server = McpServer { name: office::SERVER.into(), command: cortex.into(), args: vec!["office".into(), "--role".into(), role.id.clone()], env: vec![] };
        return Ok(Seat { rules, envelope: env, mcp_args: vec![], servers: vec![server], memory_tools: false, closed });
    }
    env.mcp = MEMORY_TOOLS.iter().chain(&TASK_TOOLS).map(|t| (TEAM_SERVER.to_string(), t.to_string())).collect();
    let mut mcp_args = vec!["--role".to_string(), role.id.clone()];
    if let Some(t) = task {
        mcp_args.extend(["--task".into(), t.id.clone()]);
    }
    Ok(Seat { rules, envelope: env, mcp_args, servers: vec![], memory_tools: true, closed })
}

fn record(store: &Store, id: &str) -> PathBuf {
    store.data.join("trees").join(format!("{id}.json"))
}

/// Le worktree d'une tâche, s'il en a un ici (et son dépôt).
pub fn tree_of(store: &Store, id: &str) -> Option<(PathBuf, Tree)> {
    let t = std::fs::read_to_string(record(store, id)).ok()?;
    let (repo, tree): (PathBuf, Tree) = serde_json::from_str(&t).ok()?;
    tree.path.is_dir().then_some((repo, tree))
}

/// Ouvre le worktree d'une tâche : celui qu'elle a, ou un neuf depuis la branche courante du dépôt.
pub fn open_tree(mem: &mut Memory, store: &Store, task: &Task, dir: &Path) -> Result<Tree, String> {
    if let Some((_, t)) = tree_of(store, &task.id) {
        return Ok(t);
    }
    let repo = tree::repo_of(dir)?;
    let (_, sha) = tree::head(&repo)?;
    let branch = if task.branch.is_empty() { format!("cortex/{}", cortex_core::note::slug(&format!("{} {}", task.id, task.title))) } else { task.branch.clone() };
    let t = tree::create(&repo, &store.desk().join("trees").join("tasks").join(&task.id), &branch, &sha)?;
    let p = record(store, &task.id);
    if let Some(d) = p.parent() {
        std::fs::create_dir_all(d).map_err(|e| format!("{} : {e}", d.display()))?;
    }
    cortex_core::fsutil::write_atomic(&p, serde_json::to_string(&(&repo, &t)).map_err(|e| e.to_string())?.as_bytes()).map_err(|e| e.to_string())?;
    mem.edit_task(&task.id, |x| {
        x.branch = branch;
        x.repo = repo.to_string_lossy().into_owned();
    })
    .map_err(|e| e.to_string())?;
    Ok(t)
}

/// La tâche est acceptée : sa branche va dans la branche courante du dépôt, et le worktree est rangé. Rend la branche.
pub fn merge_tree(store: &Store, task: &Task) -> Result<String, String> {
    let (repo, t) = tree_of(store, &task.id).ok_or("cette tâche n'a pas de branche de travail sur cette machine")?;
    t.commit(&format!("{} ({})", task.title, task.id))?;
    let on = tree::merge_home(&repo, &t.branch, &format!("{} ({})", task.title, task.id))?;
    t.remove(&repo)?;
    let _ = std::fs::remove_file(record(store, &task.id));
    Ok(on)
}
