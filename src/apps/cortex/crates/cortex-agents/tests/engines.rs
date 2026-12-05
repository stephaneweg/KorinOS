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

fn spawn_failure() {
    let s = Spec::new(Engine::Acp, "cortex-agent-qui-nexiste-pas", std::env::temp_dir());
    assert!(Agent::spawn(s, None).is_err());
    println!("lancement impossible : ok");
}

fn main() {
    match std::env::var("CORTEX_FAKE").as_deref() {
        Ok("claude") => return fake_claude(),
        Ok("acp") => return fake_acp(),
        _ => {}
    }
    claude_session();
    acp_session();
    spawn_failure();
}
