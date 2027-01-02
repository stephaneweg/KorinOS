//! Le passage entre les agents d'un projet et le coordinateur (`cortex run`) : un dossier par tour. `cortex mcp
//! --pipe <dossier>`, lancé par l'agent, n'ouvre ni la mémoire ni le projet : il dépose chaque appel dans un fichier et
//! attend la réponse. Le coordinateur fait tout, avec les droits du rôle qui a la parole : ce qu'un agent peut écrire
//! dans ce dossier ne lui donne rien de plus que ses outils. Des fichiers et pas une prise : ça marche pareil sous
//! Korin et Windows, et à travers la barrière du système (wall.rs).

use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use serde_json::{json, Value};

use crate::mcp::{CallError, Tools};

/// Les outils et leurs consignes, écrits par le coordinateur avant de lancer l'agent.
const OFFER: &str = "tools.json";
const WAIT: Duration = Duration::from_secs(120);
/// Un appel plus gros que ça n'est pas lu (un livrable fait au plus 1 Mo).
const MAX: u64 = 4 << 20;

fn put(path: &Path, v: &Value) -> std::io::Result<()> {
    // (écrit à côté puis renommé : l'autre ne lit jamais la moitié d'un fichier)
    let tmp = path.with_extension("tmp");
    std::fs::write(&tmp, v.to_string())?;
    std::fs::rename(&tmp, path)
}

/// Le côté de l'agent.
pub struct Client {
    dir: PathBuf,
    offer: Value,
    next: u64,
}

impl Client {
    pub fn open(dir: &Path) -> Result<Client, String> {
        let p = dir.join(OFFER);
        let text = std::fs::read_to_string(&p).map_err(|e| format!("{} : {e}", p.display()))?;
        let offer = serde_json::from_str(&text).map_err(|e| format!("{} : {e}", p.display()))?;
        Ok(Client { dir: dir.to_path_buf(), offer, next: 0 })
    }
}

impl Tools for Client {
    fn instructions(&self) -> String {
        self.offer["instructions"].as_str().unwrap_or("").to_string()
    }

    fn list(&self) -> Vec<Value> {
        self.offer["tools"].as_array().cloned().unwrap_or_default()
    }

    fn call(&mut self, name: &str, args: &Value) -> Result<String, CallError> {
        self.next += 1;
        let id = format!("{}-{}", std::process::id(), self.next);
        let (req, res) = (self.dir.join(format!("{id}.req")), self.dir.join(format!("{id}.res")));
        put(&req, &json!({"name": name, "args": args})).map_err(|e| CallError::Tool(format!("coordinateur injoignable : {e}")))?;
        let start = Instant::now();
        loop {
            if let Ok(t) = std::fs::read_to_string(&res) {
                let _ = std::fs::remove_file(&res);
                let v: Value = serde_json::from_str(&t).unwrap_or(Value::Null);
                return match (v["ok"].as_str(), v["error"].as_str()) {
                    (Some(t), _) => Ok(t.to_string()),
                    (_, e) => Err(CallError::Tool(e.unwrap_or("réponse illisible").to_string())),
                };
            }
            if start.elapsed() > WAIT {
                return Err(CallError::Tool("le coordinateur ne répond pas (le projet est peut-être arrêté)".into()));
            }
            std::thread::sleep(Duration::from_millis(30));
        }
    }
}

/// Le côté du coordinateur : le dossier d'un tour.
pub struct Desk {
    pub dir: PathBuf,
}

impl Desk {
    pub fn open(dir: &Path, instructions: &str, tools: &[Value]) -> Result<Desk, String> {
        let _ = std::fs::remove_dir_all(dir);
        std::fs::create_dir_all(dir).map_err(|e| format!("{} : {e}", dir.display()))?;
        put(&dir.join(OFFER), &json!({"instructions": instructions, "tools": tools})).map_err(|e| format!("{} : {e}", dir.display()))?;
        Ok(Desk { dir: dir.to_path_buf() })
    }

    /// Les appels arrivés : (à rendre à [`Desk::reply`], l'outil, ses arguments).
    pub fn take(&self) -> Vec<(String, String, Value)> {
        let Ok(list) = std::fs::read_dir(&self.dir) else { return Vec::new() };
        let mut names: Vec<String> = list.flatten().filter_map(|e| e.file_name().into_string().ok()).filter(|n| n.ends_with(".req")).collect();
        names.sort();
        let mut out = Vec::new();
        for n in names {
            let p = self.dir.join(&n);
            let id = n.trim_end_matches(".req").to_string();
            let small = std::fs::symlink_metadata(&p).is_ok_and(|m| m.is_file() && m.len() <= MAX);
            let text = if small { std::fs::read_to_string(&p).unwrap_or_default() } else { String::new() };
            let _ = std::fs::remove_file(&p);
            match serde_json::from_str::<Value>(&text) {
                Ok(v) => out.push((id, v["name"].as_str().unwrap_or("").to_string(), v["args"].clone())),
                Err(_) => self.reply(&id, Err("appel illisible ou trop gros".into())),
            }
        }
        out
    }

    pub fn reply(&self, id: &str, r: Result<String, String>) {
        let v = match r {
            Ok(t) => json!({"ok": t}),
            Err(e) => json!({"error": e}),
        };
        let _ = put(&self.dir.join(format!("{id}.res")), &v);
    }
}

impl Drop for Desk {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.dir);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_call_and_its_answer() {
        let d = std::env::temp_dir().join(format!("cortex-pipe-{}", std::process::id()));
        let desk = Desk::open(&d, "consignes", &[json!({"name": "team_post"})]).unwrap();
        let mut c = Client::open(&d).unwrap();
        assert_eq!((c.instructions().as_str(), c.list().len()), ("consignes", 1));
        let t = std::thread::spawn(move || {
            let a = c.call("team_post", &json!({"text": "bonjour"}));
            let b = c.call("x", &Value::Null);
            (a.ok(), matches!(b, Err(CallError::Tool(m)) if m == "non"))
        });
        let mut seen = 0;
        while seen < 2 {
            for (id, name, args) in desk.take() {
                seen += 1;
                desk.reply(&id, if name == "team_post" { Ok(format!("reçu : {}", args["text"].as_str().unwrap())) } else { Err("non".into()) });
            }
            std::thread::sleep(Duration::from_millis(5));
        }
        assert_eq!(t.join().unwrap(), (Some("reçu : bonjour".to_string()), true));
        std::fs::write(d.join("z.req"), "{pas du json").unwrap();
        assert!(desk.take().is_empty());
        drop(desk);
        assert!(!d.exists());
    }
}
