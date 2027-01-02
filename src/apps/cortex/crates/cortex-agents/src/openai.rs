//! L'agent intégré : un modèle derrière un point d'accès compatible OpenAI (`/chat/completions`, en flux SSE), sans
//! programme à lancer (étape 9 : sous Windows, ni Python ni Vibe). Cortex tient la conversation et fait lui-même ce
//! que le modèle demande : lire, lister, chercher (sans demander), écrire, modifier, lancer une commande (avec
//! l'accord de l'utilisateur), et les outils de la mémoire par `cortex mcp` (sans demander, comme pour Claude Code).
//!
//! La séance est un fil : les messages de l'utilisateur et les réponses aux accords lui arrivent par un canal ; ce
//! qu'il fait part en [`Event`], comme pour les deux autres moteurs. La conversation est gardée après chaque tour
//! (`Spec::history`) : c'est ce qui permet de reprendre la séance.
//!
//! Le point d'accès : `Spec::program` (son adresse, `…/v1`), la clé dans `Spec::env` (`CORTEX_OPENAI_KEY`, jamais
//! donnée aux commandes que l'agent lance), le modèle dans `Spec::model`.

use std::collections::{HashSet, VecDeque};
use std::io::{BufRead, BufReader, Read};
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::{channel, Receiver, Sender};
use std::sync::Arc;
use std::time::{Duration, Instant};

use serde_json::{json, Value};

use crate::envelope::{Builtin, Level};
use crate::mcp;
use crate::proc::Sink;
use crate::{Attachment, Diff, Event, PermKind, PermOption, Permission, Spec, ToolCall, ToolStatus, Usage};

use crate::spec::OPENAI_KEY as KEY_VAR;
/// les allers-retours d'un tour au plus (un modèle qui tourne en rond s'arrête là)
const MAX_STEPS: usize = 60;
const MAX_OUT: usize = 30_000;

enum Cmd {
    Send(String, Vec<Attachment>),
    Answer { request: String, option: String, message: Option<String> },
    /// (réveille le fil qui attend un accord : Arrêter)
    Wake,
    Stop,
}

pub(crate) struct OpenAi {
    tx: Sender<Cmd>,
    cancel: Arc<AtomicBool>,
    alive: Arc<AtomicBool>,
}

impl OpenAi {
    pub fn spawn(spec: &Spec, sink: Sink) -> Result<OpenAi, String> {
        let url = spec.program.trim().trim_end_matches('/').to_string();
        if !url.starts_with("http://") && !url.starts_with("https://") {
            return Err(format!("point d'accès : « {url} » n'est pas une adresse http(s)"));
        }
        let model = spec.model.clone().filter(|m| !m.trim().is_empty()).ok_or("point d'accès : aucun modèle choisi")?;
        let key = spec.env.iter().find(|(k, _)| k == KEY_VAR).map(|(_, v)| v.clone()).unwrap_or_default();
        let (tx, rx) = channel();
        let cancel = Arc::new(AtomicBool::new(false));
        let alive = Arc::new(AtomicBool::new(true));
        let w = Worker {
            sink,
            url,
            key,
            model,
            cwd: spec.cwd.clone(),
            servers: spec.mcp.clone(),
            mcp: Vec::new(),
            messages: Vec::new(),
            history: spec.history.clone(),
            session: spec.resume.clone().or_else(|| spec.session_id.clone()).unwrap_or_default(),
            resume: spec.resume.is_some(),
            envelope: spec.envelope.clone(),
            brief: spec.system_prompt_file.as_ref().and_then(|f| std::fs::read_to_string(f).ok()),
            always: HashSet::new(),
            cancel: cancel.clone(),
            queue: VecDeque::new(),
            http: ureq::Agent::new_with_config(
                ureq::Agent::config_builder()
                    .http_status_as_error(false)
                    .timeout_connect(Some(Duration::from_secs(20)))
                    .tls_config(ureq::tls::TlsConfig::builder().provider(ureq::tls::TlsProvider::NativeTls).root_certs(ureq::tls::RootCerts::PlatformVerifier).build())
                    .build(),
            ),
        };
        let a = alive.clone();
        std::thread::Builder::new()
            .name("cortex-openai".into())
            .spawn(move || {
                let sink = w.sink.clone();
                w.run(rx);
                a.store(false, Ordering::SeqCst);
                sink.send(Event::Exited { code: Some(0), tail: String::new() });
            })
            .map_err(|e| e.to_string())?;
        Ok(OpenAi { tx, cancel, alive })
    }

    pub fn send(&self, text: &str, attachments: &[Attachment]) -> Result<(), String> {
        self.tx.send(Cmd::Send(text.to_string(), attachments.to_vec())).map_err(|_| "l'agent s'est arrêté".to_string())
    }

    pub fn answer(&self, request: &str, option: &str, message: Option<&str>) -> Result<(), String> {
        let c = Cmd::Answer { request: request.into(), option: option.into(), message: message.map(str::to_string) };
        self.tx.send(c).map_err(|_| "l'agent s'est arrêté".to_string())
    }

    pub fn interrupt(&self) -> Result<(), String> {
        self.cancel.store(true, Ordering::SeqCst);
        let _ = self.tx.send(Cmd::Wake);
        Ok(())
    }

    pub fn stop(&self) {
        self.cancel.store(true, Ordering::SeqCst);
        let _ = self.tx.send(Cmd::Stop);
    }

    pub fn running(&self) -> bool {
        self.alive.load(Ordering::SeqCst)
    }
}

struct Worker {
    sink: Sink,
    url: String,
    key: String,
    model: String,
    cwd: PathBuf,
    servers: Vec<crate::McpServer>,
    mcp: Vec<mcp::Client>,
    messages: Vec<Value>,
    history: Option<PathBuf>,
    session: String,
    resume: bool,
    brief: Option<String>,
    envelope: Option<crate::Envelope>,
    /// les outils accordés pour toute la séance (« Oui, et ne plus demander »)
    always: HashSet<String>,
    cancel: Arc<AtomicBool>,
    /// les messages arrivés pendant un tour
    queue: VecDeque<(String, Vec<Attachment>)>,
    http: ureq::Agent,
}

/// Comment finit ce qui attend l'utilisateur.
enum Halt {
    Stop,
}

/// Un appel d'outil en cours de réception.
#[derive(Default)]
struct Call {
    id: String,
    name: String,
    args: String,
}

impl Worker {
    fn run(mut self, rx: Receiver<Cmd>) {
        let mut status = Vec::new();
        for s in self.servers.clone() {
            match mcp::Client::start(&s, &self.cwd) {
                Ok(c) => {
                    status.push((s.name.clone(), "connected".to_string()));
                    self.mcp.push(c);
                }
                Err(e) => {
                    status.push((s.name.clone(), "failed".to_string()));
                    self.sink.send(Event::Error(format!("serveur MCP {} : {e}", s.name)));
                }
            }
        }
        self.messages = self.load();
        let agent = format!("Cortex · {}", crate::vibe::recipient(&self.url));
        self.sink.send(Event::Ready { session: self.session.clone(), agent, model: Some(self.model.clone()), mcp: status });
        loop {
            let next = match self.queue.pop_front() {
                Some(m) => Some(m),
                None => match rx.recv() {
                    Ok(Cmd::Send(t, a)) => Some((t, a)),
                    Ok(Cmd::Stop) | Err(_) => return,
                    Ok(_) => None,
                },
            };
            let Some((text, att)) = next else { continue };
            self.cancel.store(false, Ordering::SeqCst);
            let mut content = text;
            for a in &att {
                content.push_str("\n\n");
                content.push_str(&a.as_text());
            }
            self.messages.push(json!({"role": "user", "content": content}));
            let r = self.turn(&rx);
            self.save();
            match r {
                Ok((stop, usage)) => self.sink.send(Event::TurnEnd { stop, usage }),
                Err(Halt::Stop) => return,
            }
        }
    }

    /// La conversation d'avant (une reprise), sinon les consignes.
    fn load(&self) -> Vec<Value> {
        if self.resume {
            if let Some(v) = self.history.as_ref().and_then(|h| std::fs::read_to_string(h).ok()).and_then(|t| serde_json::from_str::<Vec<Value>>(&t).ok()) {
                return v;
            }
            self.sink.send(Event::Error("la conversation d'avant n'a pas été gardée : la séance reprend sans elle".into()));
        }
        vec![json!({"role": "system", "content": self.system()})]
    }

    fn save(&self) {
        if let Some(h) = &self.history {
            let _ = std::fs::write(h, serde_json::to_string(&self.messages).unwrap_or_default());
        }
    }

    fn system(&self) -> String {
        let shell = if cfg!(windows) { "cmd.exe (Windows)" } else { "sh" };
        let mut s = format!(
            "Tu es un agent de code, dans Cortex (le second cerveau de l'utilisateur). Dossier de travail : {}. Système : {}. \
Tes outils : read_file, list_dir, search_files (sans demander) ; write_file, edit_file, run_command (l'utilisateur \
accorde chaque fois, ou pour la séance) ; run_command passe par {shell}. Les chemins relatifs partent du dossier de \
travail. Lis avant de modifier ; edit_file remplace un passage qui n'apparaît qu'une fois. Les outils cortex_memory_* \
sont la mémoire de l'utilisateur : cherche-y avant de lui demander, propose ce qui est durable (cortex_memory_propose). \
Réponds dans la langue de l'utilisateur, brièvement.",
            self.cwd.display(),
            std::env::consts::OS
        );
        if let Some(b) = &self.brief {
            s.push_str("\n\n");
            s.push_str(b);
        }
        s
    }

    fn tools(&self) -> Vec<Value> {
        let f = |name: &str, desc: &str, params: Value| json!({"type": "function", "function": {"name": name, "description": desc, "parameters": params}});
        let mut t = vec![
            f("read_file", "Lit un fichier texte (numéros de ligne). offset : la première ligne (1) ; limit : le nombre de lignes (2000).",
                json!({"type": "object", "properties": {"path": {"type": "string"}, "offset": {"type": "integer"}, "limit": {"type": "integer"}}, "required": ["path"]})),
            f("list_dir", "Les fichiers et dossiers d'un dossier (un dossier finit par /).",
                json!({"type": "object", "properties": {"path": {"type": "string"}}})),
            f("search_files", "Cherche un texte (sans tenir compte de la casse) dans les fichiers d'un dossier, sous-dossiers compris : chemin:ligne: texte.",
                json!({"type": "object", "properties": {"pattern": {"type": "string"}, "path": {"type": "string"}}, "required": ["pattern"]})),
            f("write_file", "Écrit un fichier entier (le crée, ou le remplace).",
                json!({"type": "object", "properties": {"path": {"type": "string"}, "content": {"type": "string"}}, "required": ["path", "content"]})),
            f("edit_file", "Remplace dans un fichier un passage qui n'y apparaît qu'une fois.",
                json!({"type": "object", "properties": {"path": {"type": "string"}, "old_text": {"type": "string"}, "new_text": {"type": "string"}}, "required": ["path", "old_text", "new_text"]})),
            f("run_command", "Lance une commande dans le dossier de travail : sa sortie et son code. timeout_seconds : 120 par défaut.",
                json!({"type": "object", "properties": {"command": {"type": "string"}, "timeout_seconds": {"type": "integer"}}, "required": ["command"]})),
        ];
        if let Some(e) = &self.envelope {
            // (un outil que le rôle n'a pas n'est pas offert)
            let has = |n: &str| match n {
                "write_file" | "edit_file" => e.level >= Level::Edit,
                "run_command" => e.level == Level::Build,
                _ => e.level >= Level::Read,
            };
            t.retain(|x| x["function"]["name"].as_str().is_some_and(has));
        }
        for c in &self.mcp {
            for tool in &c.tools {
                let Some(name) = tool["name"].as_str() else { continue };
                let params = if tool["inputSchema"].is_object() { tool["inputSchema"].clone() } else { json!({"type": "object", "properties": {}}) };
                t.push(f(&format!("{}_{name}", c.name), tool["description"].as_str().unwrap_or(""), params));
            }
        }
        t
    }

    /// Un tour : des réponses du modèle et ses outils, jusqu'à une réponse sans outil.
    fn turn(&mut self, rx: &Receiver<Cmd>) -> Result<(String, Option<Usage>), Halt> {
        let tools = self.tools();
        let mut usage = Usage::default();
        let steps = self.envelope.as_ref().and_then(|e| e.max_turns).map_or(MAX_STEPS, |n| n as usize);
        for _ in 0..steps {
            if self.cancel.load(Ordering::SeqCst) {
                return Ok(("cancelled".into(), Some(usage)));
            }
            let (text, calls, u) = match self.complete(&tools) {
                Ok(r) => r,
                Err(e) => {
                    self.sink.send(Event::Error(e));
                    // (un message resté sans réponse ne reste pas dans la conversation : l'utilisateur le redira)
                    if self.messages.last().is_some_and(|m| m["role"] == "user") {
                        self.messages.pop();
                    }
                    return Ok(("error".into(), Some(usage)));
                }
            };
            if let Some(u) = u {
                usage.input += u.input;
                usage.output += u.output;
            }
            let mut msg = json!({"role": "assistant", "content": text});
            if !calls.is_empty() {
                msg["tool_calls"] = calls.iter().map(|c| json!({"id": c.id, "type": "function", "function": {"name": c.name, "arguments": c.args}})).collect();
            }
            self.messages.push(msg);
            if calls.is_empty() {
                let stop = if self.cancel.load(Ordering::SeqCst) { "cancelled" } else { "end_turn" };
                return Ok((stop.into(), Some(usage)));
            }
            for c in calls {
                let out = if self.cancel.load(Ordering::SeqCst) { "Arrêté par l'utilisateur.".to_string() } else { self.call(&c, rx)? };
                self.messages.push(json!({"role": "tool", "tool_call_id": c.id, "content": out}));
            }
        }
        self.sink.send(Event::Error(format!("le modèle a fait {steps} allers-retours sans finir : arrêté")));
        Ok(("max_turns".into(), Some(usage)))
    }

    /// Une réponse du modèle, en flux : son texte (déjà envoyé morceau par morceau), ses appels d'outils, l'usage.
    fn complete(&mut self, tools: &[Value]) -> Result<(String, Vec<Call>, Option<Usage>), String> {
        let body = json!({"model": self.model, "messages": self.messages, "tools": tools, "stream": true, "stream_options": {"include_usage": true}});
        let mut req = self.http.post(&format!("{}/chat/completions", self.url)).header("Content-Type", "application/json");
        if !self.key.is_empty() {
            req = req.header("Authorization", &format!("Bearer {}", self.key));
        }
        let mut resp = req.send(body.to_string()).map_err(|e| format!("{} : {e}", self.url))?;
        let status = resp.status().as_u16();
        let json_body = resp.headers().get("content-type").and_then(|v| v.to_str().ok()).is_some_and(|c| c.contains("application/json"));
        let mut reader = BufReader::new(resp.body_mut().as_reader());
        if status != 200 {
            let mut t = String::new();
            let _ = reader.take(4000).read_to_string(&mut t);
            let msg = serde_json::from_str::<Value>(&t).ok().and_then(|v| v["error"]["message"].as_str().or(v["message"].as_str()).map(str::to_string)).unwrap_or(t);
            return Err(format!("le point d'accès répond {status} : {}", msg.trim()));
        }
        let mut text = String::new();
        let mut calls: Vec<Call> = Vec::new();
        let mut usage = None;
        if json_body {
            // (un serveur qui ne sait pas le flux : la réponse entière)
            let mut t = String::new();
            reader.read_to_string(&mut t).map_err(|e| e.to_string())?;
            let v: Value = serde_json::from_str(&t).map_err(|e| format!("réponse illisible : {e}"))?;
            let m = &v["choices"][0]["message"];
            if let Some(c) = m["content"].as_str() {
                text.push_str(c);
                self.sink.send(Event::Text(c.to_string()));
            }
            for tc in m["tool_calls"].as_array().into_iter().flatten() {
                calls.push(Call {
                    id: tc["id"].as_str().unwrap_or("").to_string(),
                    name: tc["function"]["name"].as_str().unwrap_or("").to_string(),
                    args: tc["function"]["arguments"].as_str().unwrap_or("{}").to_string(),
                });
            }
            usage = usage_of(&v["usage"]);
        } else {
            let mut line = String::new();
            loop {
                if self.cancel.load(Ordering::SeqCst) {
                    break;
                }
                line.clear();
                if reader.read_line(&mut line).map_err(|e| format!("le flux s'est coupé : {e}"))? == 0 {
                    break;
                }
                let Some(data) = line.trim().strip_prefix("data:") else { continue };
                let data = data.trim();
                if data == "[DONE]" {
                    break;
                }
                let Ok(v) = serde_json::from_str::<Value>(data) else { continue };
                if let Some(e) = v.get("error") {
                    return Err(e["message"].as_str().map(str::to_string).unwrap_or_else(|| e.to_string()));
                }
                if let Some(u) = usage_of(&v["usage"]) {
                    usage = Some(u);
                }
                let d = &v["choices"][0]["delta"];
                if let Some(t) = d["content"].as_str().filter(|t| !t.is_empty()) {
                    text.push_str(t);
                    self.sink.send(Event::Text(t.to_string()));
                }
                if let Some(t) = d["reasoning_content"].as_str().or(d["reasoning"].as_str()).filter(|t| !t.is_empty()) {
                    self.sink.send(Event::Thinking(t.to_string()));
                }
                for (n, tc) in d["tool_calls"].as_array().into_iter().flatten().enumerate() {
                    let i = tc["index"].as_u64().map_or(n, |i| i as usize);
                    while calls.len() <= i {
                        calls.push(Call::default());
                    }
                    let c = &mut calls[i];
                    if let Some(id) = tc["id"].as_str() {
                        c.id = id.to_string();
                    }
                    if let Some(s) = tc["function"]["name"].as_str() {
                        c.name.push_str(s);
                    }
                    if let Some(s) = tc["function"]["arguments"].as_str() {
                        c.args.push_str(s);
                    }
                }
            }
        }
        calls.retain(|c| !c.name.is_empty());
        for (i, c) in calls.iter_mut().enumerate() {
            if c.id.is_empty() {
                c.id = format!("call-{}-{i}", self.messages.len());
            }
        }
        Ok((text, calls, usage))
    }

    /// Un appel d'outil : l'accord s'il en faut un, puis l'outil ; ce qui revient au modèle.
    fn call(&mut self, c: &Call, rx: &Receiver<Cmd>) -> Result<String, Halt> {
        let input: Value = serde_json::from_str(if c.args.trim().is_empty() { "{}" } else { &c.args }).unwrap_or_else(|_| json!({"_illisible": c.args}));
        let mut tool = ToolCall {
            id: c.id.clone(),
            name: c.name.clone(),
            title: title(&c.name, &input),
            kind: kind(&c.name).into(),
            status: ToolStatus::Pending,
            input: input.clone(),
            ..Default::default()
        };
        if input.get("_illisible").is_some() {
            tool.status = ToolStatus::Failed;
            tool.output = "arguments illisibles (pas du JSON)".into();
            self.sink.send(Event::Tool(tool.clone()));
            return Ok(tool.output);
        }
        let writes = matches!(c.name.as_str(), "write_file" | "edit_file" | "run_command");
        let ours = writes || matches!(c.name.as_str(), "read_file" | "list_dir" | "search_files");
        let rule = match &self.envelope {
            Some(e) if ours => {
                let path = input.get("path").map(|_| self.path(&input));
                e.builtin(&c.name, &self.cwd, path.as_deref(), input["command"].as_str().unwrap_or(""))
            }
            _ if writes => Builtin::Ask,
            _ => Builtin::Yes,
        };
        if rule == Builtin::No {
            tool.status = ToolStatus::Failed;
            tool.output = "Hors de ce qui t'est permis : fais autrement, ou dis dans ton compte rendu ce qui te manque.".into();
            self.sink.send(Event::Tool(tool.clone()));
            return Ok(tool.output);
        }
        let asks = rule == Builtin::Ask;
        if writes {
            tool.diff = self.diff(&c.name, &input);
        }
        self.sink.send(Event::Tool(tool.clone()));
        if asks && !self.always.contains(&c.name) {
            let what = match c.name.as_str() {
                "run_command" => "les commandes",
                _ => "les écritures de fichiers",
            };
            let options = vec![
                PermOption { id: "allow_once".into(), label: "Oui".into(), kind: PermKind::AllowOnce },
                PermOption { id: "allow_always".into(), label: format!("Oui, et ne plus demander pour {what}"), kind: PermKind::AllowAlways },
                PermOption { id: "reject_once".into(), label: "Non".into(), kind: PermKind::RejectOnce },
            ];
            self.sink.send(Event::Permission(Permission { request: c.id.clone(), tool: tool.clone(), options }));
            let (option, message) = self.wait_answer(&c.id, rx)?;
            match option.as_str() {
                "allow_always" => {
                    // (écrire et modifier vont ensemble)
                    if c.name == "run_command" {
                        self.always.insert(c.name.clone());
                    } else {
                        self.always.extend(["write_file".to_string(), "edit_file".to_string()]);
                    }
                }
                "allow_once" => {}
                _ => {
                    tool.status = ToolStatus::Failed;
                    tool.output = match message.filter(|m| !m.trim().is_empty()) {
                        Some(m) => format!("Refusé par l'utilisateur : {m}"),
                        None => "Refusé par l'utilisateur.".into(),
                    };
                    self.sink.send(Event::Tool(tool.clone()));
                    return Ok(tool.output);
                }
            }
        }
        tool.status = ToolStatus::Running;
        self.sink.send(Event::Tool(tool.clone()));
        let (out, failed) = self.run_tool(&c.name, &input);
        tool.status = if failed { ToolStatus::Failed } else { ToolStatus::Done };
        tool.output = clip(&out, MAX_OUT);
        self.sink.send(Event::Tool(tool.clone()));
        Ok(tool.output)
    }

    fn wait_answer(&mut self, id: &str, rx: &Receiver<Cmd>) -> Result<(String, Option<String>), Halt> {
        loop {
            if self.cancel.load(Ordering::SeqCst) {
                return Ok(("reject_once".into(), Some("la séance a été arrêtée".into())));
            }
            match rx.recv() {
                Ok(Cmd::Answer { request, option, message }) if request == id => return Ok((option, message)),
                Ok(Cmd::Send(t, a)) => self.queue.push_back((t, a)),
                Ok(Cmd::Stop) | Err(_) => return Err(Halt::Stop),
                Ok(_) => {}
            }
        }
    }

    fn path(&self, input: &Value) -> PathBuf {
        let p = input["path"].as_str().unwrap_or(".");
        let p = Path::new(p);
        if p.is_absolute() { p.to_path_buf() } else { self.cwd.join(p) }
    }

    /// Le changement qu'un outil d'écriture ferait (montré dans la demande d'accord).
    fn diff(&self, name: &str, input: &Value) -> Option<Diff> {
        let s = |k: &str| input[k].as_str().unwrap_or("").to_string();
        let path = self.path(input).to_string_lossy().into_owned();
        match name {
            "write_file" => Some(Diff { old: std::fs::read_to_string(&path).unwrap_or_default(), new: s("content"), path }),
            "edit_file" => Some(Diff { path, old: s("old_text"), new: s("new_text") }),
            _ => None,
        }
    }

    fn run_tool(&mut self, name: &str, input: &Value) -> (String, bool) {
        let s = |k: &str| input[k].as_str().unwrap_or("").to_string();
        let path = self.path(input);
        match name {
            "read_file" => read_file(&path, input["offset"].as_u64().unwrap_or(1) as usize, input["limit"].as_u64().unwrap_or(2000) as usize),
            "list_dir" => list_dir(&path),
            "search_files" => search_files(&path, &s("pattern")),
            "write_file" => {
                if let Some(d) = path.parent() {
                    let _ = std::fs::create_dir_all(d);
                }
                match std::fs::write(&path, s("content")) {
                    Ok(()) => (format!("écrit : {}", path.display()), false),
                    Err(e) => (format!("{} : {e}", path.display()), true),
                }
            }
            "edit_file" => edit_file(&path, &s("old_text"), &s("new_text")),
            "run_command" => run_command(&self.cwd, &s("command"), input["timeout_seconds"].as_u64().unwrap_or(120), &self.cancel),
            _ => {
                for c in &mut self.mcp {
                    if let Some(tool) = name.strip_prefix(&format!("{}_", c.name)) {
                        return c.tool(tool, input.clone());
                    }
                }
                (format!("outil inconnu : {name}"), true)
            }
        }
    }
}

fn usage_of(u: &Value) -> Option<Usage> {
    u.is_object().then(|| Usage { input: u["prompt_tokens"].as_u64().unwrap_or(0), output: u["completion_tokens"].as_u64().unwrap_or(0), cost_usd: None })
}

fn clip(s: &str, max: usize) -> String {
    if s.len() <= max {
        return s.to_string();
    }
    let mut end = max;
    while !s.is_char_boundary(end) {
        end -= 1;
    }
    format!("{}\n… ({} octets de plus)", &s[..end], s.len() - end)
}

/// Un titre lisible pour un outil de l'agent intégré.
pub fn title(name: &str, input: &Value) -> String {
    let s = |k: &str| input[k].as_str().unwrap_or("").to_string();
    match name {
        "read_file" => format!("Lecture de {}", s("path")),
        "list_dir" => format!("Liste de {}", if s("path").is_empty() { ".".into() } else { s("path") }),
        "search_files" => format!("Recherche : {}", s("pattern")),
        "write_file" => format!("Écriture de {}", s("path")),
        "edit_file" => format!("Modification de {}", s("path")),
        "run_command" => format!("Commande : {}", s("command").lines().next().unwrap_or("").chars().take(160).collect::<String>()),
        _ => match name.split_once('_') {
            Some((server, tool)) => format!("{server} : {tool}"),
            None => name.to_string(),
        },
    }
}

fn kind(name: &str) -> &'static str {
    match name {
        "read_file" | "list_dir" => "read",
        "search_files" => "search",
        "write_file" | "edit_file" => "edit",
        "run_command" => "execute",
        _ if name.contains("memory_search") => "search",
        _ if name.contains("memory_read") => "read",
        _ => "other",
    }
}

fn read_file(path: &Path, offset: usize, limit: usize) -> (String, bool) {
    match std::fs::metadata(path) {
        Ok(m) if m.len() > 8 << 20 => return (format!("{} : trop gros ({} octets)", path.display(), m.len()), true),
        Ok(m) if m.is_dir() => return (format!("{} est un dossier (list_dir)", path.display()), true),
        Err(e) => return (format!("{} : {e}", path.display()), true),
        _ => {}
    }
    let bytes = match std::fs::read(path) {
        Ok(b) => b,
        Err(e) => return (format!("{} : {e}", path.display()), true),
    };
    if bytes.iter().take(8000).any(|&b| b == 0) {
        return (format!("{} : un fichier binaire", path.display()), true);
    }
    let text = String::from_utf8_lossy(&bytes);
    let lines: Vec<&str> = text.lines().collect();
    let from = offset.max(1) - 1;
    let to = (from + limit.max(1)).min(lines.len());
    let mut out = String::new();
    for (i, l) in lines.iter().enumerate().take(to).skip(from) {
        out.push_str(&format!("{}\t{l}\n", i + 1));
    }
    if to < lines.len() {
        out.push_str(&format!("… ({} lignes en tout : offset {} pour la suite)\n", lines.len(), to + 1));
    }
    if out.is_empty() {
        out = "(vide)".into();
    }
    (out, false)
}

fn list_dir(path: &Path) -> (String, bool) {
    let rd = match std::fs::read_dir(path) {
        Ok(r) => r,
        Err(e) => return (format!("{} : {e}", path.display()), true),
    };
    let mut v: Vec<String> = rd.flatten().map(|e| {
        let n = e.file_name().to_string_lossy().into_owned();
        if e.file_type().is_ok_and(|t| t.is_dir()) { format!("{n}/") } else { n }
    }).collect();
    v.sort();
    let n = v.len();
    v.truncate(500);
    let mut out = v.join("\n");
    if n > 500 {
        out.push_str(&format!("\n… ({n} en tout)"));
    }
    (if out.is_empty() { "(vide)".into() } else { out }, false)
}

fn search_files(root: &Path, pattern: &str) -> (String, bool) {
    if pattern.is_empty() {
        return ("pattern vide".into(), true);
    }
    let needle = pattern.to_lowercase();
    let mut hits = Vec::new();
    let mut stack = vec![root.to_path_buf()];
    let mut seen = 0;
    while let Some(d) = stack.pop() {
        let Ok(rd) = std::fs::read_dir(&d) else { continue };
        let mut entries: Vec<_> = rd.flatten().collect();
        entries.sort_by_key(|e| e.file_name());
        for e in entries {
            let name = e.file_name().to_string_lossy().into_owned();
            let p = e.path();
            if e.file_type().is_ok_and(|t| t.is_dir()) {
                if !name.starts_with('.') && !matches!(name.as_str(), "target" | "node_modules" | "build" | "__pycache__") {
                    stack.push(p);
                }
                continue;
            }
            seen += 1;
            if seen > 20_000 || e.metadata().map_or(true, |m| m.len() > 2 << 20) {
                continue;
            }
            let Ok(bytes) = std::fs::read(&p) else { continue };
            if bytes.iter().take(8000).any(|&b| b == 0) {
                continue;
            }
            let rel = p.strip_prefix(root).unwrap_or(&p).to_string_lossy().replace('\\', "/");
            for (i, l) in String::from_utf8_lossy(&bytes).lines().enumerate() {
                if l.to_lowercase().contains(&needle) {
                    hits.push(format!("{rel}:{}: {}", i + 1, l.trim().chars().take(200).collect::<String>()));
                    if hits.len() >= 200 {
                        hits.push("… (200 résultats : précisez)".into());
                        return (hits.join("\n"), false);
                    }
                }
            }
        }
    }
    (if hits.is_empty() { "aucun résultat".into() } else { hits.join("\n") }, false)
}

fn edit_file(path: &Path, old: &str, new: &str) -> (String, bool) {
    let text = match std::fs::read_to_string(path) {
        Ok(t) => t,
        Err(e) => return (format!("{} : {e}", path.display()), true),
    };
    if old.is_empty() {
        return ("old_text est vide".into(), true);
    }
    // (les fins de ligne du fichier : un modèle écrit \n, Windows a souvent \r\n)
    let (old, new) = if text.contains("\r\n") && !old.contains("\r\n") { (old.replace('\n', "\r\n"), new.replace('\n', "\r\n")) } else { (old.to_string(), new.to_string()) };
    match text.matches(&old).count() {
        0 => (format!("{} : le passage n'y est pas (relisez le fichier)", path.display()), true),
        1 => match std::fs::write(path, text.replacen(&old, &new, 1)) {
            Ok(()) => (format!("modifié : {}", path.display()), false),
            Err(e) => (format!("{} : {e}", path.display()), true),
        },
        n => (format!("{} : le passage y est {n} fois : donnez-en plus pour qu'il n'y soit qu'une fois", path.display()), true),
    }
}

fn run_command(cwd: &Path, command: &str, timeout: u64, cancel: &AtomicBool) -> (String, bool) {
    use std::process::{Command, Stdio};
    if command.trim().is_empty() {
        return ("commande vide".into(), true);
    }
    let mut cmd = if cfg!(windows) {
        let mut c = Command::new("cmd");
        c.arg("/C").arg(command);
        c
    } else {
        let mut c = Command::new("sh");
        c.arg("-c").arg(command);
        c
    };
    cmd.current_dir(cwd).stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped()).env_remove(KEY_VAR);
    #[cfg(windows)]
    {
        use std::os::windows::process::CommandExt;
        cmd.creation_flags(0x0800_0000);
    }
    let mut child = match cmd.spawn() {
        Ok(c) => c,
        Err(e) => return (format!("{command} : {e}"), true),
    };
    let pipe = |r: Option<Box<dyn Read + Send>>| {
        std::thread::spawn(move || {
            let mut v = Vec::new();
            if let Some(mut r) = r {
                let _ = r.read_to_end(&mut v);
            }
            v
        })
    };
    let out = pipe(child.stdout.take().map(|s| Box::new(s) as Box<dyn Read + Send>));
    let err = pipe(child.stderr.take().map(|s| Box::new(s) as Box<dyn Read + Send>));
    let end = Instant::now() + Duration::from_secs(timeout.clamp(1, 3600));
    let mut why = None;
    let code = loop {
        match child.try_wait() {
            Ok(Some(st)) => break st.code(),
            Ok(None) => {}
            Err(e) => {
                why = Some(e.to_string());
                break None;
            }
        }
        if cancel.load(Ordering::SeqCst) || Instant::now() > end {
            let _ = child.kill();
            let _ = child.wait();
            why = Some(if cancel.load(Ordering::SeqCst) { "arrêtée par l'utilisateur".into() } else { format!("arrêtée après {timeout} s") });
            break None;
        }
        std::thread::sleep(Duration::from_millis(50));
    };
    let mut text = String::from_utf8_lossy(&out.join().unwrap_or_default()).into_owned();
    let e = String::from_utf8_lossy(&err.join().unwrap_or_default()).into_owned();
    if !e.trim().is_empty() {
        if !text.is_empty() && !text.ends_with('\n') {
            text.push('\n');
        }
        text.push_str(&e);
    }
    let tail = match (&why, code) {
        (Some(w), _) => format!("(commande {w})"),
        (None, Some(c)) => format!("(code {c})"),
        (None, None) => "(arrêtée par un signal)".into(),
    };
    let failed = why.is_some() || code != Some(0);
    (format!("{}{tail}", if text.is_empty() { String::new() } else { format!("{}\n", text.trim_end()) }), failed)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn file_tools() {
        let d = std::env::temp_dir().join(format!("cortex-openai-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&d);
        std::fs::create_dir_all(d.join("src")).unwrap();
        std::fs::write(d.join("src/a.txt"), "un\ndeux Trois\nquatre\n").unwrap();
        assert_eq!(read_file(&d.join("src/a.txt"), 2, 1).0, "2\tdeux Trois\n… (3 lignes en tout : offset 3 pour la suite)\n");
        assert_eq!(list_dir(&d).0, "src/");
        assert_eq!(search_files(&d, "trois").0, "src/a.txt:2: deux Trois");
        assert!(!edit_file(&d.join("src/a.txt"), "deux", "2").1);
        assert!(edit_file(&d.join("src/a.txt"), "absent", "x").1);
        assert_eq!(std::fs::read_to_string(d.join("src/a.txt")).unwrap(), "un\n2 Trois\nquatre\n");
        let (out, failed) = run_command(&d, "echo bonjour", 10, &AtomicBool::new(false));
        assert!(!failed && out.starts_with("bonjour") && out.ends_with("(code 0)"), "{out}");
        assert!(run_command(&d, "exit 3", 10, &AtomicBool::new(false)).1);
        assert_eq!(title("cortex_memory_search", &json!({})), "cortex : memory_search");
        assert_eq!(clip("ééé", 3), "é\n… (4 octets de plus)");
        let _ = std::fs::remove_dir_all(&d);
    }
}
