//! Le moteur Claude Code : `claude` en stream-json, une ligne JSON par message dans les deux sens (le protocole que
//! claudecode.app suit : src/apps/claudecode/crates/core/src/process.rs). Les accords passent par stdio
//! (`--permission-prompt-tool=stdio` : des `control_request` `can_use_tool`) ; le texte arrive en morceaux
//! (`--include-partial-messages` : `stream_event`).

use std::collections::HashMap;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};

use serde_json::{json, Value};

use crate::event::{claude_diff, claude_kind, claude_title};
use crate::proc::{Proc, Sink};
use crate::{Attachment, Event, PermKind, PermOption, Permission, Spec, ToolCall, ToolStatus, Usage};

pub(crate) const PREFIX: [&str; 7] = [
    "--output-format",
    "stream-json",
    "--verbose",
    "--input-format",
    "stream-json",
    "--permission-prompt-tool=stdio",
    "--include-partial-messages",
];

/// La ligne de commande (après `spec.args`).
pub(crate) fn args(spec: &Spec) -> Vec<String> {
    let mut a: Vec<String> = spec.args.clone();
    a.extend(PREFIX.iter().map(|s| s.to_string()));
    if let Some(id) = &spec.resume {
        a.extend(["--resume".into(), id.clone()]);
    } else if let Some(id) = &spec.session_id {
        a.extend(["--session-id".into(), id.clone()]);
    }
    if let Some(m) = &spec.model {
        a.extend(["--model".into(), m.clone()]);
    }
    if let Some(f) = &spec.system_prompt_file {
        a.extend(["--append-system-prompt-file".into(), f.to_string_lossy().into_owned()]);
    }
    if !spec.mcp.is_empty() {
        a.extend(["--mcp-config".into(), mcp_config(spec).to_string()]);
    }
    a
}

/// `{"mcpServers":{"cortex":{"type":"stdio","command":...,"args":[...],"env":{...}}}}`
pub(crate) fn mcp_config(spec: &Spec) -> Value {
    let mut servers = serde_json::Map::new();
    for s in &spec.mcp {
        let env: serde_json::Map<String, Value> = s.env.iter().map(|(k, v)| (k.clone(), json!(v))).collect();
        servers.insert(s.name.clone(), json!({"type": "stdio", "command": s.command, "args": s.args, "env": env}));
    }
    json!({ "mcpServers": servers })
}

#[derive(Default)]
struct State {
    ready: bool,
    /// le texte du message en cours est arrivé en morceaux (le message entier ne le redonne pas)
    streamed: bool,
    tools: HashMap<String, ToolCall>,
    /// les demandes d'accord en attente : l'entrée de l'outil, les règles proposées
    perms: HashMap<String, (Value, Value)>,
    prefix: Option<String>,
}

pub(crate) struct Claude {
    pub proc: Proc,
    state: Arc<Mutex<State>>,
    sink: Sink,
    next: AtomicU64,
}

impl Claude {
    pub fn spawn(spec: &Spec, sink: Sink) -> Result<Claude, String> {
        let mut spec = spec.clone();
        // (une app lancée depuis une séance de Claude Code : son claude ne doit pas se croire un enfant)
        spec.env_remove.extend(["CLAUDECODE".into(), "CLAUDE_CODE_CHILD_SESSION".into()]);
        let (proc, out, err) = Proc::spawn(&spec, &args(&spec))?;
        let state = Arc::new(Mutex::new(State { prefix: spec.first_prompt_prefix.clone(), ..Default::default() }));
        let (st, sk, pr) = (state.clone(), sink.clone(), proc.clone());
        proc.read(out, err, sink.clone(), move |l| on_line(&st, &sk, &pr, l), || {});
        let me = Claude { proc, state, sink, next: AtomicU64::new(1) };
        me.request("initialize", json!({}))?;
        Ok(me)
    }

    fn request(&self, subtype: &str, fields: Value) -> Result<(), String> {
        let id = format!("cortex-{}", self.next.fetch_add(1, Ordering::Relaxed));
        let mut req = json!({ "subtype": subtype });
        if let (Value::Object(r), Value::Object(f)) = (&mut req, fields) {
            r.extend(f);
        }
        self.proc.write(&json!({"type": "control_request", "request_id": id, "request": req}))
    }

    pub fn send(&self, text: &str, attachments: &[Attachment]) -> Result<(), String> {
        let mut content = Vec::new();
        if let Some(p) = self.state.lock().unwrap().prefix.take() {
            content.push(json!({"type": "text", "text": p}));
        }
        for a in attachments {
            content.push(json!({"type": "text", "text": a.as_text()}));
        }
        content.push(json!({"type": "text", "text": text}));
        self.proc.write(&json!({"type": "user", "message": {"role": "user", "content": content}}))
    }

    pub fn answer(&self, request: &str, option: &str, message: Option<&str>) -> Result<(), String> {
        let Some((input, suggestions)) = self.state.lock().unwrap().perms.remove(request) else {
            return Err("cette demande n'attend plus".into());
        };
        let res = match option {
            "allow" | "always" => {
                let mut r = json!({"behavior": "allow", "updatedInput": input});
                if option == "always" && suggestions.as_array().is_some_and(|a| !a.is_empty()) {
                    r["updatedPermissions"] = suggestions;
                }
                r
            }
            _ => {
                let m = message.map(str::trim).filter(|m| !m.is_empty()).unwrap_or("L'utilisateur a refusé.");
                json!({"behavior": "deny", "message": m})
            }
        };
        self.proc.write(&json!({"type": "control_response",
            "response": {"subtype": "success", "request_id": request, "response": res}}))
    }

    pub fn interrupt(&self) -> Result<(), String> {
        // (les demandes en attente tombent avec le tour)
        self.state.lock().unwrap().perms.clear();
        let r = self.request("interrupt", json!({}));
        if r.is_err() {
            self.sink.send(Event::TurnEnd { stop: "cancelled".into(), usage: None });
        }
        r
    }
}

fn text_of(content: &Value) -> String {
    match content {
        Value::String(s) => s.clone(),
        Value::Array(a) => a
            .iter()
            .filter(|b| b["type"] == "text")
            .filter_map(|b| b["text"].as_str())
            .collect::<Vec<_>>()
            .join("\n"),
        _ => String::new(),
    }
}

fn clip(s: &str, n: usize) -> String {
    if s.len() <= n {
        return s.to_string();
    }
    let mut end = n;
    while !s.is_char_boundary(end) {
        end -= 1;
    }
    format!("{}…", &s[..end])
}

fn on_line(state: &Mutex<State>, sink: &Sink, proc: &Proc, line: &str) {
    let Ok(v) = serde_json::from_str::<Value>(line) else { return };
    let sub = v["parent_tool_use_id"].is_string(); // (un sous-agent : on n'en montre pas le détail)
    match v["type"].as_str().unwrap_or("") {
        "system" if v["subtype"] == "init" => {
            let mut st = state.lock().unwrap();
            if !st.ready {
                st.ready = true;
                let mcp = v["mcp_servers"]
                    .as_array()
                    .map(|a| {
                        a.iter()
                            .map(|s| (s["name"].as_str().unwrap_or("").to_string(), s["status"].as_str().unwrap_or("").to_string()))
                            .collect()
                    })
                    .unwrap_or_default();
                let version = v["claude_code_version"].as_str().map(|s| format!(" {s}")).unwrap_or_default();
                sink.send(Event::Ready {
                    session: v["session_id"].as_str().unwrap_or("").to_string(),
                    agent: format!("Claude Code{version}"),
                    model: v["model"].as_str().map(str::to_string),
                    mcp,
                });
            }
        }
        "stream_event" if !sub => {
            let e = &v["event"];
            match e["type"].as_str().unwrap_or("") {
                "message_start" => state.lock().unwrap().streamed = false,
                "content_block_delta" => {
                    let d = &e["delta"];
                    match d["type"].as_str().unwrap_or("") {
                        "text_delta" => {
                            state.lock().unwrap().streamed = true;
                            sink.send(Event::Text(d["text"].as_str().unwrap_or("").to_string()));
                        }
                        "thinking_delta" => sink.send(Event::Thinking(d["thinking"].as_str().unwrap_or("").to_string())),
                        _ => {}
                    }
                }
                _ => {}
            }
        }
        "assistant" if !sub => {
            for b in v["message"]["content"].as_array().into_iter().flatten() {
                match b["type"].as_str().unwrap_or("") {
                    "text" => {
                        if !state.lock().unwrap().streamed {
                            sink.send(Event::Text(b["text"].as_str().unwrap_or("").to_string()));
                        }
                    }
                    "tool_use" => {
                        let name = b["name"].as_str().unwrap_or("").to_string();
                        let input = b["input"].clone();
                        let t = ToolCall {
                            id: b["id"].as_str().unwrap_or("").to_string(),
                            title: claude_title(&name, &input),
                            kind: claude_kind(&name).into(),
                            status: ToolStatus::Running,
                            diff: claude_diff(&name, &input),
                            name,
                            input,
                            output: String::new(),
                        };
                        state.lock().unwrap().tools.insert(t.id.clone(), t.clone());
                        sink.send(Event::Tool(t));
                    }
                    _ => {}
                }
            }
        }
        "user" if !sub => {
            for b in v["message"]["content"].as_array().into_iter().flatten() {
                if b["type"] != "tool_result" {
                    continue;
                }
                let id = b["tool_use_id"].as_str().unwrap_or("");
                let mut st = state.lock().unwrap();
                let Some(t) = st.tools.get_mut(id) else { continue };
                t.status = if b["is_error"] == true { ToolStatus::Failed } else { ToolStatus::Done };
                t.output = clip(&text_of(&b["content"]), 8000);
                let t = t.clone();
                drop(st);
                sink.send(Event::Tool(t));
            }
        }
        // le quota de l'abonnement est atteint (les autres états, « bientôt », n'arrêtent rien)
        "rate_limit_event" if v["rate_limit_info"]["status"] == "rejected" => {
            sink.send(Event::Limited { until: v["rate_limit_info"]["resetsAt"].as_i64() });
        }
        "result" => {
            let u = &v["usage"];
            let usage = Usage {
                input: u["input_tokens"].as_u64().unwrap_or(0)
                    + u["cache_read_input_tokens"].as_u64().unwrap_or(0)
                    + u["cache_creation_input_tokens"].as_u64().unwrap_or(0),
                output: u["output_tokens"].as_u64().unwrap_or(0),
                cost_usd: v["total_cost_usd"].as_f64(),
            };
            let subtype = v["subtype"].as_str().unwrap_or("");
            if v["is_error"] == true || (subtype != "success" && !subtype.is_empty()) {
                let msg = v["result"]
                    .as_str()
                    .map(str::to_string)
                    .or_else(|| v["errors"].as_array().map(|a| a.iter().filter_map(Value::as_str).collect::<Vec<_>>().join("\n")))
                    .unwrap_or_else(|| subtype.to_string());
                sink.send(Event::Error(auth_hint(msg)));
            }
            let stop = if subtype == "success" { v["stop_reason"].as_str().unwrap_or("end_turn") } else { subtype };
            sink.send(Event::TurnEnd { stop: stop.to_string(), usage: Some(usage) });
        }
        "control_request" => {
            let id = v["request_id"].as_str().unwrap_or("").to_string();
            let r = &v["request"];
            if r["subtype"] != "can_use_tool" {
                // (hook_callback, mcp_message... : rien de tout ça n'est déclaré)
                let _ = proc.write(&json!({"type": "control_response",
                    "response": {"subtype": "error", "request_id": id, "error": "non pris en charge"}}));
                return;
            }
            let name = r["tool_name"].as_str().unwrap_or("").to_string();
            let input = r["input"].clone();
            let tid = r["tool_use_id"].as_str().unwrap_or("").to_string();
            let mut st = state.lock().unwrap();
            let tool = st.tools.get(&tid).cloned().unwrap_or_else(|| ToolCall {
                id: tid,
                title: claude_title(&name, &input),
                kind: claude_kind(&name).into(),
                diff: claude_diff(&name, &input),
                name: name.clone(),
                input: input.clone(),
                ..Default::default()
            });
            let suggestions = r["permission_suggestions"].clone();
            let mut options = vec![PermOption { id: "allow".into(), label: "Oui".into(), kind: PermKind::AllowOnce }];
            if suggestions.as_array().is_some_and(|a| !a.is_empty()) {
                options.push(PermOption {
                    id: "always".into(),
                    label: format!("Oui, et ne plus demander pour {}", short_name(&name)),
                    kind: PermKind::AllowAlways,
                });
            }
            options.push(PermOption { id: "deny".into(), label: "Non, dire autre chose".into(), kind: PermKind::RejectOnce });
            st.perms.insert(id.clone(), (input, suggestions));
            drop(st);
            sink.send(Event::Permission(Permission { request: id, tool, options }));
        }
        "control_response" => {
            let r = &v["response"];
            if r["subtype"] == "error" {
                sink.send(Event::Error(format!("Claude Code : {}", r["error"].as_str().unwrap_or("erreur"))));
            }
        }
        _ => {}
    }
}

fn short_name(name: &str) -> String {
    match name.strip_prefix("mcp__") {
        Some(r) => r.split("__").last().unwrap_or(r).to_string(),
        None => name.to_string(),
    }
}

/// « Invalid API key · Please run /login » : ce que Claude Code dit quand il n'a ni connexion à un compte Claude ni
/// clé valable (en mode -p, une clé d'ANTHROPIC_API_KEY passe devant la connexion) ; dit ce qu'il faut faire.
pub fn auth_hint(msg: String) -> String {
    if !msg.contains("Invalid API key") && !msg.contains("/login") {
        return msg;
    }
    format!(
        "{msg}\nClaude Code n'a pas de compte valable. Cortex le lance sur votre abonnement Claude quand il y est connecté \
(dans un terminal : claude, puis /login) ; sinon sur la clé d'API de la variable ANTHROPIC_API_KEY, qu'Anthropic a refusée."
    )
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{Engine, McpServer};

    #[test]
    fn command_line() {
        let mut s = Spec::new(Engine::ClaudeCode, "claude", "/w");
        s.session_id = Some("abc".into());
        s.model = Some("m".into());
        s.system_prompt_file = Some("/b.md".into());
        s.mcp.push(McpServer { name: "cortex".into(), command: "/bin/cortex".into(), args: vec!["mcp".into()], env: vec![] });
        let a = args(&s);
        assert_eq!(&a[..7], &PREFIX.map(String::from)[..]);
        assert_eq!(&a[7..13], &["--session-id", "abc", "--model", "m", "--append-system-prompt-file", "/b.md"].map(String::from)[..]);
        assert_eq!(a[13], "--mcp-config");
        let cfg: Value = serde_json::from_str(&a[14]).unwrap();
        assert_eq!(cfg["mcpServers"]["cortex"]["command"], "/bin/cortex");
        s.resume = Some("old".into());
        assert_eq!(&args(&s)[7..9], &["--resume", "old"].map(String::from)[..]);
    }
}
