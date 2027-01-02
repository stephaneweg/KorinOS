//! Le process de l'agent : ses trois tubes, un thread par tube de sortie, l'arrêt.

use std::collections::VecDeque;
use std::io::{BufRead, BufReader, Write};
use std::process::{Child, ChildStderr, ChildStdin, ChildStdout, Command, Stdio};
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::mpsc::Sender;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use crate::{Event, Spec, Waker};

/// Où vont les événements.
#[derive(Clone)]
pub(crate) struct Sink {
    tx: Sender<Event>,
    waker: Option<Waker>,
}

impl Sink {
    pub fn new(tx: Sender<Event>, waker: Option<Waker>) -> Sink {
        Sink { tx, waker }
    }
    pub fn send(&self, e: Event) {
        let _ = self.tx.send(e);
        if let Some(w) = &self.waker {
            w();
        }
    }
}

const TAIL: usize = 40;

/// Le process.
#[derive(Clone)]
pub(crate) struct Proc {
    child: Arc<Mutex<Child>>,
    stdin: Arc<Mutex<Option<ChildStdin>>>,
    alive: Arc<AtomicBool>,
    /// il mène son groupe : l'arrêter arrête aussi les commandes qu'il a lancées (personne n'est là pour les voir)
    group: bool,
}

#[cfg(unix)]
fn kill_group(pid: u32) {
    unsafe extern "C" {
        fn kill(pid: i32, sig: i32) -> i32;
    }
    if let Ok(p) = i32::try_from(pid) {
        // SAFETY: un appel à la libc, sans mémoire ; `p` mène un groupe que nous avons créé (process_group).
        unsafe { kill(-p, 9) };
    }
}

#[cfg(not(unix))]
fn kill_group(_pid: u32) {}

impl Proc {
    pub fn spawn(spec: &Spec, args: &[String]) -> Result<(Proc, ChildStdout, ChildStderr), String> {
        let (program, pre) = crate::prep::launcher(&spec.program);
        let mut cmd = Command::new(&program);
        cmd.args(&pre).args(args).current_dir(&spec.cwd).stdin(Stdio::piped()).stdout(Stdio::piped()).stderr(Stdio::piped());
        for k in &spec.env_remove {
            cmd.env_remove(k);
        }
        for (k, v) in &spec.env {
            cmd.env(k, v);
        }
        let group = cfg!(unix) && spec.envelope.as_ref().is_some_and(|e| e.unattended);
        #[cfg(unix)]
        if group {
            use std::os::unix::process::CommandExt;
            cmd.process_group(0);
        }
        #[cfg(windows)]
        {
            // (une app de fenêtre : pas de console qui s'ouvre pour l'agent)
            use std::os::windows::process::CommandExt;
            cmd.creation_flags(0x0800_0000);
        }
        let mut child = cmd.spawn().map_err(|e| format!("{} : {e}", spec.program))?;
        let (Some(stdin), Some(stdout), Some(stderr)) = (child.stdin.take(), child.stdout.take(), child.stderr.take())
        else {
            let _ = child.kill();
            return Err("tubes du process".into());
        };
        let p = Proc {
            child: Arc::new(Mutex::new(child)),
            stdin: Arc::new(Mutex::new(Some(stdin))),
            alive: Arc::new(AtomicBool::new(true)),
            group,
        };
        Ok((p, stdout, stderr))
    }

    /// Les deux lecteurs : chaque ligne de stdout à `line` ; à la fin, le code du process et la fin de stderr
    /// ([`Event::Exited`]), après `done`.
    pub fn read(
        &self,
        stdout: ChildStdout,
        stderr: ChildStderr,
        sink: Sink,
        mut line: impl FnMut(&str) + Send + 'static,
        done: impl FnOnce() + Send + 'static,
    ) {
        let tail = Arc::new(Mutex::new(VecDeque::new()));
        let t2 = tail.clone();
        let err = std::thread::spawn(move || {
            let mut r = BufReader::new(stderr);
            let mut buf = Vec::new();
            loop {
                buf.clear();
                match r.read_until(b'\n', &mut buf) {
                    Ok(0) | Err(_) => break,
                    Ok(_) => {
                        let mut t = t2.lock().unwrap();
                        t.push_back(String::from_utf8_lossy(&buf).trim_end().to_string());
                        if t.len() > TAIL {
                            t.pop_front();
                        }
                    }
                }
            }
        });
        let me = self.clone();
        std::thread::spawn(move || {
            let mut r = BufReader::new(stdout);
            let mut buf = Vec::new();
            loop {
                buf.clear();
                match r.read_until(b'\n', &mut buf) {
                    Ok(0) | Err(_) => break,
                    Ok(_) => {
                        let s = String::from_utf8_lossy(&buf);
                        let s = s.trim();
                        if !s.is_empty() {
                            line(s);
                        }
                    }
                }
            }
            *me.stdin.lock().unwrap() = None;
            let code = me.wait();
            let _ = err.join();
            me.alive.store(false, Ordering::SeqCst);
            done();
            let tail = tail.lock().unwrap().iter().cloned().collect::<Vec<_>>().join("\n");
            sink.send(Event::Exited { code, tail });
        });
    }

    /// Attend la fin du process sans garder le verrou (`kill` peut le prendre entre-temps).
    fn wait(&self) -> Option<i32> {
        loop {
            match self.child.lock().unwrap().try_wait() {
                Ok(Some(st)) => return st.code(),
                Ok(None) => {}
                Err(_) => return None,
            }
            std::thread::sleep(Duration::from_millis(20));
        }
    }

    /// Une ligne JSON sur stdin.
    pub fn write(&self, v: &serde_json::Value) -> Result<(), String> {
        let mut g = self.stdin.lock().unwrap();
        let Some(w) = g.as_mut() else { return Err("l'agent s'est arrêté".into()) };
        let mut s = serde_json::to_string(v).map_err(|e| e.to_string())?;
        s.push('\n');
        w.write_all(s.as_bytes()).and_then(|_| w.flush()).map_err(|e| format!("écriture vers l'agent : {e}"))
    }

    pub fn kill(&self) {
        *self.stdin.lock().unwrap() = None;
        if self.alive.load(Ordering::SeqCst) {
            let mut c = self.child.lock().unwrap();
            if self.group {
                kill_group(c.id());
            }
            let _ = c.kill();
        }
    }

    pub fn running(&self) -> bool {
        self.alive.load(Ordering::SeqCst)
    }
}
