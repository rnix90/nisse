// SPDX-License-Identifier: GPL-2.0-or-later
//! The provider CLIs (N-921b): OpenAI's Codex, Google's Antigravity CLI and xAI's Grok Build, each signed in as the person.
//!
//! One generic runner (`DriverRunner`) starts a vendor's CLI for a turn, hands it the message on standard input (never on the
//! command line, N-812c), reads its JSON lines and turns them into the daemon's `RunEvent`s. What differs per CLI (its flags,
//! its line format, how it says it is signed out) is a `CliDriver`; the real drivers are N-921c, N-921d and N-921e.
//! `RoutingRunner` picks the runner for a turn from the kind of backend: Claude Code for Max and Ollama, a driver for
//! a provider CLI, and a plain message (never Claude Code) for a provider whose driver is not there.
use std::collections::HashMap;
use std::path::PathBuf;
use std::process::Stdio;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use nisse_config::BackendKind;
use tokio::io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt, BufReader};
use tokio::process::Command;
use tokio::sync::mpsc::Sender;

use crate::runner::{
    finish_with_error, kill_tree, tail_of, AgentRunner, RunEvent, RunRequest, TreeGuard, DEFAULT_HUNG_AFTER,
};

/// What one line of a CLI's output means.
#[derive(Debug, Default, Clone, PartialEq)]
pub struct Parsed {
    pub events: Vec<RunEvent>,
    /// The CLI's own id for the conversation (Codex's thread, Antigravity's and Grok's session): it is what `resume` needs.
    pub session: Option<String>,
}

impl Parsed {
    pub fn events(events: Vec<RunEvent>) -> Parsed {
        Parsed { events, session: None }
    }

    pub fn session(id: &str) -> Parsed {
        Parsed {
            events: Vec::new(),
            session: (!id.is_empty()).then(|| id.to_string()),
        }
    }
}

/// What differs between the vendors' CLIs.
pub trait CliDriver: Send + Sync {
    /// How the person knows it ("Codex"), for messages.
    fn name(&self) -> &'static str;
    /// The command looked up on `PATH`.
    fn binary(&self) -> &'static str;
    /// The arguments for one turn. `provider_session` is the CLI's own id for this conversation once a turn has given
    /// one; the message is not among the arguments (it goes on standard input).
    fn args(&self, req: &RunRequest, provider_session: Option<&str>) -> Vec<String>;
    /// The same, with a line of instructions for the AI to carry (the person's experience, N-925i) when there is one. A CLI that has a way to take extra
    /// instructions says how; the default ignores the line, so a CLI without one runs exactly as before.
    fn args_with(&self, req: &RunRequest, provider_session: Option<&str>, _instructions: Option<&str>) -> Vec<String> {
        self.args(req, provider_session)
    }
    /// Called before every turn, for a CLI whose guard is a file in the person's home that has to be kept in place (Antigravity's hooks).
    fn prepare(&self) {}
    /// What goes on the CLI's standard input for this message. By default the message itself; a CLI that wants it wrapped (Antigravity's stream-json) says how.
    fn stdin_message(&self, prompt: &str) -> String {
        prompt.to_string()
    }
    /// One line of the CLI's standard output.
    fn parse_line(&self, line: &str) -> Parsed;
    /// Whether this exit and this standard error mean "not signed in".
    fn signed_out(&self, exit_code: Option<i32>, stderr: &str) -> bool;
}

/// Runs one provider CLI per turn.
pub struct DriverRunner {
    driver: Arc<dyn CliDriver>,
    binary: Option<PathBuf>,
    hung_after: Duration,
    state_file: Option<PathBuf>,
    sessions: Mutex<HashMap<String, String>>,
    /// Where this person's experience is read from, for the line the AI is told about it (N-925i).
    experience: nisse_experience::Paths,
}

impl DriverRunner {
    pub fn new(driver: Arc<dyn CliDriver>) -> DriverRunner {
        DriverRunner {
            driver,
            binary: None,
            hung_after: DEFAULT_HUNG_AFTER,
            state_file: None,
            sessions: Mutex::new(HashMap::new()),
            experience: nisse_experience::Paths::from_env(),
        }
    }

    /// Reads the person's experience from these files (tests).
    pub fn with_experience(mut self, paths: nisse_experience::Paths) -> DriverRunner {
        self.experience = paths;
        self
    }

    /// The CLI at this path instead of the one on `PATH`.
    pub fn with_binary(mut self, path: impl Into<PathBuf>) -> DriverRunner {
        self.binary = Some(path.into());
        self
    }

    /// A CLI with no output for this long is stopped.
    pub fn with_hung_after(mut self, after: Duration) -> DriverRunner {
        self.hung_after = after;
        self
    }

    /// Remember the CLIs' own session ids in this file, so a turn after a daemon restart still resumes. The file holds
    /// ids only: never a message.
    pub fn with_state_file(mut self, path: impl Into<PathBuf>) -> DriverRunner {
        let path = path.into();
        if let Ok(text) = std::fs::read_to_string(&path) {
            if let Ok(map) = serde_json::from_str::<HashMap<String, String>>(&text) {
                self.sessions = Mutex::new(map);
            }
        }
        self.state_file = Some(path);
        self
    }

    fn remember(&self, session: &str, provider: &str) {
        let snapshot = {
            let mut map = self.sessions.lock().unwrap_or_else(|p| p.into_inner());
            if map.get(session).map(String::as_str) == Some(provider) {
                return;
            }
            map.insert(session.to_string(), provider.to_string());
            map.clone()
        };
        let Some(path) = &self.state_file else { return };
        let Ok(text) = serde_json::to_string(&snapshot) else { return };
        let tmp = path.with_extension("tmp");
        if let Some(dir) = path.parent() {
            let _ = std::fs::create_dir_all(dir);
        }
        if std::fs::write(&tmp, text).is_ok() {
            let _ = std::fs::rename(&tmp, path);
        }
    }

    fn provider_session(&self, session: &str) -> Option<String> {
        self.sessions.lock().unwrap_or_else(|p| p.into_inner()).get(session).cloned()
    }
}

#[async_trait]
impl AgentRunner for DriverRunner {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        let name = self.driver.name();
        let known = if req.resume { self.provider_session(&req.session_id) } else { None };
        self.driver.prepare();
        let mut cmd = match &self.binary {
            Some(path) => Command::new(path),
            None => Command::new(self.driver.binary()),
        };
        // the person's experience (N-925i): the Windows-like one is told to the AI as the Claude Code runs are (N-925e); Unix-like adds nothing
        let line = nisse_experience::prompt_line(self.experience.effective().0);
        cmd.args(self.driver.args_with(&req, known.as_deref(), line));
        cmd.envs(req.env.iter().map(|(k, v)| (k.as_str(), v.as_str())));
        // The machine-wide audit hook skips runs that carry this (N-226), as for Claude Code runs.
        cmd.env("NISSE_SESSION", &req.session_id);
        // Its own process group, so stopping it also stops the tools it started.
        cmd.stdin(Stdio::piped())
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .process_group(0);
        let mut child = match cmd.spawn() {
            Ok(child) => child,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => {
                return finish_with_error(&tx, format!("{name} is not installed yet.")).await;
            }
            Err(e) => return finish_with_error(&tx, format!("cannot start {name}: {e}")).await,
        };
        let pgid = child.id().map_or(0, |pid| pid as i32);
        let mut guard = TreeGuard((pgid > 0).then_some(pgid));
        // The message goes in on standard input and the pipe is closed after it, so the CLI never waits for more.
        if let Some(mut stdin) = child.stdin.take() {
            let message = self.driver.stdin_message(&req.prompt);
            tokio::spawn(async move {
                let _ = stdin.write_all(message.as_bytes()).await;
            });
        }
        let stderr_tail = child.stderr.take().map(|err| {
            tokio::spawn(async move {
                let mut bytes = Vec::new();
                let _ = err.take(1_000_000).read_to_end(&mut bytes).await;
                tail_of(&bytes)
            })
        });
        let mut lines = child.stdout.take().map(|out| BufReader::new(out).lines());
        let mut started = false;
        // a CLI that already said what went wrong (its own error line) is not followed by a second, generic message
        let mut reported_error = false;
        loop {
            let next = match lines.as_mut() {
                Some(lines) => tokio::time::timeout(self.hung_after, lines.next_line()).await,
                None => break,
            };
            match next {
                Err(_) => {
                    kill_tree(&mut child, pgid).await;
                    guard.disarm();
                    let minutes = self.hung_after.as_secs().div_ceil(60).max(1);
                    let unit = if minutes == 1 { "minute" } else { "minutes" };
                    return finish_with_error(&tx, format!("{name} did not respond for {minutes} {unit} and was stopped."))
                        .await;
                }
                Ok(Ok(Some(line))) => {
                    let parsed = self.driver.parse_line(&line);
                    if let Some(id) = &parsed.session {
                        self.remember(&req.session_id, id);
                        if !started {
                            started = true;
                            if tx.send(RunEvent::Started).await.is_err() {
                                return;
                            }
                        }
                    }
                    for event in parsed.events {
                        reported_error |= matches!(event, RunEvent::Error(_));
                        if tx.send(event).await.is_err() {
                            return; // nobody is listening: the guard stops the process group
                        }
                    }
                }
                Ok(_) => break,
            }
        }
        let status = child.wait().await;
        guard.disarm();
        match status {
            Ok(status) if status.success() => {
                let _ = tx.send(RunEvent::Done).await;
            }
            Ok(status) => {
                let tail = match stderr_tail {
                    Some(handle) => handle.await.unwrap_or_default(),
                    None => String::new(),
                };
                if self.driver.signed_out(status.code(), &tail) {
                    return finish_with_error(
                        &tx,
                        format!("{name} is not signed in. Sign in from Settings, then try again."),
                    )
                    .await;
                }
                if reported_error {
                    let _ = tx.send(RunEvent::Done).await;
                    return;
                }
                let how = status.code().map_or_else(
                    || "was killed by a signal".to_string(),
                    |c| format!("exited with status {c}"),
                );
                let detail = if tail.is_empty() { String::new() } else { format!(": {tail}") };
                finish_with_error(&tx, format!("{name} {how}{detail}.")).await;
            }
            Err(e) => finish_with_error(&tx, format!("lost track of {name}: {e}")).await,
        }
    }
}

/// Picks the runner for a turn from the kind of backend it goes to.
pub struct RoutingRunner {
    claude: Arc<dyn AgentRunner>,
    drivers: HashMap<BackendKind, Arc<dyn AgentRunner>>,
}

impl RoutingRunner {
    /// `claude` serves Max and Ollama backends (Claude Code, pointed by its environment).
    pub fn new(claude: Arc<dyn AgentRunner>) -> RoutingRunner {
        RoutingRunner {
            claude,
            drivers: HashMap::new(),
        }
    }

    /// The runner for one provider kind.
    pub fn with_driver(mut self, kind: BackendKind, runner: Arc<dyn AgentRunner>) -> RoutingRunner {
        self.drivers.insert(kind, runner);
        self
    }
}

#[async_trait]
impl AgentRunner for RoutingRunner {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        if !req.kind.is_provider_cli() {
            return self.claude.run(req, tx).await;
        }
        match self.drivers.get(&req.kind) {
            Some(runner) => runner.run(req, tx).await,
            // Never fall back to Claude Code here: that would send the work to a company the person did not pick.
            None => {
                let kind = req.kind.as_str();
                finish_with_error(&tx, format!("The {kind} provider is not set up in this version yet.")).await;
            }
        }
    }

    async fn usage_report(&self) -> Option<String> {
        self.claude.usage_report().await
    }
}
