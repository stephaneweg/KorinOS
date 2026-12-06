//! L'essai des deux moteurs, sans aucun vrai agent : ce programme se relance lui-même en faux agent (CORTEX_FAKE=
//! claude : Claude Code en stream-json ; CORTEX_FAKE=acp : un agent ACP) et vérifie ce que l'Agent en tire. Sans
//! harnais (`harness = false`) : il tourne aussi là où l'on ne lance qu'un exécutable (Korin).

use std::io::{BufRead, Write};
use std::time::Duration;

use cortex_agents::{Agent, Attachment, Engine, Event, McpServer, PermKind, Spec, ToolStatus};
use serde_json::{json, Value};

fn out(v: Value) {
    let mut o = std::io::stdout().lock();
    writeln!(o, "{v}").unwrap();
    o.flush().unwrap();
}

/// Le texte d'un message de l'utilisateur (tous ses blocs).
fn blocks_text(blocks: &Value) -> String {
    blocks
        .as_array()
        .into_iter()
        .flatten()
        .map(|b| match b["type"].as_str() {
            Some("text") => b["text"].as_str().unwrap_or("").to_string(),
            Some("resource") => format!("[ressource {}]", b["resource"]["uri"].as_str().unwrap_or("")),
            _ => String::new(),
        })
        .collect::<Vec<_>>()
        .join("|")
}

// ---- le faux Claude Code -----------------------------------------------------------------------------------------

fn fake_claude() {
    let args: Vec<String> = std::env::args().collect();
    let has = |a: &str| args.iter().any(|x| x == a);
    let after = |a: &str| args.iter().position(|x| x == a).map(|i| args[i + 1].clone()).unwrap_or_default();
    let session = if has("--resume") { after("--resume") } else { after("--session-id") };
    let mcp: Value = serde_json::from_str(&after("--mcp-config")).unwrap_or(Value::Null);
    let mut turn = 0;
    for line in std::io::stdin().lock().lines() {
        let v: Value = serde_json::from_str(&line.unwrap()).unwrap();
        match v["type"].as_str().unwrap() {
            "control_request" => {
                let id = v["request_id"].clone();
                match v["request"]["subtype"].as_str().unwrap() {
                    "initialize" => out(json!({"type": "control_response", "response": {"subtype": "success", "request_id": id, "response": {}}})),
                    "interrupt" => {
                        out(json!({"type": "control_response", "response": {"subtype": "success", "request_id": id, "response": {}}}));
                        out(json!({"type": "result", "subtype": "error_during_execution", "is_error": false, "usage": {}}));
                    }
                    _ => {}
                }
            }
            "control_response" => {
                // la réponse à la demande d'accord : ce qu'elle dit, en texte
                let r = &v["response"]["response"];
                let said = format!("accord={} entrée={} règles={}", r["behavior"], r["updatedInput"]["command"], !r["updatedPermissions"].is_null());
                out(json!({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": "t2", "content": [{"type": "text", "text": "fait"}]}]}}));
                out(json!({"type": "stream_event", "event": {"type": "message_start"}}));
                out(json!({"type": "stream_event", "event": {"type": "content_block_delta", "delta": {"type": "text_delta", "text": said}}}));
                out(json!({"type": "result", "subtype": "success", "stop_reason": "end_turn", "total_cost_usd": 0.01,
                           "usage": {"input_tokens": 10, "cache_read_input_tokens": 5, "output_tokens": 3}}));
            }
            "user" => {
                turn += 1;
                let text = blocks_text(&v["message"]["content"]);
                out(json!({"type": "system", "subtype": "init", "session_id": session, "model": "faux", "claude_code_version": "0.0",
                           "mcp_servers": [{"name": "cortex", "status": if mcp["mcpServers"]["cortex"].is_object() {"connected"} else {"absent"}}]}));
                if text.contains("attends") {
                    continue; // (jusqu'à l'interruption)
                }
                out(json!({"type": "stream_event", "event": {"type": "message_start"}}));
                for part in ["reçu : ", text.as_str()] {
                    out(json!({"type": "stream_event", "event": {"type": "content_block_delta", "delta": {"type": "text_delta", "text": part}}}));
                }
                // le message entier redit le texte (déjà arrivé en morceaux), puis un outil de la mémoire et Bash
                out(json!({"type": "assistant", "message": {"content": [{"type": "text", "text": "reçu en double"},
                    {"type": "tool_use", "id": "t1", "name": "mcp__cortex__memory_read", "input": {"note": "projets:korin"}},
                    {"type": "tool_use", "id": "t2", "name": "Bash", "input": {"command": "ls"}}]}}));
                // (un sous-agent : rien n'en sort)
                out(json!({"type": "assistant", "parent_tool_use_id": "t9", "message": {"content": [{"type": "text", "text": "sous-agent"}]}}));
                out(json!({"type": "user", "message": {"role": "user", "content": [{"type": "tool_result", "tool_use_id": "t1", "content": "le résumé"}]}}));
                out(json!({"type": "control_request", "request_id": format!("perm{turn}"), "request": {"subtype": "can_use_tool",
                    "tool_name": "Bash", "tool_use_id": "t2", "input": {"command": "ls"},
                    "permission_suggestions": [{"type": "addRules", "rules": [{"toolName": "Bash"}], "behavior": "allow", "destination": "session"}]}}));
            }
            _ => {}
        }
    }
}

// ---- le faux agent ACP -------------------------------------------------------------------------------------------

fn fake_acp() {
    let mut prompt_id = Value::Null;
    let mut session = String::new();
    for line in std::io::stdin().lock().lines() {
        let v: Value = serde_json::from_str(&line.unwrap()).unwrap();
        let id = v["id"].clone();
        let p = &v["params"];
        let update = |s: &str, u: Value| out(json!({"jsonrpc": "2.0", "method": "session/update", "params": {"sessionId": s, "update": u}}));
        match v["method"].as_str() {
            Some("initialize") => out(json!({"jsonrpc": "2.0", "id": id, "result": {"protocolVersion": 1,
                "agentCapabilities": {"loadSession": true, "promptCapabilities": {"embeddedContext": true}},
                "agentInfo": {"name": "faux-acp", "version": "1.0"}}})),
            Some("session/new") => {
                session = "s-neuve".into();
                let srv = &p["mcpServers"][0];
                let tag = format!("{}:{}", srv["name"].as_str().unwrap_or(""), srv["args"][2].as_str().unwrap_or(""));
                out(json!({"jsonrpc": "2.0", "id": id, "result": {"sessionId": session, "models": {"currentModelId": tag}}}));
            }
            Some("session/load") => {
                session = p["sessionId"].as_str().unwrap().to_string();
                // l'historique rejoué : l'interface l'a déjà, il ne doit pas ressortir
                update(&session, json!({"sessionUpdate": "agent_message_chunk", "content": {"type": "text", "text": "ANCIEN"}}));
                out(json!({"jsonrpc": "2.0", "id": id, "result": {}}));
            }
            Some("session/prompt") => {
                let text = blocks_text(&p["prompt"]);
                if text.contains("attends") {
                    prompt_id = id;
                    continue;
                }
                update(&session, json!({"sessionUpdate": "agent_thought_chunk", "content": {"type": "text", "text": "hmm"}}));
                update(&session, json!({"sessionUpdate": "agent_message_chunk", "content": {"type": "text", "text": format!("reçu : {text}")}}));
                update(&session, json!({"sessionUpdate": "tool_call", "toolCallId": "c1", "title": "cortex : memory_search", "kind": "search", "status": "in_progress", "rawInput": {"query": "x"}}));
                update(&session, json!({"sessionUpdate": "tool_call_update", "toolCallId": "c1", "status": "completed", "content": [{"type": "content", "content": {"type": "text", "text": "[]"}}]}));
                // une demande de lecture de fichier (non déclarée), puis une demande d'accord pour une écriture
                out(json!({"jsonrpc": "2.0", "id": 900, "method": "fs/read_text_file", "params": {"path": "/x"}}));
                out(json!({"jsonrpc": "2.0", "id": 901, "method": "session/request_permission", "params": {"sessionId": session,
                    "toolCall": {"toolCallId": "c2", "title": "Écriture de a.txt", "kind": "edit", "status": "pending",
                                 "content": [{"type": "diff", "path": "a.txt", "oldText": "", "newText": "bonjour"}]},
                    "options": [{"optionId": "o1", "name": "Oui", "kind": "allow_once"}, {"optionId": "o2", "name": "Toujours", "kind": "allow_always"},
                                {"optionId": "o3", "name": "Non", "kind": "reject_once"}]}}));
                prompt_id = id;
            }
            Some("session/cancel") => {
                out(json!({"jsonrpc": "2.0", "id": prompt_id, "result": {"stopReason": "cancelled"}}));
            }
            None if id == json!(900) => {
                let code = v["error"]["code"].as_i64().unwrap_or(0);
                update(&session, json!({"sessionUpdate": "agent_message_chunk", "content": {"type": "text", "text": format!(" fs={code}")}}));
            }
            None if id == json!(901) => {
                let o = &v["result"]["outcome"];
                update(&session, json!({"sessionUpdate": "tool_call_update", "toolCallId": "c2", "status": "completed"}));
                update(&session, json!({"sessionUpdate": "agent_message_chunk", "content": {"type": "text", "text": format!(" accord={}", o["optionId"].as_str().unwrap_or("annulé"))}}));
                out(json!({"jsonrpc": "2.0", "id": prompt_id, "result": {"stopReason": "end_turn", "usage": {"inputTokens": 7, "outputTokens": 2}}}));
            }
            _ => {}
        }
    }
}

// ---- les essais --------------------------------------------------------------------------------------------------

fn spec(engine: Engine, fake: &str) -> Spec {
    let exe = std::env::current_exe().unwrap();
    let mut s = Spec::new(engine, exe.to_string_lossy(), std::env::temp_dir());
    s.env.push(("CORTEX_FAKE".into(), fake.into()));
    s.mcp.push(McpServer { name: "cortex".into(), command: "cortex".into(), args: vec!["mcp".into(), "--agent".into(), fake.into()], env: vec![] });
    s
}

/// Les événements jusqu'à celui que `stop` reconnaît (10 s au plus).
fn until(a: &Agent, stop: impl Fn(&Event) -> bool) -> Vec<Event> {
    let mut v = Vec::new();
    while let Some(e) = a.recv_timeout(Duration::from_secs(10)) {
        let end = stop(&e);
        v.push(e);
        if end {
            return v;
        }
    }
    panic!("pas d'événement attendu ; reçus : {v:#?}");
}

fn text(ev: &[Event]) -> String {
    ev.iter().filter_map(|e| if let Event::Text(t) = e { Some(t.as_str()) } else { None }).collect()
}

fn claude_session() {
    let mut s = spec(Engine::ClaudeCode, "claude");
    s.session_id = Some("sess-1".into());
    s.first_prompt_prefix = Some("BRIEF".into());
    let a = Agent::spawn(s, None).unwrap();
    let note = Attachment { name: "projets:korin".into(), uri: "cortex://projets/korin".into(), text: "la note".into() };
    a.send("bonjour", &[note]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::Permission(_)));
    match &ev[0] {
        Event::Ready { session, agent, model, mcp } => {
            assert_eq!((session.as_str(), agent.as_str(), model.as_deref()), ("sess-1", "Claude Code 0.0", Some("faux")));
            assert_eq!(mcp, &vec![("cortex".to_string(), "connected".to_string())]);
        }
        e => panic!("Ready attendu : {e:?}"),
    }
    let t = text(&ev);
    assert!(t.starts_with("reçu : BRIEF|<note source=\"projets:korin\">\nla note\n</note>|bonjour"), "{t}");
    assert!(!t.contains("double") && !t.contains("sous-agent"), "{t}");
    let tools: Vec<_> = ev.iter().filter_map(|e| if let Event::Tool(t) = e { Some(t) } else { None }).collect();
    assert_eq!(tools[0].memory_tool(), Some("memory_read"));
    assert_eq!(tools.last().unwrap().status, ToolStatus::Done);
    assert_eq!(tools.last().unwrap().output, "le résumé");
    let Some(Event::Permission(p)) = ev.last() else { unreachable!() };
    assert_eq!(p.tool.title, "Bash : ls");
    assert_eq!(p.options.iter().map(|o| o.kind).collect::<Vec<_>>(), [PermKind::AllowOnce, PermKind::AllowAlways, PermKind::RejectOnce]);
    a.answer(&p.request, "always", None).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert_eq!(text(&ev), "accord=\"allow\" entrée=\"ls\" règles=true");
    let Some(Event::TurnEnd { stop, usage }) = ev.last() else { unreachable!() };
    assert_eq!(stop, "end_turn");
    assert_eq!(usage.as_ref().map(|u| (u.input, u.output)), Some((15, 3)));
    assert!(a.answer(&p.request, "allow", None).is_err(), "une demande ne se répond qu'une fois");
    // l'interruption
    a.send("attends", &[]).unwrap();
    std::thread::sleep(Duration::from_millis(200));
    a.interrupt().unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert!(matches!(ev.last(), Some(Event::TurnEnd { stop, .. }) if stop == "error_during_execution"), "{ev:?}");
    a.stop();
    let ev = until(&a, |e| matches!(e, Event::Exited { .. }));
    assert!(matches!(ev.last(), Some(Event::Exited { .. })));
    assert!(!a.running());
    println!("claude : ok");
}

fn acp_session() {
    let a = Agent::spawn(spec(Engine::Acp, "acp"), None).unwrap();
    // (envoyé avant que la séance soit ouverte : gardé jusque-là)
    let note = Attachment { name: "projets:korin".into(), uri: "cortex://projets/korin".into(), text: "la note".into() };
    a.send("bonjour", &[note]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::Permission(_)));
    match &ev[0] {
        Event::Ready { session, agent, model, .. } => {
            assert_eq!((session.as_str(), agent.as_str(), model.as_deref()), ("s-neuve", "faux-acp 1.0", Some("cortex:acp")));
        }
        e => panic!("Ready attendu : {e:?}"),
    }
    assert!(ev.contains(&Event::Thinking("hmm".into())));
    assert_eq!(text(&ev), "reçu : [ressource cortex://projets/korin]|bonjour");
    let tools: Vec<_> = ev.iter().filter_map(|e| if let Event::Tool(t) = e { Some(t) } else { None }).collect();
    assert_eq!(tools[0].memory_tool(), Some("memory_search"));
    assert_eq!((tools[1].status, tools[1].output.as_str()), (ToolStatus::Done, "[]"));
    let Some(Event::Permission(p)) = ev.last() else { unreachable!() };
    assert_eq!(p.tool.diff.as_ref().map(|d| d.new.as_str()), Some("bonjour"));
    assert_eq!(p.options[1].kind, PermKind::AllowAlways);
    a.answer(&p.request, "o2", None).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert_eq!(text(&ev), " fs=-32601 accord=o2");
    assert!(matches!(ev.last(), Some(Event::TurnEnd { stop, usage: Some(u) }) if stop == "end_turn" && u.input == 7));
    a.send("attends", &[]).unwrap();
    std::thread::sleep(Duration::from_millis(200));
    a.interrupt().unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert!(matches!(ev.last(), Some(Event::TurnEnd { stop, .. }) if stop == "cancelled"));
    drop(a);

    // la reprise : session/load, l'historique rejoué ne ressort pas
    let mut s = spec(Engine::Acp, "acp");
    s.resume = Some("s-vieille".into());
    let a = Agent::spawn(s, None).unwrap();
    let ev = until(&a, |e| matches!(e, Event::Ready { .. }));
    assert!(matches!(&ev[..], [Event::Ready { session, .. }] if session == "s-vieille"), "{ev:?}");
    a.send("encore", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::Permission(_)));
    assert!(text(&ev).starts_with("reçu : encore"), "{ev:?}");
    println!("acp : ok");
}

// ---- l'agent intégré : un faux point d'accès compatible OpenAI, un faux serveur MCP -------------------------------

/// Le faux serveur MCP (CORTEX_FAKE=mcp) : un outil, memory_search.
fn fake_mcp() {
    for line in std::io::stdin().lock().lines() {
        let v: Value = serde_json::from_str(&line.unwrap()).unwrap();
        let id = v["id"].clone();
        match v["method"].as_str() {
            Some("initialize") => out(json!({"jsonrpc": "2.0", "id": id, "result": {"protocolVersion": "2025-06-18", "capabilities": {"tools": {}}, "serverInfo": {"name": "faux"}}})),
            Some("tools/list") => out(json!({"jsonrpc": "2.0", "id": id, "result": {"tools": [{"name": "memory_search", "description": "cherche",
                "inputSchema": {"type": "object", "properties": {"query": {"type": "string"}}}}]}})),
            Some("tools/call") => {
                let q = v["params"]["arguments"]["query"].as_str().unwrap_or("").to_string();
                out(json!({"jsonrpc": "2.0", "id": id, "result": {"content": [{"type": "text", "text": format!("[trouvé : {q}]")}]}}));
            }
            _ => {}
        }
    }
}

#[cfg(not(target_os = "korin"))]
mod oai {
    use super::*;
    use std::io::{BufReader, Read};
    use std::net::{TcpListener, TcpStream};
    use std::sync::{Arc, Mutex};

    /// Une requête reçue : l'en-tête Authorization et le corps.
    pub type Seen = Arc<Mutex<Vec<(String, Value)>>>;

    /// Le faux point d'accès : la réponse suit le dernier message (après un outil : « fait : <résultat> » ; sinon
    /// « écris » : write_file, « mcp » : cortex_memory_search, « json » : une réponse entière sans flux, « 401 »).
    pub fn serve() -> (String, Seen) {
        let l = TcpListener::bind("127.0.0.1:0").unwrap();
        let url = format!("http://{}/v1", l.local_addr().unwrap());
        let seen: Seen = Arc::default();
        let s = seen.clone();
        std::thread::spawn(move || {
            for c in l.incoming().flatten() {
                let s = s.clone();
                std::thread::spawn(move || handle(c, &s));
            }
        });
        (url, seen)
    }

    fn handle(c: TcpStream, seen: &Seen) {
        let mut r = BufReader::new(c.try_clone().unwrap());
        let (mut len, mut auth) = (0usize, String::new());
        let mut line = String::new();
        r.read_line(&mut line).unwrap();
        loop {
            line.clear();
            r.read_line(&mut line).unwrap();
            let l = line.trim_end();
            if l.is_empty() {
                break;
            }
            let (k, v) = l.split_once(':').unwrap();
            match k.to_ascii_lowercase().as_str() {
                "content-length" => len = v.trim().parse().unwrap(),
                "authorization" => auth = v.trim().to_string(),
                _ => {}
            }
        }
        let mut body = vec![0; len];
        r.read_exact(&mut body).unwrap();
        let body: Value = serde_json::from_slice(&body).unwrap();
        seen.lock().unwrap().push((auth, body.clone()));
        let last = body["messages"].as_array().unwrap().last().unwrap().clone();
        let said = last["content"].as_str().unwrap_or("").to_string();
        let mut w = c;
        let sse = |w: &mut TcpStream, chunks: Vec<Value>| {
            let mut o = String::from("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nConnection: close\r\n\r\n");
            for ch in chunks {
                o += &format!("data: {}\n\n", json!({"choices": [{"index": 0, "delta": ch}]}));
            }
            o += &format!("data: {}\n\ndata: [DONE]\n\n", json!({"choices": [], "usage": {"prompt_tokens": 11, "completion_tokens": 4}}));
            w.write_all(o.as_bytes()).unwrap();
        };
        let call = |name: &str, args: Value| {
            let a = args.to_string();
            let (x, y) = a.split_at(a.len() / 2);
            vec![
                json!({"reasoning_content": "je réfléchis"}),
                json!({"tool_calls": [{"index": 0, "id": "c1", "type": "function", "function": {"name": name, "arguments": x}}]}),
                json!({"tool_calls": [{"index": 0, "function": {"arguments": y}}]}),
            ]
        };
        if last["role"] == "tool" {
            sse(&mut w, vec![json!({"content": "fait : "}), json!({"content": last["content"].as_str().unwrap_or("")})]);
        } else if said.contains("écris") {
            sse(&mut w, call("write_file", json!({"path": "essai.txt", "content": "bonjour"})));
        } else if said.contains("mcp") {
            sse(&mut w, call("cortex_memory_search", json!({"query": "korin"})));
        } else if said.contains("401") {
            let b = json!({"error": {"message": "Incorrect API key provided"}}).to_string();
            w.write_all(format!("HTTP/1.1 401 Unauthorized\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{b}", b.len()).as_bytes()).unwrap();
        } else {
            let n = body["messages"].as_array().unwrap().len();
            let b = json!({"choices": [{"index": 0, "message": {"role": "assistant", "content": format!("entier ({n} messages)")}}], "usage": {"prompt_tokens": 3, "completion_tokens": 2}}).to_string();
            w.write_all(format!("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{b}", b.len()).as_bytes()).unwrap();
        }
    }
}

#[cfg(not(target_os = "korin"))]
fn openai_session() {
    let (url, seen) = oai::serve();
    let dir = std::env::temp_dir().join(format!("cortex-oai-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    std::fs::write(dir.join("brief.md"), "# Mémoire de l'utilisateur (Cortex)\n").unwrap();
    let exe = std::env::current_exe().unwrap().to_string_lossy().into_owned();
    let make = |resume: Option<&str>| {
        let mut s = Spec::new(Engine::OpenAi, url.clone(), &dir);
        s.model = Some("modele-essai".into());
        s.env.push((cortex_agents::spec::OPENAI_KEY.into(), "cle-factice".into()));
        s.session_id = Some("s1".into());
        s.resume = resume.map(str::to_string);
        s.history = Some(dir.join("s1.chat.json"));
        s.system_prompt_file = Some(dir.join("brief.md"));
        s.mcp.push(McpServer { name: "cortex".into(), command: exe.clone(), args: vec![], env: vec![("CORTEX_FAKE".into(), "mcp".into())] });
        s
    };
    let a = Agent::spawn(make(None), None).unwrap();
    // l'écriture : la demande d'accord (le changement montré), accordée
    a.send("écris un fichier", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::Permission(_)));
    match &ev[0] {
        Event::Ready { session, agent, model, mcp } => {
            assert_eq!((session.as_str(), model.as_deref()), ("s1", Some("modele-essai")));
            assert_eq!(agent, "Cortex · cette machine");
            assert_eq!(mcp, &[("cortex".to_string(), "connected".to_string())]);
        }
        e => panic!("Ready attendu : {e:?}"),
    }
    assert!(ev.contains(&Event::Thinking("je réfléchis".into())));
    let Some(Event::Permission(p)) = ev.last() else { unreachable!() };
    assert_eq!((p.tool.name.as_str(), p.tool.title.as_str(), p.tool.kind.as_str()), ("write_file", "Écriture de essai.txt", "edit"));
    assert_eq!(p.tool.diff.as_ref().map(|d| d.new.as_str()), Some("bonjour"));
    assert_eq!(p.options.iter().map(|o| o.kind).collect::<Vec<_>>(), [PermKind::AllowOnce, PermKind::AllowAlways, PermKind::RejectOnce]);
    a.answer(&p.request, "allow_once", None).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert_eq!(std::fs::read_to_string(dir.join("essai.txt")).unwrap(), "bonjour");
    assert!(text(&ev).starts_with("fait : écrit : "), "{ev:?}");
    assert!(matches!(ev.last(), Some(Event::TurnEnd { stop, usage: Some(u) }) if stop == "end_turn" && u.input == 22 && u.output == 8), "{ev:?}");
    // un outil de la mémoire, sans demander
    a.send("mcp", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    let t = ev.iter().rev().find_map(|e| if let Event::Tool(t) = e { Some(t) } else { None }).unwrap();
    assert_eq!((t.memory_tool(), t.status, t.output.as_str()), (Some("memory_search"), ToolStatus::Done, "[trouvé : korin]"));
    assert!(!ev.iter().any(|e| matches!(e, Event::Permission(_))));
    // le refus, et ce que l'utilisateur en dit
    a.send("écris encore", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::Permission(_)));
    let Some(Event::Permission(p)) = ev.last() else { unreachable!() };
    a.answer(&p.request, "reject_once", Some("pas maintenant")).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert_eq!(text(&ev), "fait : Refusé par l'utilisateur : pas maintenant");
    // une réponse sans flux ; une erreur du point d'accès
    a.send("json", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert_eq!(text(&ev), "entier (14 messages)");
    a.send("401", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert!(ev.contains(&Event::Error("le point d'accès répond 401 : Incorrect API key provided".into())), "{ev:?}");
    drop(a);
    {
        let seen = seen.lock().unwrap();
        assert!(seen.iter().all(|(auth, _)| auth == "Bearer cle-factice"));
        let first = &seen[0].1;
        assert_eq!((first["model"].as_str(), first["stream"].as_bool()), (Some("modele-essai"), Some(true)));
        assert!(first["messages"][0]["content"].as_str().unwrap().contains("Mémoire de l'utilisateur (Cortex)"));
        let tools: Vec<&str> = first["tools"].as_array().unwrap().iter().map(|t| t["function"]["name"].as_str().unwrap()).collect();
        assert!(tools.contains(&"write_file") && tools.contains(&"run_command") && tools.contains(&"cortex_memory_search"), "{tools:?}");
    }
    // la reprise : la conversation gardée revient
    let a = Agent::spawn(make(Some("s1")), None).unwrap();
    a.send("json", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert_eq!(text(&ev), "entier (16 messages)", "{ev:?}");
    drop(a);
    // un point d'accès injoignable
    let mut s = make(None);
    s.program = "http://127.0.0.1:9/v1".into();
    s.mcp.clear();
    let a = Agent::spawn(s, None).unwrap();
    a.send("bonjour", &[]).unwrap();
    let ev = until(&a, |e| matches!(e, Event::TurnEnd { .. }));
    assert!(ev.iter().any(|e| matches!(e, Event::Error(m) if m.starts_with("http://127.0.0.1:9/v1 : "))), "{ev:?}");
    assert!(Agent::spawn(Spec::new(Engine::OpenAi, "ftp://x", &dir), None).is_err());
    let _ = std::fs::remove_dir_all(&dir);
    println!("agent intégré : ok");
}

fn spawn_failure() {
    let s = Spec::new(Engine::Acp, "cortex-agent-qui-nexiste-pas", std::env::temp_dir());
    assert!(Agent::spawn(s, None).is_err());
    println!("lancement impossible : ok");
}

fn main() {
    match std::env::var("CORTEX_FAKE").as_deref() {
        Ok("claude") => return fake_claude(),
        Ok("acp") => return fake_acp(),
        Ok("mcp") => return fake_mcp(),
        _ => {}
    }
    claude_session();
    acp_session();
    #[cfg(not(target_os = "korin"))]
    openai_session();
    spawn_failure();
}
