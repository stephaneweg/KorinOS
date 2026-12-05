//! Le moteur ACP (Agent Client Protocol : JSON-RPC 2.0, une ligne par message ; libacp en C pour les apps de Korin,
//! src/lib/acp/acp.c, dont ceci suit les choix) : initialize, puis session/new (ou session/load pour reprendre),
//! puis un session/prompt par message ; l'agent envoie des session/update (texte, réflexion, outils) et demande les
//! accords par session/request_permission. Le client ne déclare ni fichiers ni terminal : l'agent fait seul.

use std::collections::HashMap;
use std::sync::{Arc, Mutex};

use serde_json::{json, Value};

use crate::proc::{Proc, Sink};
use crate::{Attachment, Diff, Event, PermKind, PermOption, Permission, Spec, ToolCall, ToolStatus, Usage};

pub(crate) const PROTOCOL_VERSION: u64 = 1;

enum Pending {
    Init,
    Session,
    Prompt,
}

#[derive(Default)]
struct State {
    next: u64,
    pending: HashMap<u64, Pending>,
    /// la séance, une fois ouverte
    session: Option<String>,
    /// les messages envoyés avant (texte, notes jointes)
    queue: Vec<(String, Vec<Attachment>)>,
    /// (session/load : l'agent rejoue l'historique, que l'interface a déjà)
    loading: bool,
    agent: String,
    /// l'agent prend les ressources dans un prompt (`promptCapabilities.embeddedContext`)
    embedded: bool,
    tools: HashMap<String, ToolCall>,
    /// les demandes d'accord en attente : l'id JSON-RPC à qui répondre
    perms: HashMap<String, Value>,
    next_perm: u64,
    prefix: Option<String>,
}

pub(crate) struct Acp {
    pub proc: Proc,
    state: Arc<Mutex<State>>,
    sink: Sink,
}

/// Les paramètres de session/new et session/load : le dossier et les serveurs MCP.
pub(crate) fn session_params(spec: &Spec) -> Value {
    let mcp: Vec<Value> = spec
        .mcp
        .iter()
        .map(|s| {
            let env: Vec<Value> = s.env.iter().map(|(k, v)| json!({"name": k, "value": v})).collect();
            json!({"name": s.name, "command": s.command, "args": s.args, "env": env})
        })
        .collect();
    let mut p = json!({"cwd": spec.cwd.to_string_lossy(), "mcpServers": mcp});
    if let Some(id) = &spec.resume {
        p["sessionId"] = json!(id);
    }
    p
}

impl Acp {
    pub fn spawn(spec: &Spec, sink: Sink) -> Result<Acp, String> {
        let (proc, out, err) = Proc::spawn(spec, &spec.args)?;
        let state = Arc::new(Mutex::new(State { next: 1, prefix: spec.first_prompt_prefix.clone(), ..Default::default() }));
        let me = Acp { proc: proc.clone(), state: state.clone(), sink: sink.clone() };
        let (st, sk, pr) = (state.clone(), sink.clone(), proc.clone());
        let params = session_params(spec);
        let load = spec.resume.is_some();
        proc.read(out, err, sink, move |l| on_line(&st, &sk, &pr, &params, load, l), || {});
        me.request(
            Pending::Init,
            "initialize",
            json!({
                "protocolVersion": PROTOCOL_VERSION,
                "clientCapabilities": {"fs": {"readTextFile": false, "writeTextFile": false}, "terminal": false},
                "clientInfo": {"name": spec.client, "version": env!("CARGO_PKG_VERSION")},
            }),
        )?;
        Ok(me)
    }

    fn request(&self, kind: Pending, method: &str, params: Value) -> Result<(), String> {
        request(&self.state, &self.proc, kind, method, params)
    }

    pub fn send(&self, text: &str, attachments: &[Attachment]) -> Result<(), String> {
        let mut st = self.state.lock().unwrap();
        match st.session.clone() {
            Some(s) => {
                let blocks = prompt(&mut st, text, attachments);
                drop(st);
                self.request(Pending::Prompt, "session/prompt", json!({"sessionId": s, "prompt": blocks}))
            }
            None => {
                st.queue.push((text.to_string(), attachments.to_vec()));
                Ok(())
            }
        }
    }

    pub fn answer(&self, request: &str, option: &str) -> Result<(), String> {
        let Some(id) = self.state.lock().unwrap().perms.remove(request) else {
            return Err("cette demande n'attend plus".into());
        };
        let outcome = if option.is_empty() {
            json!({"outcome": "cancelled"})
        } else {
            json!({"outcome": "selected", "optionId": option})
        };
        self.proc.write(&json!({"jsonrpc": "2.0", "id": id, "result": {"outcome": outcome}}))
    }

    pub fn interrupt(&self) -> Result<(), String> {
        let (session, perms) = {
            let mut st = self.state.lock().unwrap();
            st.queue.clear();
            (st.session.clone(), std::mem::take(&mut st.perms))
        };
        for id in perms.into_values() {
            let _ = self.proc.write(&json!({"jsonrpc": "2.0", "id": id, "result": {"outcome": {"outcome": "cancelled"}}}));
        }
        match session {
            Some(s) => self.proc.write(&json!({"jsonrpc": "2.0", "method": "session/cancel", "params": {"sessionId": s}})),
            None => {
                self.sink.send(Event::TurnEnd { stop: "cancelled".into(), usage: None });
                Ok(())
            }
        }
    }
}

/// Les blocs d'un message : le préfixe (au premier), les notes (des ressources si l'agent les prend), le texte.
fn prompt(st: &mut State, text: &str, attachments: &[Attachment]) -> Value {
    let mut blocks = Vec::new();
    if let Some(p) = st.prefix.take() {
        blocks.push(json!({"type": "text", "text": p}));
    }
    for a in attachments {
        blocks.push(if st.embedded {
            json!({"type": "resource", "resource": {"uri": a.uri, "mimeType": "text/markdown", "text": a.text}})
        } else {
            json!({"type": "text", "text": a.as_text()})
        });
    }
    blocks.push(json!({"type": "text", "text": text}));
    Value::Array(blocks)
}

fn request(state: &Mutex<State>, proc: &Proc, kind: Pending, method: &str, params: Value) -> Result<(), String> {
    let id = {
        let mut st = state.lock().unwrap();
        let id = st.next;
        st.next += 1;
        st.pending.insert(id, kind);
        id
    };
    proc.write(&json!({"jsonrpc": "2.0", "id": id, "method": method, "params": params}))
}

fn error_text(e: &Value) -> String {
    let msg = e["message"].as_str().unwrap_or("erreur");
    match &e["data"] {
        Value::Null => msg.to_string(),
        Value::String(d) => format!("{msg} : {d}"),
        d => format!("{msg} : {d}"),
    }
}

/// L'outil après une mise à jour (tool_call, tool_call_update, toolCall d'une demande d'accord).
fn merge_tool(st: &mut State, u: &Value) -> ToolCall {
    let id = u["toolCallId"].as_str().unwrap_or("").to_string();
    let t = st.tools.entry(id.clone()).or_insert_with(|| ToolCall { id, kind: "other".into(), ..Default::default() });
    if let Some(s) = u["title"].as_str() {
        t.title = s.to_string();
        if t.name.is_empty() || u["_meta"]["toolName"].is_null() {
            t.name = s.to_string();
        }
    }
    if let Some(s) = u["_meta"]["toolName"].as_str() {
        t.name = s.to_string();
    }
    if let Some(s) = u["kind"].as_str() {
        t.kind = s.to_string();
    }
    if let Some(s) = u["status"].as_str() {
        t.status = ToolStatus::from_acp(s);
    }
    if !u["rawInput"].is_null() {
        t.input = u["rawInput"].clone();
    }
    if let Some(content) = u["content"].as_array() {
        let mut text = Vec::new();
        for c in content {
            match c["type"].as_str().unwrap_or("") {
                "content" if c["content"]["type"] == "text" => text.push(c["content"]["text"].as_str().unwrap_or("").to_string()),
                "diff" => {
                    t.diff = Some(Diff {
                        path: c["path"].as_str().unwrap_or("").to_string(),
                        old: c["oldText"].as_str().unwrap_or("").to_string(),
                        new: c["newText"].as_str().unwrap_or("").to_string(),
                    })
                }
                _ => {}
            }
        }
        if !text.is_empty() {
            t.output = text.join("\n");
        }
    }
    if t.title.is_empty() {
        t.title = t.id.clone();
    }
    t.clone()
}

fn on_line(state: &Mutex<State>, sink: &Sink, proc: &Proc, params: &Value, load: bool, line: &str) {
    let Ok(msg) = serde_json::from_str::<Value>(line) else { return };
    let method = msg["method"].as_str();
    let has_id = !msg["id"].is_null();
    match (method, has_id) {
        (Some(m), true) => on_request(state, sink, proc, m, &msg),
        (Some("session/update"), false) => on_update(state, sink, &msg["params"]["update"]),
        (Some(_), false) => {}
        (None, true) => on_response(state, sink, proc, params, load, &msg),
        (None, false) => {}
    }
}

fn on_response(state: &Mutex<State>, sink: &Sink, proc: &Proc, params: &Value, load: bool, msg: &Value) {
    let Some(id) = msg["id"].as_u64() else { return };
    let Some(kind) = state.lock().unwrap().pending.remove(&id) else { return };
    let r = &msg["result"];
    let err = (!msg["error"].is_null()).then(|| error_text(&msg["error"]));
    match kind {
        Pending::Init => {
            if let Some(e) = err {
                return sink.send(Event::Error(format!("initialize : {e}")));
            }
            {
                let mut st = state.lock().unwrap();
                let info = &r["agentInfo"];
                st.agent = match (info["title"].as_str().or(info["name"].as_str()), info["version"].as_str()) {
                    (Some(n), Some(v)) => format!("{n} {v}"),
                    (Some(n), None) => n.to_string(),
                    _ => "agent ACP".into(),
                };
                st.embedded = r["agentCapabilities"]["promptCapabilities"]["embeddedContext"] == true;
                st.loading = load;
            }
            let method = if load { "session/load" } else { "session/new" };
            if let Err(e) = request(state, proc, Pending::Session, method, params.clone()) {
                sink.send(Event::Error(e));
            }
        }
        Pending::Session => {
            if let Some(e) = err {
                state.lock().unwrap().loading = false;
                return sink.send(Event::Error(format!("{} : {e}", if load { "session/load" } else { "session/new" })));
            }
            let session = r["sessionId"].as_str().or(params["sessionId"].as_str()).unwrap_or("").to_string();
            let model = r["models"]["currentModelId"].as_str().map(str::to_string).or_else(|| {
                r["configOptions"].as_array()?.iter().find(|o| o["id"] == "model")?["currentValue"].as_str().map(str::to_string)
            });
            let (agent, queue) = {
                let mut st = state.lock().unwrap();
                st.loading = false;
                st.session = Some(session.clone());
                let queue = std::mem::take(&mut st.queue);
                let queue: Vec<Value> = queue.iter().map(|(t, a)| prompt(&mut st, t, a)).collect();
                (st.agent.clone(), queue)
            };
            sink.send(Event::Ready { session: session.clone(), agent, model, mcp: Vec::new() });
            for blocks in queue {
                if let Err(e) = request(state, proc, Pending::Prompt, "session/prompt", json!({"sessionId": session, "prompt": blocks})) {
                    sink.send(Event::Error(e));
                }
            }
        }
        Pending::Prompt => {
            if let Some(e) = err {
                sink.send(Event::Error(e));
                return sink.send(Event::TurnEnd { stop: "error".into(), usage: None });
            }
            let u = &r["usage"];
            let usage = (!u.is_null()).then(|| Usage {
                input: u["inputTokens"].as_u64().unwrap_or(0),
                output: u["outputTokens"].as_u64().unwrap_or(0),
                cost_usd: None,
            });
            sink.send(Event::TurnEnd { stop: r["stopReason"].as_str().unwrap_or("end_turn").to_string(), usage });
        }
    }
}

fn on_update(state: &Mutex<State>, sink: &Sink, u: &Value) {
    let mut st = state.lock().unwrap();
    if st.loading {
        return;
    }
    match u["sessionUpdate"].as_str().unwrap_or("") {
        k @ ("agent_message_chunk" | "agent_thought_chunk") => {
            let c = &u["content"];
            if c["type"] != "text" {
                return;
            }
            let t = c["text"].as_str().unwrap_or("").to_string();
            drop(st);
            sink.send(if k == "agent_message_chunk" { Event::Text(t) } else { Event::Thinking(t) });
        }
        "tool_call" | "tool_call_update" => {
            let t = merge_tool(&mut st, u);
            drop(st);
            sink.send(Event::Tool(t));
        }
        _ => {}
    }
}

fn on_request(state: &Mutex<State>, sink: &Sink, proc: &Proc, method: &str, msg: &Value) {
    let id = msg["id"].clone();
    if method != "session/request_permission" {
        // (fs/..., terminal/... : pas déclarés par initialize)
        let _ = proc.write(&json!({"jsonrpc": "2.0", "id": id, "error": {"code": -32601, "message": "method not found"}}));
        return;
    }
    let p = &msg["params"];
    let mut st = state.lock().unwrap();
    let tool = merge_tool(&mut st, &p["toolCall"]);
    let options = p["options"]
        .as_array()
        .into_iter()
        .flatten()
        .map(|o| PermOption {
            id: o["optionId"].as_str().unwrap_or("").to_string(),
            label: o["name"].as_str().unwrap_or("").to_string(),
            kind: PermKind::from_acp(o["kind"].as_str().unwrap_or("")),
        })
        .collect();
    st.next_perm += 1;
    let request = format!("acp-{}", st.next_perm);
    st.perms.insert(request.clone(), id);
    drop(st);
    sink.send(Event::Permission(Permission { request, tool, options }));
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::{Engine, McpServer};

    #[test]
    fn params_of_a_session() {
        let mut s = Spec::new(Engine::Acp, "vibe-acp", "/w");
        s.mcp.push(McpServer {
            name: "cortex".into(),
            command: "/bin/cortex".into(),
            args: vec!["mcp".into(), "--agent".into(), "vibe".into()],
            env: vec![("A".into(), "1".into())],
        });
        let p = session_params(&s);
        assert_eq!(p["cwd"], "/w");
        assert_eq!(p["mcpServers"][0]["args"][2], "vibe");
        assert_eq!(p["mcpServers"][0]["env"][0]["name"], "A");
        assert!(p.get("sessionId").is_none());
        s.resume = Some("s1".into());
        assert_eq!(session_params(&s)["sessionId"], "s1");
    }

    #[test]
    fn tools_merge() {
        let mut st = State::default();
        let t = merge_tool(&mut st, &json!({"toolCallId": "t1", "title": "cortex : memory_read", "kind": "read", "status": "pending"}));
        assert_eq!(t.memory_tool(), Some("memory_read"));
        let t = merge_tool(&mut st, &json!({"toolCallId": "t1", "status": "completed",
            "content": [{"type": "content", "content": {"type": "text", "text": "ok"}},
                        {"type": "diff", "path": "/a", "oldText": "x", "newText": "y"}]}));
        assert_eq!((t.status, t.output.as_str(), t.title.as_str()), (ToolStatus::Done, "ok", "cortex : memory_read"));
        assert_eq!(t.diff.unwrap().new, "y");
    }
}
