//! Un client MCP sur stdio (JSON-RPC 2.0, une ligne par message), pour l'agent intégré : `cortex mcp` et ses outils
//! memory_*. Synchrone : un appel à la fois, depuis le fil de l'agent.

use std::io::{BufRead, BufReader, Write};
use std::process::{Child, ChildStdin, ChildStdout, Command, Stdio};

use serde_json::{json, Value};

use crate::McpServer;

pub(crate) struct Client {
    pub name: String,
    child: Child,
    stdin: ChildStdin,
    out: BufReader<ChildStdout>,
    next: u64,
    /// ses outils, tels que `tools/list` les donne
    pub tools: Vec<Value>,
}

impl Client {
    pub fn start(s: &McpServer, cwd: &std::path::Path) -> Result<Client, String> {
        let (program, pre) = crate::prep::launcher(&s.command);
        let mut cmd = Command::new(&program);
        cmd.args(&pre).args(&s.args).current_dir(cwd).stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::null());
        for (k, v) in &s.env {
            cmd.env(k, v);
        }
        #[cfg(windows)]
        {
            use std::os::windows::process::CommandExt;
            cmd.creation_flags(0x0800_0000);
        }
        let mut child = cmd.spawn().map_err(|e| format!("{} : {e}", s.command))?;
        let (Some(stdin), Some(out)) = (child.stdin.take(), child.stdout.take()) else {
            let _ = child.kill();
            return Err("tubes du serveur MCP".into());
        };
        let mut c = Client { name: s.name.clone(), child, stdin, out: BufReader::new(out), next: 1, tools: Vec::new() };
        c.call("initialize", json!({"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "cortex", "version": env!("CARGO_PKG_VERSION")}}))?;
        c.notify("notifications/initialized")?;
        let r = c.call("tools/list", json!({}))?;
        c.tools = r["tools"].as_array().cloned().unwrap_or_default();
        Ok(c)
    }

    fn write(&mut self, v: &Value) -> Result<(), String> {
        let mut line = v.to_string();
        line.push('\n');
        self.stdin.write_all(line.as_bytes()).and_then(|_| self.stdin.flush()).map_err(|e| format!("MCP {} : {e}", self.name))
    }

    fn notify(&mut self, method: &str) -> Result<(), String> {
        self.write(&json!({"jsonrpc": "2.0", "method": method}))
    }

    pub fn call(&mut self, method: &str, params: Value) -> Result<Value, String> {
        let id = self.next;
        self.next += 1;
        self.write(&json!({"jsonrpc": "2.0", "id": id, "method": method, "params": params}))?;
        let mut line = String::new();
        loop {
            line.clear();
            if self.out.read_line(&mut line).map_err(|e| format!("MCP {} : {e}", self.name))? == 0 {
                return Err(format!("MCP {} : le serveur s'est arrêté", self.name));
            }
            let Ok(v) = serde_json::from_str::<Value>(line.trim()) else { continue };
            if v["id"].as_u64() != Some(id) {
                continue; // (une notification, ou une demande du serveur : rien à en faire ici)
            }
            if let Some(e) = v.get("error") {
                return Err(e["message"].as_str().unwrap_or("erreur").to_string());
            }
            return Ok(v["result"].clone());
        }
    }

    /// Un outil : son texte, et s'il a échoué.
    pub fn tool(&mut self, name: &str, args: Value) -> (String, bool) {
        match self.call("tools/call", json!({"name": name, "arguments": args})) {
            Ok(r) => {
                let text: Vec<&str> = r["content"].as_array().map(|a| a.iter().filter_map(|c| c["text"].as_str()).collect()).unwrap_or_default();
                (text.join("\n"), r["isError"] == true)
            }
            Err(e) => (e, true),
        }
    }
}

impl Drop for Client {
    fn drop(&mut self) {
        let _ = self.child.kill();
        let _ = self.child.wait();
    }
}
