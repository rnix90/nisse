// SPDX-License-Identifier: GPL-2.0-or-later
//! The `org.nisse.Daemon1` D-Bus interface the panel talks to.
//!
//! Each session runs one turn at a time: a message that arrives while a turn is running is queued and runs after it.
//! `Cancel` aborts the running turn (dropping the runner future, which kills the CLI) and drops the queue.

use std::collections::{HashMap, HashSet, VecDeque};
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::Arc;

use nisse_audit::{now_rfc3339, AuditLog, AuditRecord};
use nisse_config::{claude_env_with_key, load, Authority, Backend, BackendKind, Category, Config, ConfigError};
use tokio::sync::{mpsc, Mutex};
use tokio::task::AbortHandle;
use uuid::Uuid;
use zbus::{interface, object_server::SignalEmitter};

use crate::approvals::{Approval, ApprovalQueue, ApprovalState, DecideError, NewApproval};
use crate::backend::{HealthOptions, NetworkProber, Prober, Resolver};
use crate::devices::{Device, DeviceRegistry, PairError, Role, SignedRequest};
use crate::events::EventLog;
use crate::killswitch::KillSwitch;
use crate::remote::{RemoteAccess, RemoteOptions};
use crate::runner::{AgentRunner, ApprovalHook, RunEvent, RunRequest};
use crate::snapshots::{close_turn, is_read_only_tool, no_snapshot_notice, NoSnapshot, SnapshotTool};
use crate::state::{Keep, SessionStore};
use crate::undo::{apply_undos, build_entries, UndoTool};
use crate::usage::{parse_usage_text, UsageTracker};
use nisse_proto::{EventKind, Session};

/// What one session is doing right now (in memory only; only the started flag is persisted).
#[derive(Default)]
struct RunState {
    running: bool,
    /// Messages that arrived while a turn was running, oldest first.
    queue: VecDeque<String>,
    /// Stops the driver task of the running turn.
    abort: Option<AbortHandle>,
    /// Bumped on every start and cancel so a driver that was cancelled never touches newer state.
    generation: u64,
}

/// The snapshot pair of one turn (N-306). `finish` closes it with the turn; a batch dropped without that (the turn was
/// cancelled) is closed in the background, and always with a post snapshot, because a cancelled turn may have changed
/// things whose tool event was never read.
struct Batch {
    core: Core,
    tool: Arc<dyn SnapshotTool>,
    session: String,
    pre: u64,
    /// Set when the turn calls a tool that can change the computer.
    mutated: Arc<AtomicBool>,
    finished: bool,
}

impl Batch {
    /// A turn that changed things gets its post snapshot (both ids go in one audit record); a turn that only read gets its
    /// pre snapshot removed again.
    async fn close(core: &Core, tool: &Arc<dyn SnapshotTool>, session: &str, pre: u64, mutated: bool) {
        let detail = close_turn(tool.as_ref(), session, pre, mutated).await;
        core.audit(Some(session), "daemon", "snapshot", detail);
    }

    async fn finish(mut self) {
        self.finished = true;
        let mutated = self.mutated.load(Ordering::SeqCst);
        Batch::close(&self.core, &self.tool, &self.session, self.pre, mutated).await;
    }
}

impl Drop for Batch {
    fn drop(&mut self) {
        if self.finished {
            return;
        }
        if let Ok(handle) = tokio::runtime::Handle::try_current() {
            let (core, tool, session, pre) = (
                self.core.clone(),
                Arc::clone(&self.tool),
                self.session.clone(),
                self.pre,
            );
            handle.spawn(async move { Batch::close(&core, &tool, &session, pre, true).await });
        }
    }
}

/// Everything a turn needs; cheap to clone into the driver task.
#[derive(Clone)]
struct Core {
    runner: Arc<dyn AgentRunner>,
    config_path: PathBuf,
    /// The system's default eye, set at first boot (N-621).
    system_eye: PathBuf,
    audit_path: PathBuf,
    /// session id -> whether Claude Code has started it (later messages resume instead of starting)
    sessions: Arc<SessionStore>,
    /// Things the AI wants to do that need a person's yes (N-203).
    approvals: Arc<ApprovalQueue>,
    /// The per-machine remote access switch (N-209); `None` when the daemon was built without it.
    remote: Option<Arc<RemoteAccess>>,
    /// Decides which backend a turn really goes to when one may be away (N-212, N-213).
    resolver: Arc<Resolver>,
    /// The system's default backends file, used when the person has none (N-923d); `None` in tests, so a computer's own file never leaks in.
    system_config: Option<PathBuf>,
    /// The sessions already told that the AI is working offline, so the line is said once per spell offline (N-923d).
    offline_told: Arc<std::sync::Mutex<HashSet<String>>>,
    /// The sessions already told that their model has no tools (N-923k).
    chat_only_told: Arc<std::sync::Mutex<HashSet<String>>>,
    /// The account's limit windows and the tokens used per backend (N-214).
    usage: Arc<UsageTracker>,
    /// "AI activity is stopped" (N-215): while on, nothing new runs.
    kill: Arc<KillSwitch>,
    /// The screen service's socket (N-621); `None` when the daemon was built without it.
    screen_socket: Option<PathBuf>,
    /// Held while the screen service is told of the kill switch, so that a late retry cannot overtake a newer word.
    screen_order: Arc<tokio::sync::Mutex<()>>,
    /// Touched by the screen service while this account's AI uses the screen.
    screen_mark: Option<PathBuf>,
    /// The items of the AI Native shell's Actions column (N-940); none when the shell is not in use.
    inbox: Option<Arc<std::sync::Mutex<nisse_inbox::Store>>>,
    watch: Option<Arc<std::sync::Mutex<nisse_inbox::watchlist::WatchList>>>,
    /// The watch list and widget choices with the times they were made, shared with a paired phone (N-940d).
    shared: Option<Arc<std::sync::Mutex<nisse_inbox::setup::SharedSetup>>>,
    /// The entries of the Schedule box (N-940i), and a number that goes up whenever one changes: `EntriesChanged` and a device that waits both follow it.
    schedule: Option<Arc<std::sync::Mutex<nisse_inbox::schedule::Schedule>>>,
    entries_news: Arc<tokio::sync::watch::Sender<u64>>,
    /// Woken whenever an item changed, so a device that waits for news gets it at once.
    items_news: Arc<tokio::sync::Notify>,
    /// The port paired devices use, on a private network only (N-940d).
    sync: Option<Arc<crate::syncport::SyncPort>>,
    /// The "Change This" request that is open, if any (N-940), and the folder each such session is confined to.
    changes: Option<Arc<std::sync::Mutex<nisse_inbox::change::ChangeManager>>>,
    /// The person's own version of the desktop, the section `shell` (N-940g); none where "Change This" may not go that far.
    own_shell: Option<Arc<nisse_shellmode::own_shell::OwnShell>>,
    /// The file holding the person's answer to "may a cloud AI read the windows you watch?" (N-940).
    watch_choice: Option<PathBuf>,
    /// Held while messages are compared for a device: one at a time.
    comparing: Arc<tokio::sync::Mutex<()>>,
    confine: Arc<std::sync::Mutex<HashMap<String, PathBuf>>>,
    /// What the first-boot fetch of Claude Code last said (N-218).
    fetch_status: PathBuf,
    /// What `nisse-win-run` is doing for Windows programs: one word in a file (N-927g).
    windows_status: PathBuf,
    /// What happened in each session, numbered per session, so a client that dropped off can catch up (N-220).
    events: Arc<EventLog>,
    /// The paired devices (N-221): who may call the daemon from outside this computer, and with what.
    devices: Arc<DeviceRegistry>,
    runs: Arc<Mutex<HashMap<String, RunState>>>,
    /// The config error already audited, so a file that stays broken is reported once, not on every call.
    config_error: Arc<std::sync::Mutex<Option<String>>>,
    /// Takes the snapshot pair around each turn (N-306); `None` when the daemon was built without it.
    snapshots: Option<Arc<dyn SnapshotTool>>,
    /// Lists the snapshots nisse made and puts the system back to one (N-311); `None` when the daemon was built without it.
    undo: Option<Arc<dyn UndoTool>>,
    /// The sessions already told that a turn could not be snapshotted, so the notice is not repeated every turn.
    snapshot_told: Arc<std::sync::Mutex<HashSet<String>>>,
    /// Where the nisse sudo shim lives; sessions find it first on their PATH when it is installed (N-306a).
    sudo_shim_dir: PathBuf,
    /// The quiet jobs the AI made (N-701), for the panel's list and Stop; `None` when the daemon was built without them.
    jobs: Option<Arc<JobsAccess>>,
    /// The secrets ledger for Settings (N-706); `None` when the daemon was built without it.
    secrets: Option<Arc<SecretsAccess>>,
    /// The AI's asks for a secret, waiting on the person (N-706).
    secret_asks: Arc<SecretAsks>,
    /// The setup from the person's own description (N-708); `None` when the daemon was built without it.
    setup: Option<Arc<SetupFiles>>,
}

/// The approved preamble every setup session gets first (N-707) and where the person's description is kept (N-708).
pub struct SetupFiles {
    preamble: PathBuf,
    prompt: PathBuf,
}

/// Writes `text` to `path` readable by its owner alone, making the folder first.
fn save_private(path: &std::path::Path, text: &str) -> std::io::Result<()> {
    use std::io::Write as _;
    use std::os::unix::fs::OpenOptionsExt as _;
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir)?;
    }
    let mut file = std::fs::OpenOptions::new().write(true).create(true).truncate(true).mode(0o600).open(path)?;
    file.write_all(text.as_bytes())
}

/// What reads the secrets ledger and removes nisse's own secrets (N-706).
pub struct SecretsAccess {
    home: PathBuf,
    runner: std::sync::Mutex<Box<dyn nisse_mcp_core::Runner + Send>>,
}

/// How long an ask for a secret waits for the person before it times out.
const SECRET_ASK_SECS: i64 = 900;

/// One ask for a secret (N-706). The value never comes here: the panel stores it in the wallet itself and answers stored.
#[derive(Clone, serde::Serialize)]
struct SecretAsk {
    id: String,
    name: String,
    why: String,
    session: String,
    asked_at: i64,
    #[serde(skip)]
    answer: Option<String>,
}

#[derive(Default)]
struct SecretAsks {
    asks: std::sync::Mutex<HashMap<String, SecretAsk>>,
    changed: tokio::sync::Notify,
}

fn unix_now() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0)
}

impl SecretAsks {
    fn lock(&self) -> std::sync::MutexGuard<'_, HashMap<String, SecretAsk>> {
        self.asks.lock().unwrap_or_else(|p| p.into_inner())
    }

    /// pending, stored, declined or timed out; None for an id never asked (or long gone).
    fn state(&self, id: &str) -> Option<String> {
        let asks = self.lock();
        let ask = asks.get(id)?;
        Some(match &ask.answer {
            Some(answer) => answer.clone(),
            None if unix_now() - ask.asked_at > SECRET_ASK_SECS => "timed out".into(),
            None => "pending".into(),
        })
    }
}

/// Where the quiet jobs live and what runs systemctl for them (N-701).
pub struct JobsAccess {
    paths: nisse_jobs::Paths,
    runner: std::sync::Mutex<Box<dyn nisse_mcp_core::Runner + Send>>,
}

impl Core {
    /// Passes the kill switch on to the screen service. A failure does not hold up the rest of the switch; it is written
    /// to the audit log and the journal, and the word is said again until it is taken or the switch changes.
    async fn tell_screen(&self, engaged: bool) {
        let Some(socket) = self.screen_socket.clone() else {
            return;
        };
        let turn = self.screen_order.lock().await;
        let Err(error) = crate::screen::tell_stop(&socket, engaged).await else {
            return;
        };
        drop(turn);
        eprintln!("nisse-daemon: screen control was not told of the kill switch: {error}");
        self.audit(
            None,
            "daemon",
            "screen-stop",
            serde_json::json!({ "engaged": engaged, "error": error }),
        );
        let (order, kill) = (self.screen_order.clone(), self.kill.clone());
        tokio::spawn(async move {
            loop {
                tokio::time::sleep(SAY_AGAIN).await;
                let _turn = order.lock().await;
                if kill.is_engaged() != engaged || crate::screen::tell_stop(&socket, engaged).await.is_ok() {
                    return;
                }
            }
        });
    }

    fn audit(&self, session: Option<&str>, actor: &str, kind: &str, detail: serde_json::Value) {
        let record = AuditRecord {
            changed: None,
            ts: now_rfc3339(),
            session: session.map(String::from),
            actor: actor.into(),
            kind: kind.into(),
            source: Some("daemon".into()),
            detail,
        };
        if let Ok(log) = AuditLog::open(&self.audit_path) {
            let _ = log.append(&record);
        }
    }

    /// What the undo list needs to know about the chats: the title of each (`None` for an untitled one) and which have a turn in
    /// progress.
    async fn undo_context(&self) -> (HashMap<String, Option<String>>, HashSet<String>) {
        let titles = self
            .sessions
            .list()
            .await
            .into_iter()
            .map(|info| (info.id, info.title))
            .collect();
        let running = self
            .runs
            .lock()
            .await
            .iter()
            .filter(|(_, r)| r.running)
            .map(|(id, _)| id.clone())
            .collect();
        (titles, running)
    }

    fn events_dir(&self) -> Option<PathBuf> {
        self.events.dir().map(PathBuf::from)
    }

    /// Records an event of a session and announces it (the `SessionEvent` signal carries the protocol `Event` as JSON).
    async fn emit_event(&self, emitter: &SignalEmitter<'_>, session: &str, kind: EventKind) {
        let event = self.events.append(session, kind, now_ms()).await;
        if let Ok(json) = serde_json::to_string(&event) {
            let _ = Daemon::session_event(emitter, session, &json).await;
        }
    }

    // The event signal goes out before the older per-kind signal, so a client that follows events can tell the older one is
    // a repeat of what it already has.
    async fn emit_chunk(&self, emitter: &SignalEmitter<'_>, session: &str, text: &str) {
        self.emit_event(emitter, session, EventKind::Chunk { text: text.to_string() })
            .await;
        let _ = Daemon::message_chunk(emitter, session, text).await;
    }

    /// The wallet's key for an `api` backend (None for every other kind). Only nisse's own code calls this: the value goes to
    /// the turn's environment and nowhere else.
    fn api_key_for(&self, backend: &Backend) -> Result<Option<String>, String> {
        let Some(secret) = backend.key_secret() else { return Ok(None) };
        let missing = || {
            format!(
                "The key for {} is not in the wallet yet. Add it in Settings, then send the message again.",
                backend.name
            )
        };
        let Some(access) = &self.secrets else { return Err(missing()) };
        let mut runner = access.runner.lock().unwrap_or_else(|p| p.into_inner());
        match nisse_secrets::lookup(runner.as_mut(), &secret) {
            Ok(bytes) => {
                let key = String::from_utf8_lossy(&bytes).trim().to_string();
                if key.is_empty() {
                    Err(missing())
                } else {
                    Ok(Some(key))
                }
            }
            Err(_) => Err(missing()),
        }
    }

    /// The environment that points Claude Code at a backend, and for an OpenAI-style provider the gateway that must stay open for as long as the turn (N-921j). With the
    /// gateway the provider's key stays here: the turn's own processes get a password that is good for this port and this turn.
    async fn claude_env_for(&self, backend: &Backend, key: Option<&str>) -> Result<(Vec<(String, String)>, Option<nisse_gateway::Gateway>), String> {
        if backend.style != Some(nisse_config::ApiStyle::OpenAi) {
            return Ok((claude_env_with_key(backend, key), None));
        }
        let provider = nisse_gateway::Provider::new(backend.base_url.as_deref().unwrap_or_default(), backend.model.as_deref().unwrap_or_default(), key.unwrap_or_default());
        let password = format!("{}{}", Uuid::new_v4().simple(), Uuid::new_v4().simple());
        let gateway = nisse_gateway::Gateway::open(provider, password).await.map_err(|e| format!("The gateway for {} could not be opened ({e}).", backend.name))?;
        let here = Backend { base_url: Some(gateway.url.clone()), ..backend.clone() };
        Ok((claude_env_with_key(&here, Some(&gateway.password)), Some(gateway)))
    }

    async fn emit_error(&self, emitter: &SignalEmitter<'_>, session: &str, message: &str) {
        self.emit_event(
            emitter,
            session,
            EventKind::Error {
                message: message.to_string(),
            },
        )
        .await;
        let _ = Daemon::session_error(emitter, session, message).await;
    }

    async fn emit_done(&self, emitter: &SignalEmitter<'_>, session: &str) {
        self.emit_event(emitter, session, EventKind::Done).await;
        let _ = Daemon::session_done(emitter, session).await;
    }

    /// Takes the pre snapshot of a turn (N-306). `None`, with the turn going ahead, when there is none: a machine with
    /// nothing to snapshot is only audited, a snapshot that should have worked is also told to the chat, once per session.
    async fn begin_batch(&self, emitter: &SignalEmitter<'_>, session: &str) -> Option<Batch> {
        let tool = self.snapshots.clone()?;
        match tool.pre(session).await {
            Ok(pre) => {
                self.audit(
                    Some(session),
                    "daemon",
                    "snapshot",
                    serde_json::json!({ "phase": "pre", "snapshot": pre }),
                );
                Some(Batch {
                    core: self.clone(),
                    tool,
                    session: session.to_string(),
                    pre,
                    mutated: Arc::new(AtomicBool::new(false)),
                    finished: false,
                })
            }
            Err(NoSnapshot::Unavailable(reason)) => {
                self.audit(
                    Some(session),
                    "daemon",
                    "snapshot",
                    serde_json::json!({ "phase": "skipped", "reason": reason, "told": false }),
                );
                None
            }
            Err(NoSnapshot::Failed(reason)) => {
                let first = self
                    .snapshot_told
                    .lock()
                    .unwrap_or_else(|e| e.into_inner())
                    .insert(session.to_string());
                self.audit(
                    Some(session),
                    "daemon",
                    "snapshot",
                    serde_json::json!({ "phase": "skipped", "reason": reason, "told": first }),
                );
                if first {
                    let notice = format!("{}\n\n", no_snapshot_notice(&reason));
                    self.emit_chunk(emitter, session, &notice).await;
                }
                None
            }
        }
    }

    /// The line a refused send gets while the kill switch is on.
    fn paused_message(&self) -> String {
        let s = self.kill.status();
        let by = s.by.as_deref().unwrap_or("someone");
        let why = s.reason.map(|r| format!(" ({r})")).unwrap_or_default();
        format!("AI activity is paused: the kill switch was turned on by {by}{why}. Turn it off to continue.")
    }

    async fn refresh_usage(&self) -> bool {
        let Some(text) = self.runner.usage_report().await else {
            return false;
        };
        let windows = parse_usage_text(&text);
        if windows.is_empty() {
            return false;
        }
        self.usage.record_text(&windows, now_secs());
        true
    }

    fn remote(&self) -> zbus::fdo::Result<Arc<RemoteAccess>> {
        self.remote
            .clone()
            .ok_or_else(|| zbus::fdo::Error::Failed("remote access is not set up in this daemon".into()))
    }

    /// Audits a failed save of the sessions file, if there was one.
    fn warn_save(&self, problem: Option<String>) {
        if let Some(problem) = problem {
            self.audit(None, "daemon", "state-warning", serde_json::json!({ "error": problem }));
        }
    }

    /// Records a session in the store; the first failed save (until one succeeds again) is audited.
    async fn remember(&self, session_id: &str, started: bool) {
        if let Some(problem) = self.sessions.set(session_id, started).await {
            self.audit(None, "daemon", "state-warning", serde_json::json!({ "error": problem }));
        }
    }

    /// Which model reads the watched windows (N-940): a capable local model always; a cloud AI only after the person's yes; see `watch::decide_mode`.
    async fn watch_mode(&self) -> crate::watch::ReadMode {
        use crate::watch::{decide_mode, read_choice, LocalModel};
        let config = self.config();
        let local = match config.backends.iter().find(|b| b.kind == BackendKind::Ollama) {
            None => LocalModel::None,
            Some(b) => match self.resolver.tools_state(b).await {
                crate::backend::ToolsState::Allowed => LocalModel::Capable,
                _ => LocalModel::Slow,
            },
        };
        let choice = self.watch_choice.as_deref().map(read_choice).unwrap_or(crate::watch::CloudChoice::Unasked);
        decide_mode(local, choice)
    }

    fn entries_changed(&self) {
        self.entries_news.send_modify(|n| *n += 1);
    }

    /// Whether events are looked for: always, unless the person turned the Schedule box off, here or on a paired device.
    fn wants_schedule(&self) -> bool {
        let off = |s: &nisse_inbox::setup::SharedSetup| s.with_prefix(nisse_inbox::setup::WIDGET).get("schedule") == Some(&false);
        !self.shared.as_ref().and_then(|s| s.lock().ok().map(|s| off(&s))).unwrap_or(false)
    }

    /// Who may read what other people wrote (watched windows, messages), by `watch_mode`; None while nobody may. Never an AI that cannot be run without its tools.
    fn reader(&self, config: &Config, mode: crate::watch::ReadMode) -> Option<Backend> {
        let local = config.backends.iter().find(|b| b.kind == BackendKind::Ollama).cloned();
        let cloud = || {
            let fits = |b: &&Backend| b.kind != BackendKind::Ollama && has_no_tools(b.kind);
            Some(config.backend_for(Category::Chat)).filter(fits).or_else(|| config.backends.iter().find(fits)).cloned()
        };
        match mode {
            mode if !mode.reads() => None,
            crate::watch::ReadMode::Cloud => cloud().or(local),
            _ => local,
        }
    }

    /// One short question to a model with no tools, answered in one piece (the watcher's summaries). None when it fails or says nothing.
    async fn one_shot(&self, backend: &Backend, prompt: String) -> Option<String> {
        let mut switch = self.kill.subscribe();
        let stopped = async {
            while !self.kill.is_engaged() {
                if switch.changed().await.is_err() {
                    std::future::pending::<()>().await;
                }
            }
        };
        tokio::select! {
            answer = self.one_shot_inner(backend, prompt) => answer,
            () = stopped => None,
        }
    }

    async fn one_shot_inner(&self, backend: &Backend, prompt: String) -> Option<String> {
        if !has_no_tools(backend.kind) {
            return None;
        }
        // straight to a local model: through Claude Code it would read that program's long introduction first, minutes on a small computer
        if backend.kind == BackendKind::Ollama && backend.endpoint().is_some_and(|e| !e.tls) {
            let answer = tokio::time::timeout(LOCAL_ANSWER, crate::local_chat::once(backend, &prompt)).await.unwrap_or_else(|_| Err("it took too long".into()));
            return answer.map_err(|why| eprintln!("nisse-daemon: the local model did not answer a question about a window or a message: {why}")).ok();
        }
        let key = self.api_key_for(backend).ok()?;
        let (env, _gateway) = self.claude_env_for(backend, key.as_deref()).await.ok()?;
        let request = RunRequest {
            session_id: Uuid::new_v4().to_string(),
            prompt,
            kind: backend.kind,
            model: backend.model.clone(),
            chat_only: true,
            env,
            resume: false,
            authority: Authority::Supervised,
            approvals: None,
        };
        let (tx, mut rx) = mpsc::channel(32);
        let runner = Arc::clone(&self.runner);
        let produce = async move { runner.run(request, tx).await };
        let consume = async {
            let mut text = String::new();
            while let Some(event) = rx.recv().await {
                match event {
                    RunEvent::Text(chunk) => text.push_str(&chunk),
                    RunEvent::Error(_) => return None,
                    RunEvent::Done => break,
                    _ => {}
                }
            }
            Some(text)
        };
        let (_, text) = tokio::time::timeout(std::time::Duration::from_secs(180), async { tokio::join!(produce, consume) }).await.ok()?;
        text.filter(|t| !t.trim().is_empty())
    }

    /// What a person with no backends file gets: the system's default when this daemon has one, else the Max account alone.
    fn default_config(&self) -> Config {
        match &self.system_config {
            Some(path) => nisse_config::default_config_from(path),
            None => Config::default_max(),
        }
    }

    /// The configured backends, or the Max default when the file is missing or broken (broken is audited).
    fn config(&self) -> Config {
        let loaded = load(&self.config_path);
        let problem = match &loaded {
            Err(ConfigError::NotFound) | Ok(_) => None,
            Err(e) => Some(e.to_string()),
        };
        let mut reported = self.config_error.lock().unwrap_or_else(|e| e.into_inner());
        if *reported != problem {
            if let Some(message) = &problem {
                self.audit(
                    None,
                    "daemon",
                    "config-warning",
                    serde_json::json!({ "error": message }),
                );
            }
            *reported = problem;
        }
        drop(reported);
        match loaded {
            Ok(config) => config,
            Err(ConfigError::NotFound) => self.default_config(),
            Err(_) => {
                // A file we cannot read may have said "supervised": fail closed.
                Config {
                    authority: Authority::Supervised,
                    ..Config::default_max()
                }
            }
        }
    }
}

pub struct Daemon {
    core: Core,
}

impl Daemon {
    pub fn new(runner: Arc<dyn AgentRunner>, config_path: PathBuf, audit_path: PathBuf) -> Daemon {
        Daemon {
            core: Core {
                runner,
                config_path,
                system_eye: nisse_config::EYE_DEFAULT.into(),
                audit_path: audit_path.clone(),
                sessions: Arc::new(SessionStore::in_memory()),
                approvals: Arc::new(ApprovalQueue::in_memory().with_audit(audit_path)),
                remote: None,
                resolver: Arc::new(
                    Resolver::new(Arc::new(NetworkProber::default()), HealthOptions::default())
                        .with_connectivity(Arc::new(crate::backend::NmConnectivity::default()))
                        .with_sizer(Arc::new(crate::backend::OllamaSizer::default())),
                ),
                offline_told: Arc::default(),
                chat_only_told: Arc::default(),
                system_config: None,
                usage: Arc::new(UsageTracker::in_memory()),
                kill: Arc::new(KillSwitch::in_memory()),
                screen_socket: None,
                screen_order: Arc::default(),
                screen_mark: None,
                inbox: None,
                watch: None,
                comparing: Arc::default(),
                shared: None,
                items_news: Arc::default(),
                schedule: None,
                entries_news: Arc::new(tokio::sync::watch::Sender::new(0)),
                sync: None,
                changes: None,
                watch_choice: None,
                own_shell: None,
                confine: Arc::default(),
                fetch_status: crate::state::default_fetch_status_path(),
                windows_status: crate::state::default_windows_status_path(),
                events: Arc::new(EventLog::in_memory()),
                devices: Arc::new(DeviceRegistry::in_memory()),
                runs: Arc::new(Mutex::new(HashMap::new())),
                config_error: Arc::new(std::sync::Mutex::new(None)),
                snapshots: None,
                undo: None,
                jobs: None,
                secrets: None,
                secret_asks: Arc::new(SecretAsks::default()),
                setup: None,
                snapshot_told: Arc::new(std::sync::Mutex::new(HashSet::new())),
                sudo_shim_dir: PathBuf::from(crate::sudo::DEFAULT_SHIM_DIR),
            },
        }
    }

    /// Stops the running turn of `session_id` and drops its queued messages. False (and nothing emitted) if the
    /// session was not running; otherwise exactly one `SessionDone` goes out.
    async fn stop_run(&self, session_id: &str, emitter: &SignalEmitter<'_>) -> bool {
        let abort = {
            let mut runs = self.core.runs.lock().await;
            match runs.get_mut(session_id) {
                Some(state) if state.running => {
                    state.running = false;
                    state.queue.clear();
                    state.generation += 1;
                    state.abort.take()
                }
                _ => None,
            }
        };
        let Some(abort) = abort else {
            return false;
        };
        abort.abort();
        self.core.emit_done(emitter, session_id).await;
        true
    }

    /// Keep the session list in `path` so sessions survive a daemon restart. An unreadable file is set aside as
    /// `<path>.bad`, the daemon starts with no sessions, and a `state-warning` audit record says why.
    ///
    /// This is a daemon start, so each session gets what its keep level says (N-208): `always` stays an open tab,
    /// `library` closes its tab but stays listed, `drop` is forgotten. What was done is audited as `sessions-at-boot`.
    pub fn with_system_eye_file(mut self, path: PathBuf) -> Daemon {
        self.core.system_eye = path;
        self
    }

    pub fn with_state_file(mut self, path: PathBuf) -> Daemon {
        let (store, warning, report) = SessionStore::open_at_boot(path);
        self.core.sessions = Arc::new(store);
        if let Some(warning) = warning {
            self.core
                .audit(None, "daemon", "state-warning", serde_json::json!({ "error": warning }));
        }
        if report.kept_open + report.to_library + report.dropped > 0 {
            self.core.audit(
                None,
                "daemon",
                "sessions-at-boot",
                serde_json::json!({
                    "kept_open": report.kept_open,
                    "to_library": report.to_library,
                    "dropped": report.dropped,
                }),
            );
        }
        self
    }

    /// Keep the approvals queue in `path`. Anything still pending in the file expires (the process that was waiting
    /// died with the old daemon); an unreadable file is set aside as `<path>.bad` and a `state-warning` says why.
    pub fn with_approvals_file(mut self, path: PathBuf) -> Daemon {
        let (queue, warning) = ApprovalQueue::open(path, Some(self.core.audit_path.clone()));
        self.core.approvals = Arc::new(queue);
        if let Some(warning) = warning {
            self.core
                .audit(None, "daemon", "state-warning", serde_json::json!({ "error": warning }));
        }
        self
    }

    /// Keep the paired devices in `path` (their public keys, roles and revocations; never a private key or a pairing code).
    pub fn with_devices_file(mut self, path: PathBuf) -> Daemon {
        let (registry, warning) = DeviceRegistry::open(path);
        self.core.devices = Arc::new(registry);
        if let Some(warning) = warning {
            self.core
                .audit(None, "daemon", "state-warning", serde_json::json!({ "error": warning }));
        }
        self
    }

    /// Keep each session's events in `dir` (one file per session) so they survive a daemon restart.
    pub fn with_events_dir(mut self, dir: PathBuf) -> Daemon {
        self.core.events = Arc::new(EventLog::open(dir));
        self
    }

    /// Removes the event files of sessions the daemon no longer knows (dropped at a start, or closed while it was down).
    pub async fn sweep_orphan_events(&self) {
        let known: Vec<String> = self.core.sessions.list().await.into_iter().map(|s| s.id).collect();
        let Some(dir) = self.core.events_dir() else { return };
        let Ok(entries) = std::fs::read_dir(dir) else { return };
        for entry in entries.flatten() {
            let name = entry.file_name().to_string_lossy().to_string();
            if let Some(id) = name.strip_suffix(".jsonl") {
                if !known.iter().any(|k| k == id) {
                    let _ = std::fs::remove_file(entry.path());
                }
            }
        }
    }

    /// Where to read the first-boot fetch status from (tests point it at a scratch file).
    pub fn with_fetch_status_file(mut self, path: PathBuf) -> Daemon {
        self.core.fetch_status = path;
        self
    }

    /// Where to read what Windows programs are doing from (tests point it at a scratch file).
    pub fn with_windows_status_file(mut self, path: PathBuf) -> Daemon {
        self.core.windows_status = path;
        self
    }

    /// Keep the kill switch state in `path`: it stays on across a daemon restart, and a file that cannot be read starts
    /// it ON (and says so in the audit log).
    pub fn with_killswitch_file(mut self, path: PathBuf) -> Daemon {
        let (kill, warning) = KillSwitch::open(path);
        self.core.kill = Arc::new(kill);
        if let Some(warning) = warning {
            self.core
                .audit(None, "daemon", "state-warning", serde_json::json!({ "error": warning }));
        }
        self
    }

    /// The items behind New Messages and To-Do (N-940); the notification monitor adds to the same store.
    pub fn with_inbox(mut self, store: Arc<std::sync::Mutex<nisse_inbox::Store>>) -> Daemon {
        self.core.inbox = Some(store);
        self
    }

    /// The entries of the Schedule box (N-940i); the watcher adds what it finds to the same store.
    pub fn with_schedule(mut self, schedule: Arc<std::sync::Mutex<nisse_inbox::schedule::Schedule>>) -> Daemon {
        self.core.schedule = Some(schedule);
        self
    }

    /// The apps the person put on the watch list (N-940): the only ones whose windows are ever read.
    pub fn with_watchlist(mut self, list: Arc<std::sync::Mutex<nisse_inbox::watchlist::WatchList>>) -> Daemon {
        self.core.watch = Some(list);
        self
    }

    /// The watch list and widget choices a paired phone shares (N-940d). Give it after the watch list: apps already on that list are taken over.
    pub fn with_shared_setup(mut self, mut setup: nisse_inbox::setup::SharedSetup) -> Daemon {
        if let Some(list) = self.core.watch.as_ref().and_then(|w| w.lock().ok()) {
            for app in list.list() {
                setup.found_on(&format!("{}{app}", nisse_inbox::setup::WATCH));
            }
        }
        self.core.shared = Some(Arc::new(std::sync::Mutex::new(setup)));
        self
    }

    /// The port for paired devices (N-940d); `serve_sync` runs it.
    pub fn with_sync(mut self, sync: Arc<crate::syncport::SyncPort>) -> Daemon {
        self.core.sync = Some(sync);
        self
    }

    /// Where the person's answer about cloud reading of watched windows is kept (N-940).
    pub fn with_watch_choice(mut self, file: PathBuf) -> Daemon {
        self.core.watch_choice = Some(file);
        self
    }

    /// What reads the windows of the watched apps: the loop that `main` runs beside the bus.
    pub fn watcher(&self) -> Watcher {
        Watcher { core: self.core.clone() }
    }

    /// "Change This" (N-940): the manager of the one change that may be open, over the shell's sections folder.
    pub fn with_changes(mut self, changes: Arc<std::sync::Mutex<nisse_inbox::change::ChangeManager>>) -> Daemon {
        self.core.changes = Some(changes);
        self
    }

    /// "Change This" for the whole desktop (N-940g, level 3).
    pub fn with_own_shell(mut self, own: nisse_shellmode::own_shell::OwnShell) -> Daemon {
        self.core.own_shell = Some(Arc::new(own));
        self
    }

    /// The file the screen service touches while this account's AI uses the screen (N-621).
    pub fn with_screen_mark(mut self, path: PathBuf) -> Daemon {
        self.core.screen_mark = Some(path);
        self
    }

    /// Where the screen service listens, so that the kill switch reaches it too (N-621).
    pub fn with_screen_socket(mut self, path: PathBuf) -> Daemon {
        self.core.screen_socket = Some(path);
        self
    }

    /// Tells the screen service how the kill switch stands. Call at start: the switch is kept across restarts.
    pub async fn sync_screen_stop(&self) {
        self.core.tell_screen(self.core.kill.is_engaged()).await;
    }

    /// The kill switch, for the code that forwards its changes and starts the remote server at boot.
    pub fn killswitch(&self) -> Arc<KillSwitch> {
        Arc::clone(&self.core.kill)
    }

    /// Keep the usage numbers in `path` so they survive a daemon restart (an unreadable file is set aside and audited).
    pub fn with_usage_file(mut self, path: PathBuf) -> Daemon {
        let (tracker, warning) = UsageTracker::open(path);
        self.core.usage = Arc::new(tracker);
        if let Some(warning) = warning {
            self.core
                .audit(None, "daemon", "state-warning", serde_json::json!({ "error": warning }));
        }
        self
    }

    /// The usage tracker, for the code that forwards its changes as signals.
    pub fn usage(&self) -> Arc<UsageTracker> {
        Arc::clone(&self.core.usage)
    }

    /// A handle that can read `claude -p /usage` and record it, for the code that does so at the daemon's start.
    pub fn usage_refresher(&self) -> UsageRefresher {
        UsageRefresher(self.core.clone())
    }

    /// Names another directory for the nisse sudo shim (tests use a scratch one).
    pub fn with_sudo_shim_dir(mut self, dir: PathBuf) -> Daemon {
        self.core.sudo_shim_dir = dir;
        self
    }

    /// Takes a snapshot pair around every turn (N-306): before it starts, and after it ends if it changed anything.
    pub fn with_snapshots(mut self, tool: Arc<dyn SnapshotTool>) -> Daemon {
        self.core.snapshots = Some(tool);
        self
    }

    /// Lets a person list the snapshots nisse made and go back to one (N-311): `ListUndo` and `Undo`.
    pub fn with_undo(mut self, tool: Arc<dyn UndoTool>) -> Daemon {
        self.core.undo = Some(tool);
        self
    }

    /// Lets the person set the computer up from their own description (N-708): `RunSetup` and `GetSetupPrompt`.
    pub fn with_setup(mut self, preamble: PathBuf, prompt: PathBuf) -> Daemon {
        self.core.setup = Some(Arc::new(SetupFiles { preamble, prompt }));
        self
    }

    /// Lets Settings list every secret by area and remove nisse's own (N-706): `ListSecrets` and `RemoveSecret`.
    pub fn with_secrets(mut self, runner: Box<dyn nisse_mcp_core::Runner + Send>, home: PathBuf) -> Daemon {
        self.core.secrets = Some(Arc::new(SecretsAccess { home, runner: std::sync::Mutex::new(runner) }));
        self
    }

    /// Lets the panel list the AI's quiet jobs and stop one (N-701): `ListJobs` and `RemoveJob`.
    pub fn with_jobs(mut self, paths: nisse_jobs::Paths, runner: Box<dyn nisse_mcp_core::Runner + Send>) -> Daemon {
        self.core.jobs = Some(Arc::new(JobsAccess { paths, runner: std::sync::Mutex::new(runner) }));
        self
    }

    /// Replaces how a backend's reachability is checked (tests use a switchboard instead of the network).
    pub fn with_prober(mut self, prober: Arc<dyn Prober>) -> Daemon {
        let connectivity = Arc::new(crate::backend::NmConnectivity::default());
        self.core.resolver = Arc::new(Resolver::new(prober, HealthOptions::default()).with_connectivity(connectivity));
        self
    }

    /// Where the system's default backends file is (N-923d): used when the person has no `backends.toml` of their own.
    pub fn with_system_config(mut self, path: PathBuf) -> Daemon {
        self.core.system_config = Some(path);
        self
    }

    /// Replaces how the daemon learns that the internet is away (tests use a switch instead of NetworkManager).
    /// Replaces how an Ollama model's size is found out (tests use a fixed answer instead of asking a server).
    pub fn with_sizer(self, sizer: Arc<dyn crate::backend::Sizer>) -> Daemon {
        self.core.resolver.set_sizer(sizer);
        self
    }

    pub fn with_connectivity(self, connectivity: Arc<dyn crate::backend::Connectivity>) -> Daemon {
        self.core.resolver.set_connectivity(connectivity);
        self
    }

    /// Adds the remote access switch (N-209). The permission mode of the server follows this daemon's authority switch,
    /// read at every start of the server: autonomous is `bypassPermissions`, supervised (and a broken config, which
    /// fails closed) is `default`, which makes the phone ask.
    pub fn with_remote_access(mut self, mut opts: RemoteOptions) -> Daemon {
        let core = self.core.clone();
        opts.mode = Arc::new(move || match core.config().authority {
            Authority::Autonomous => "bypassPermissions".to_string(),
            Authority::Supervised => "default".to_string(),
        });
        self.core.remote = Some(RemoteAccess::new(opts));
        self
    }

    /// The remote access switch, for the code that starts it at boot and stops it at exit.
    pub fn remote(&self) -> Option<Arc<RemoteAccess>> {
        self.core.remote.clone()
    }

    /// The queue, for code inside the daemon that asks for approvals (the hook, the runner).
    pub fn approvals(&self) -> Arc<ApprovalQueue> {
        Arc::clone(&self.core.approvals)
    }
}

fn no_items() -> zbus::fdo::Error {
    zbus::fdo::Error::Failed("This computer has no items to share.".into())
}

/// Runs the port for paired devices (N-940d) and signals its state. Call once after the daemon is served.
pub async fn serve_sync(connection: &zbus::Connection) -> zbus::Result<()> {
    let iface = connection.object_server().interface::<_, Daemon>("/org/nisse/Daemon1").await?;
    let emitter = iface.signal_emitter().to_owned();
    let core = iface.get().await.core.clone();
    let Some(sync) = core.sync.clone() else { return Ok(()) };
    let mut status = sync.subscribe();
    tokio::spawn(Arc::clone(&sync).run(Arc::new(DeviceAnswers { daemon: Daemon { core }, emitter: emitter.clone() })));
    tokio::spawn(async move {
        while status.changed().await.is_ok() {
            let _ = Daemon::sync_changed(&emitter).await;
        }
    });
    Ok(())
}

/// The daemon as the port sees it: pairing with the code the panel shows, and signed calls. Nothing else is reachable from the network.
struct DeviceAnswers {
    daemon: Daemon,
    emitter: SignalEmitter<'static>,
}

fn in_words(e: zbus::fdo::Error) -> String {
    match e {
        zbus::fdo::Error::AccessDenied(w) | zbus::fdo::Error::InvalidArgs(w) | zbus::fdo::Error::Failed(w) => w,
        other => other.to_string(),
    }
}

#[async_trait::async_trait]
impl crate::syncport::Answers for DeviceAnswers {
    async fn pair(&self, code: &str, public_key_hex: &str) -> Result<serde_json::Value, String> {
        let device = self.daemon.complete_pairing_inner(code, public_key_hex, &self.emitter).await.map_err(in_words)?;
        Ok(parsed(&device))
    }

    async fn call(&self, request_json: String) -> Result<serde_json::Value, String> {
        self.daemon.device_call_inner(request_json, &self.emitter).await.map(|answer| parsed(&answer)).map_err(in_words)
    }
}

/// Whether an AI of this kind can be asked something with every tool off. Only Claude Code can (`chat_only`; an Ollama model and another company's address run through it
/// too): Codex, Grok and Antigravity always bring their tools, so what strangers wrote is never given to them.
fn has_no_tools(kind: BackendKind) -> bool {
    matches!(kind, BackendKind::Max | BackendKind::Ollama | BackendKind::Api)
}

/// The role a device needs to call a method over `DeviceCall`; `None` for a method that is not offered that way.
fn device_method_role(method: &str) -> Option<Role> {
    match method {
        "ListSessions" | "EventsSince" | "ListApprovals" | "GetKillSwitch" | "GetUsage" | "GetBackend"
        | "GetAuthority" | "SearchAudit" | "Approve" | "Deny" | "EngageKillSwitch" | "ItemsSince"
        | "EntriesSince" | "GetSharedSetup" => Some(Role::Approver),
        "NewSession" | "SendMessage" | "Cancel" | "RenameSession" | "CloseSession" | "ReleaseKillSwitch"
        | "RefreshUsage" | "GetConfig" | "SetConfig" | "GetRemoteAccess" | "SetRemoteAccess" | "ExportAudit"
        | "ListBackends" | "ResolveBackend" | "SetSessionBackend" | "SetKeepMode" | "OpenSession" | "ApplyItems"
        | "ApplyEntries" | "ApplySharedSetup" | "SameMessages" => Some(Role::Full),
        _ => None,
    }
}

/// Methods that are never offered to a device, whatever its role: they are for the person at the computer.
/// Review of Milestone 2 (finding 5): whether a process's cgroup (the text of /proc/PID/cgroup) is the AI's own. Claude Code
/// and the tools it starts run under this daemon's unit; the AI's quiet jobs under nisse-job-*. The person's panel and
/// terminals are elsewhere.
pub fn is_ai_cgroup(cgroup: &str) -> bool {
    cgroup.lines().any(|line| {
        let path = line.splitn(3, ':').nth(2).unwrap_or("");
        path.split('/').any(|unit| unit == "nisse-daemon.service" || (unit.starts_with("nisse-job-") && unit.ends_with(".service")))
    })
}

/// The verdict on a caller from the text of its /proc/PID/cgroup: None (it could not be read, or the caller is gone) is
/// refused, as the AI's own processes are. Second review of Milestone 2 (C1): this used to let such a caller through, and
/// `dbus-send` without --print-reply exits before the daemon can ask who it was.
pub fn caller_verdict(cgroup: Option<&str>) -> Result<(), &'static str> {
    match cgroup {
        Some(text) if !is_ai_cgroup(text) => Ok(()),
        Some(_) => Err("Only the person can do that, not the AI's own processes."),
        None => Err("Only the person can do that, and this caller could not be identified."),
    }
}

/// Refuses a call from the AI's own processes (or one that cannot be identified) to a method that only the person may use:
/// approving what the AI asked for, releasing the kill switch, the settings, remote access, devices, secrets and undo.
/// Without a bus (a direct connection) there is no sender to ask about, and the call goes on: the AI's processes are on the bus.
async fn person_only(conn: &zbus::Connection, header: &zbus::message::Header<'_>) -> zbus::fdo::Result<()> {
    let Some(sender) = header.sender() else { return Ok(()) };
    let cgroup = async {
        let dbus = zbus::fdo::DBusProxy::new(conn).await.ok()?;
        let pid = dbus.get_connection_unix_process_id(zbus::names::BusName::Unique(sender.to_owned())).await.ok()?;
        std::fs::read_to_string(format!("/proc/{pid}/cgroup")).ok()
    }
    .await;
    caller_verdict(cgroup.as_deref()).map_err(|why| zbus::fdo::Error::AccessDenied(why.into()))
}

/// `person_only`, and then the confirmation the AI cannot give (N-812a): polkit has the desktop's password box ask the person, once
/// in a few minutes for the same process. Root's /etc/nisse/confirm-off (or, in a debug build, `NISSE_CONFIRM=off`) turns the second
/// step off; the cgroup check above stays. Without a bus there is no caller to confirm.
async fn person_confirmed(
    conn: &zbus::Connection,
    header: &zbus::message::Header<'_>,
    method: &str,
    screen_busy: bool,
) -> zbus::fdo::Result<()> {
    person_only(conn, header).await?;
    // the password is kept a few minutes for the panel: a click on its controls while the AI drives the screen is the AI's
    crate::confirm::screen_free(screen_busy).map_err(zbus::fdo::Error::AccessDenied)?;
    if crate::confirm::is_off() {
        return Ok(());
    }
    let Some(sender) = header.sender() else { return Ok(()) };
    let pid = async {
        let dbus = zbus::fdo::DBusProxy::new(conn).await.ok()?;
        dbus.get_connection_unix_process_id(zbus::names::BusName::Unique(sender.to_owned())).await.ok()
    }
    .await
    .ok_or_else(|| zbus::fdo::Error::AccessDenied("This caller could not be identified, so nothing was done.".into()))?;
    crate::confirm::ask(pid).await.map_err(|said| {
        eprintln!("nisse-daemon: {method} was not confirmed: {said}");
        zbus::fdo::Error::AccessDenied(said)
    })
}

/// Reads the windows of the watched apps and turns what changed into items (N-940). `run` is the loop that `main` starts.
pub struct Watcher {
    core: Core,
}

impl Watcher {
    /// Every few seconds: when AI Native is on, the watch list is not empty and the mode allows reading, reads the listed apps' windows (every 30 seconds, or 5 minutes for a slow
    /// model) and adds an item for each new line. `changed` hears about every add.
    pub async fn run(self, store: Arc<std::sync::Mutex<nisse_inbox::Store>>, enabled: Arc<crate::inbox::CachedFlag>, changed: mpsc::UnboundedSender<()>) {
        let Some(list) = self.core.watch.clone() else { return };
        let handle = tokio::runtime::Handle::current();
        // connecting blocks on the runtime, which is not allowed on one of its own threads
        let for_tree = handle.clone();
        let reader = match tokio::task::spawn_blocking(move || crate::atspi::BusTree::new(for_tree)).await {
            Ok(Some(tree)) => crate::atspi::AtspiReader::new(tree),
            _ => {
                eprintln!("nisse-daemon: there is no accessibility bus, so watched apps cannot be read");
                return;
            }
        };
        let state = Arc::new(std::sync::Mutex::new(crate::watch::PollState::default()));
        let for_camera = handle.clone();
        let camera = tokio::task::spawn_blocking(move || crate::window_picture::KWinCamera::new(for_camera)).await.ok().flatten().map(Arc::new);
        let find_state = Arc::new(std::sync::Mutex::new(crate::schedule::FindState::default()));
        let mut next_picture = std::time::Instant::now();
        let mut had_room = true;
        let mut next_due = std::time::Instant::now();
        loop {
            tokio::time::sleep(std::time::Duration::from_secs(5)).await;
            if std::time::Instant::now() < next_due || !enabled.get() || self.core.kill.is_engaged() {
                continue;
            }
            if list.lock().map(|l| l.list().is_empty()).unwrap_or(true) {
                continue;
            }
            let mode = self.core.watch_mode().await;
            next_due = std::time::Instant::now() + std::time::Duration::from_secs(mode.interval_secs());
            if !mode.reads() {
                continue;
            }
            let config = self.core.config();
            let Some(backend) = self.core.reader(&config, mode) else { continue };
            let summarizer = Arc::new(ModelSummarizer { core: self.core.clone(), backend, handle: handle.clone() });
            let judge = Arc::clone(&summarizer);
            let watched_now = {
                let list = Arc::clone(&list);
                move |app: &str| list.lock().is_ok_and(|l| l.contains(app))
            };
            let still_watched = watched_now.clone();
            let (list, store, state, reader) = (Arc::clone(&list), Arc::clone(&store), Arc::clone(&state), reader.clone());
            // the apps that show no text are looked at instead, by a model on this computer
            let mut look = if next_picture <= std::time::Instant::now() { camera.clone().zip(LocalEye::from(&config)) } else { None };
            if look.is_some() {
                let room = crate::watch::has_room_for_a_picture();
                if room != had_room {
                    had_room = room;
                    eprintln!("nisse-daemon: {}", if room { "there is memory again to read windows from their pictures" } else { "there is too little free memory to read windows from their pictures; those that give their text are still read" });
                }
                look = look.filter(|_| room);
            }
            if look.is_some() {
                next_picture = std::time::Instant::now() + PICTURES_EVERY;
            }
            // the second question about the same windows: what in them belongs on the Schedule (N-940i)
            let schedule = self.core.schedule.clone().filter(|_| self.core.wants_schedule());
            let hidden = schedule.as_ref().and_then(|s| s.lock().ok().map(|s| s.hidden_titles(crate::schedule::EXAMPLES))).unwrap_or_default();
            let (planning, hidden_too) = (schedule.is_some(), hidden.clone());
            let read = tokio::task::spawn_blocking(move || {
                // copied, not held: while a model thinks, the person's clicks and the shell's lists must not wait for it
                let list = list.lock().ok()?.clone();
                let mut state = state.lock().ok()?;
                let mut found = crate::watch::read_once(&list, &reader, summarizer.as_ref(), &mut state, &|text| planning && crate::schedule::is_a_calendar(text, now_ms() as u64));
                let mut events = Vec::new();
                if let Some((camera, eye)) = look {
                    let mut is_calendar = |app: &str, png: &[u8]| {
                        if !planning {
                            return Some(false);
                        }
                        let (seen, calendar) = crate::schedule::find_in_picture(app, png, &eye, &hidden_too, now_ms() as u64)?;
                        events.extend(seen);
                        Some(calendar)
                    };
                    found.extend(crate::watch::look_once(camera.as_ref(), &eye, &mut state, &mut is_calendar));
                }
                let found = found.into_iter().filter(|(app, ..)| still_watched(app)).collect();
                let added = crate::watch::note_all(&mut *store.lock().ok()?, found, now_ms() as u64);
                Some((added, std::mem::take(&mut state.texts), events))
            })
            .await
            .ok()
            .flatten();
            let Some((added, texts, mut events)) = read else { continue };
            if added > 0 {
                let _ = changed.send(());
            }
            let Some(schedule) = schedule.filter(|_| !self.core.kill.is_engaged()) else { continue };
            let find_state = Arc::clone(&find_state);
            let every_ms = mode.interval_secs() * 1000 * ENTRIES_EVERY_ROUNDS;
            let noted = tokio::task::spawn_blocking(move || {
                events.extend(crate::schedule::find_in_texts(&texts, judge.as_ref(), &hidden, &mut *find_state.lock().ok()?, now_ms() as u64, every_ms));
                events.retain(|c| watched_now(&c.source));
                Some(schedule.lock().ok()?.note(events, now_ms() as u64))
            })
            .await;
            if noted.ok().flatten().unwrap_or(0) > 0 {
                self.core.entries_changed();
            }
        }
    }
}

/// The real `Summarizer`: one short question to the chosen backend, with the text of a window.
struct ModelSummarizer {
    core: Core,
    backend: Backend,
    handle: tokio::runtime::Handle,
}

impl crate::watch::Summarizer for ModelSummarizer {
    fn summarize(&self, app_id: &str, text: &str) -> Option<(String, String)> {
        let prompt = crate::watch::summary_prompt(app_id, text);
        let answer = self.handle.block_on(self.core.one_shot(&self.backend, prompt))?;
        crate::watch::parse_summary(&answer)
    }
}

impl crate::schedule::Judge for ModelSummarizer {
    fn judge(&self, prompt: String) -> Option<String> {
        self.handle.block_on(self.core.one_shot(&self.backend, prompt))
    }
}

/// The eye for watched windows (N-940f): a vision model on this computer, never a cloud one, whatever the person said about cloud reading. That yes was about text.
struct LocalEye(nisse_screen::eye::OllamaEye);

impl LocalEye {
    /// The model named as the eye when it is a local one, else the packed-in one the offline step-down uses, which can see.
    fn from(config: &Config) -> Option<LocalEye> {
        let system = nisse_config::load_system_eye(std::path::Path::new(nisse_config::EYE_DEFAULT)).ok().flatten();
        let backend = match config.eye(system.as_ref()) {
            nisse_config::Eye::Model(backend) => backend,
            nisse_config::Eye::Claude => config.offline_backend()?.clone(),
        };
        let here = backend.endpoint().is_some_and(|e| e.host == "localhost" || e.host.parse::<std::net::IpAddr>().is_ok_and(|ip| ip.is_loopback()));
        here.then(|| LocalEye(nisse_screen::eye::OllamaEye::new(backend.base_url.unwrap_or_default(), backend.model.unwrap_or_default())))
    }
}

impl crate::watch::PictureReader for LocalEye {
    fn read_picture(&self, app_id: &str, png: &[u8]) -> Option<(String, String)> {
        match self.0.ask(&crate::watch::picture_prompt(app_id), png) {
            Ok(answer) => crate::watch::parse_summary(&answer),
            Err(why) => {
                eprintln!("nisse-daemon: the local model could not read a watched window: {why}");
                None
            }
        }
    }
}

impl crate::schedule::PictureJudge for LocalEye {
    fn judge_picture(&self, prompt: &str, png: &[u8]) -> Option<String> {
        self.0.ask(prompt, png).map_err(|why| eprintln!("nisse-daemon: the local model could not look for events in a watched window: {why}")).ok()
    }
}

/// The longest a local model may take for one short question: on a small computer it loads for a minute and a half and then reads slowly.
const LOCAL_ANSWER: std::time::Duration = std::time::Duration::from_secs(420);

/// How many rounds pass at least before a model is asked about new events in one app again: 5 minutes, or 50 where a slow model reads.
const ENTRIES_EVERY_ROUNDS: u64 = 10;

/// How often a watched window is looked at as a picture: reading one keeps a small computer busy for a minute or more.
const PICTURES_EVERY: std::time::Duration = std::time::Duration::from_secs(300);

/// How long Keep? waits for an answer before the old version is put back.
const CHANGE_COUNTDOWN_MS: u64 = 15_000;

/// Runs the Keep? countdown: once a second, a shown change whose time is up is undone and `ChangeReverted` says so. Call once after the daemon is served.
pub async fn run_change_countdown(connection: &zbus::Connection, changes: Arc<std::sync::Mutex<nisse_inbox::change::ChangeManager>>) -> zbus::Result<()> {
    let iface = connection.object_server().interface::<_, Daemon>("/org/nisse/Daemon1").await?;
    let emitter = iface.signal_emitter().to_owned();
    let own = iface.get().await.core.own_shell.clone();
    tokio::spawn(async move {
        let mut tick = tokio::time::interval(std::time::Duration::from_secs(1));
        loop {
            tick.tick().await;
            let reverted = changes.lock().ok().and_then(|mut m| m.tick(now_ms() as u64).ok().flatten());
            if let Some(section) = reverted {
                put_shell_back(own.clone(), &section).await;
                let _ = Daemon::change_reverted(&emitter, &section, "There was no answer, so the old version is back.").await;
            }
        }
    });
    Ok(())
}

/// Whether this account's AI used the screen in the last few seconds (the screen service's mark, N-621).
fn screen_busy(core: &Core) -> bool {
    core.screen_mark.as_deref().is_some_and(crate::screen::in_use)
}

fn device_never(method: &str) -> bool {
    matches!(
        method,
        "StartPairing"
            | "CancelPairing"
            | "CompletePairing"
            | "ListDevices"
            | "RevokeDevice"
            | "DeviceCall"
            | "SetSync" // a device cannot open or close its own way in (N-940d)
            | "ListUndo"
            | "Undo" // going back to a snapshot restarts the computer (N-311)
            | "ListJobs"
            | "RemoveJob" // the jobs are for the person at the computer (N-701)
            | "RequestSecret"
            | "WaitSecret"
            | "AnswerSecret"
            | "PendingSecrets"
            | "ListSecrets"
            | "RemoveSecret" // secrets are typed and kept at the computer (N-706)
            | "RunSetup"
            | "GetSetupPrompt" // the setup description stays on this computer (N-708)
    )
}

/// Calls that change something, which the audit log records with the device that made them.
fn device_method_writes(method: &str) -> bool {
    !matches!(
        method,
        "ListSessions"
            | "EventsSince"
            | "ListApprovals"
            | "GetKillSwitch"
            | "GetUsage"
            | "GetBackend"
            | "GetAuthority"
            | "SearchAudit"
            | "GetConfig"
            | "GetRemoteAccess"
            | "ListBackends"
            | "ResolveBackend"
            | "RefreshUsage"
            | "ItemsSince"
            | "EntriesSince"
            | "GetSharedSetup"
            | "SameMessages" // recorded by itself, with how many
    )
}

fn arg_text(args: &[serde_json::Value], i: usize, name: &str) -> zbus::fdo::Result<String> {
    args.get(i)
        .and_then(|v| v.as_str())
        .map(String::from)
        .ok_or_else(|| zbus::fdo::Error::InvalidArgs(format!("argument {} ({name}) must be text", i + 1)))
}

fn parsed(text: &str) -> serde_json::Value {
    serde_json::from_str(text).unwrap_or_else(|_| serde_json::Value::String(text.to_string()))
}

impl Daemon {
    /// Runs one method for a device that has been authenticated and allowed, as that device: its name is what the approval,
    /// the kill switch and the audit log record.
    async fn run_device_method(
        &self,
        device: &Device,
        method: &str,
        args: &[serde_json::Value],
        emitter: &SignalEmitter<'_>,
    ) -> zbus::fdo::Result<serde_json::Value> {
        use serde_json::Value;
        let name = device.name.clone();
        let text = |i: usize, what: &str| arg_text(args, i, what);
        Ok(match method {
            "ListSessions" => Value::Array(self.list_sessions().await.iter().map(|l| parsed(l)).collect()),
            "EventsSince" => {
                let session = text(0, "session")?;
                let after = args.get(1).and_then(Value::as_u64).unwrap_or(0);
                let limit = args.get(2).and_then(Value::as_u64).unwrap_or(0) as u32;
                parsed(&self.events_since(session, after, limit).await?)
            }
            "ListApprovals" => {
                let state = args.first().and_then(Value::as_str).unwrap_or("").to_string();
                Value::Array(self.list_approvals(state).await?.iter().map(|l| parsed(l)).collect())
            }
            "GetKillSwitch" => parsed(&self.get_kill_switch().await),
            "GetUsage" => parsed(&self.get_usage().await),
            "GetBackend" => {
                let (name, kind, base_url, model) = self.get_backend().await;
                serde_json::json!({ "name": name, "kind": kind, "base_url": base_url, "model": model })
            }
            "GetAuthority" => Value::String(self.get_authority().await),
            "SearchAudit" => parsed(&self.search_audit(text(0, "query_json")?).await?),
            "Approve" => parsed(&self.approve_inner(text(0, "id")?, name).await?),
            "Deny" => {
                let reason = args.get(1).and_then(Value::as_str).unwrap_or("").to_string();
                parsed(&self.deny(text(0, "id")?, name, reason).await?)
            }
            "EngageKillSwitch" => {
                let reason = args.first().and_then(Value::as_str).unwrap_or("").to_string();
                parsed(&self.engage_kill_switch(name, reason, emitter.clone()).await?)
            }
            "ReleaseKillSwitch" => parsed(&self.release_kill_switch_inner(name).await?),
            "NewSession" => Value::String(self.new_session(emitter.clone()).await),
            "SendMessage" => {
                self.send_message(text(0, "session")?, text(1, "text")?, emitter.clone())
                    .await;
                Value::Null
            }
            "Cancel" => Value::Bool(self.cancel(text(0, "session")?, emitter.clone()).await),
            "RenameSession" => {
                self.rename_session(text(0, "session")?, text(1, "title")?, emitter.clone())
                    .await?;
                Value::Null
            }
            "CloseSession" => {
                self.close_session(text(0, "session")?, emitter.clone()).await?;
                Value::Null
            }
            "RefreshUsage" => parsed(&self.refresh_usage().await),
            "GetConfig" => parsed(&self.get_config().await),
            "SetConfig" => parsed(&self.set_config_inner(text(0, "config_json")?, name).await?),
            "GetRemoteAccess" => parsed(&self.get_remote_access().await?),
            "SetRemoteAccess" => {
                let on = args.first().and_then(Value::as_bool).ok_or_else(|| {
                    zbus::fdo::Error::InvalidArgs("argument 1 (enabled) must be true or false".into())
                })?;
                parsed(&self.set_remote_access_inner(on).await?)
            }
            "ExportAudit" => Value::String(self.export_audit(text(0, "query_json")?).await?),
            "ListBackends" => Value::Array(self.list_backends().await.iter().map(|l| parsed(l)).collect()),
            "ResolveBackend" => parsed(&self.resolve_backend(text(0, "category")?).await?),
            "SetSessionBackend" => {
                self.set_session_backend(text(0, "session")?, text(1, "backend")?, emitter.clone())
                    .await?;
                Value::Null
            }
            "SetKeepMode" => {
                self.set_keep_mode(text(0, "session")?, text(1, "mode")?, emitter.clone())
                    .await?;
                Value::Null
            }
            "OpenSession" => {
                self.open_session(text(0, "session")?, emitter.clone()).await?;
                Value::Null
            }
            "ItemsSince" => {
                let number = |i: usize| args.get(i).and_then(Value::as_u64).unwrap_or(0);
                self.items_since(number(0), number(1) as usize, number(2)).await?
            }
            "ApplyItems" => {
                let Some(inbox) = &self.core.inbox else { return Err(no_items()) };
                let sent = args.first().and_then(Value::as_array).ok_or_else(|| zbus::fdo::Error::InvalidArgs("argument 1 (items) must be a list".into()))?;
                if sent.len() > nisse_inbox::sync::MAX_PAGE {
                    return Err(zbus::fdo::Error::InvalidArgs(format!("at most {} items at a time", nisse_inbox::sync::MAX_PAGE)));
                }
                // one that is not an item is counted as refused; it does not take the others with it
                let items: Vec<nisse_inbox::Item> =
                    sent.iter().filter(|v| v["v"].as_u64().unwrap_or(1) == 1).filter_map(|v| serde_json::from_value(v.clone()).ok()).collect();
                let unreadable = (sent.len() - items.len()) as u32;
                let mut done = inbox.lock().map(|mut store| nisse_inbox::sync::apply(&mut store, items, now_ms() as u64)).map_err(|_| no_items())?;
                done.refused += unreadable;
                if done.changed() {
                    self.core.items_news.notify_waiters();
                    let _ = Self::items_changed(emitter).await;
                }
                serde_json::to_value(done).unwrap_or_default()
            }
            "EntriesSince" => {
                let number = |i: usize| args.get(i).and_then(Value::as_u64).unwrap_or(0);
                self.entries_since(number(0), number(1) as usize, number(2)).await?
            }
            "ApplyEntries" => {
                let Some(schedule) = &self.core.schedule else { return Err(no_items()) };
                let sent = args.first().and_then(Value::as_array).ok_or_else(|| zbus::fdo::Error::InvalidArgs("argument 1 (entries) must be a list".into()))?;
                if sent.len() > nisse_inbox::sync::MAX_PAGE {
                    return Err(zbus::fdo::Error::InvalidArgs(format!("at most {} entries at a time", nisse_inbox::sync::MAX_PAGE)));
                }
                let version = u64::from(nisse_inbox::schedule::VERSION);
                let entries: Vec<nisse_inbox::schedule::Entry> =
                    sent.iter().filter(|v| v["v"].as_u64().unwrap_or(1) == version).filter_map(|v| serde_json::from_value(v.clone()).ok()).collect();
                let unreadable = (sent.len() - entries.len()) as u32;
                let mut done = schedule.lock().map(|mut s| s.apply(entries, now_ms() as u64)).map_err(|_| no_items())?;
                done.refused += unreadable;
                if done.changed() {
                    self.core.entries_changed();
                }
                serde_json::to_value(done).unwrap_or_default()
            }
            "SameMessages" => {
                let pairs = crate::same::pairs(args.first().unwrap_or(&Value::Null)).map_err(zbus::fdo::Error::InvalidArgs)?;
                self.same_messages(&name, &pairs).await?
            }
            "GetSharedSetup" => {
                let choices = self.core.shared.as_ref().and_then(|s| s.lock().ok().map(|s| s.choices().clone())).unwrap_or_default();
                serde_json::json!({ "choices": choices })
            }
            "ApplySharedSetup" => {
                let theirs = args
                    .first()
                    .cloned()
                    .and_then(|v| serde_json::from_value(v).ok())
                    .ok_or_else(|| zbus::fdo::Error::InvalidArgs("argument 1 (choices) must be the choices by name".into()))?;
                let changed = self.core.shared.as_ref().and_then(|s| s.lock().ok().map(|mut s| s.merge(theirs, now_ms() as u64))).unwrap_or_default();
                for (key, on) in &changed {
                    if let (Some(app), Some(Ok(mut list))) = (key.strip_prefix(nisse_inbox::setup::WATCH), self.core.watch.as_ref().map(|w| w.lock())) {
                        let _ = if *on { list.add(app) } else { list.remove(app) };
                    }
                }
                if !changed.is_empty() {
                    let _ = Self::shared_setup_changed(emitter).await;
                }
                serde_json::json!({ "changed": changed.len() })
            }
            other => return Err(zbus::fdo::Error::InvalidArgs(format!("unknown method: {other}"))),
        })
    }

    /// Whether each pair of messages is one piece of news (N-940e), asked of a model with no tools. Whoever may read the watched windows may read these: a cloud AI only after
    /// the person's yes.
    async fn same_messages(&self, device: &str, pairs: &[[crate::same::Seen; 2]]) -> zbus::fdo::Result<serde_json::Value> {
        let failed = |why: &str| zbus::fdo::Error::Failed(why.into());
        if self.core.kill.is_engaged() {
            return Err(failed("AI activity is stopped."));
        }
        let Ok(_one) = self.core.comparing.try_lock() else { return Err(failed("Another comparison is still running. Try again in a moment.")) };
        let config = self.core.config();
        let Some(backend) = self.core.reader(&config, self.core.watch_mode().await) else {
            return Err(failed("No AI on the computer may read messages: it needs a local model, or a yes to a cloud AI reading them."));
        };
        self.core.audit(None, device, "same-messages", serde_json::json!({ "pairs": pairs.len(), "ai": backend.name }));
        let answer = self.core.one_shot(&backend, crate::same::prompt(pairs)).await.ok_or_else(|| failed("The AI did not answer."))?;
        let same = crate::same::parse(&answer, pairs.len()).ok_or_else(|| failed("The AI's answer could not be read."))?;
        Ok(serde_json::json!({ "same": same }))
    }

    /// The items changed after a revision (N-940d). When there are none and `wait_secs` is given, it waits that long (at most 50 seconds) for one.
    async fn items_since(&self, after: u64, limit: usize, wait_secs: u64) -> zbus::fdo::Result<serde_json::Value> {
        let Some(inbox) = &self.core.inbox else { return Err(no_items()) };
        let until = tokio::time::Instant::now() + std::time::Duration::from_secs(wait_secs.min(50));
        loop {
            // registered before the look, so a change between the two is not missed
            let news = self.core.items_news.notified();
            tokio::pin!(news);
            news.as_mut().enable();
            let page = inbox.lock().map(|store| nisse_inbox::sync::changes_since(&store, after, limit)).map_err(|_| no_items())?;
            if !page.items.is_empty() || tokio::time::timeout_at(until, news).await.is_err() {
                return serde_json::to_value(page).map_err(|e| zbus::fdo::Error::Failed(e.to_string()));
            }
        }
    }

    /// The Schedule entries changed after a revision (N-940i); it waits like `items_since`.
    async fn entries_since(&self, after: u64, limit: usize, wait_secs: u64) -> zbus::fdo::Result<serde_json::Value> {
        let Some(schedule) = &self.core.schedule else { return Err(no_items()) };
        let until = tokio::time::Instant::now() + std::time::Duration::from_secs(wait_secs.min(50));
        // from before the look, so a change between the two is not missed
        let mut news = self.core.entries_news.subscribe();
        loop {
            let page = schedule.lock().map(|s| s.since(after, limit)).map_err(|_| no_items())?;
            if !page.entries.is_empty() || !matches!(tokio::time::timeout_at(until, news.changed()).await, Ok(Ok(()))) {
                return serde_json::to_value(page).map_err(|e| zbus::fdo::Error::Failed(e.to_string()));
            }
        }
    }

    /// Records a choice made on this computer, for the phone.
    async fn chosen(&self, key: String, on: bool, emitter: &SignalEmitter<'_>) {
        let changed = self.core.shared.as_ref().and_then(|s| s.lock().ok().map(|mut s| s.choose(&key, on, now_ms() as u64))).unwrap_or(false);
        if changed {
            let _ = Self::shared_setup_changed(emitter).await;
        }
    }

    /// The code and the key, from the port or the bus. Over the port no password is asked: the person gave it when they started the pairing, and the code shows that this is
    /// the device they mean.
    async fn complete_pairing_inner(&self, code: &str, public_key_hex: &str, emitter: &SignalEmitter<'_>) -> zbus::fdo::Result<String> {
        match self.core.devices.complete_pairing(code, public_key_hex) {
            Ok(device) => {
                let _ = Self::devices_changed(emitter).await;
                self.core.audit(
                    None,
                    "daemon",
                    "device-paired",
                    serde_json::json!({ "device_id": device.id, "name": device.name, "role": device.role.as_str() }),
                );
                serde_json::to_string(&device).map_err(|e| zbus::fdo::Error::Failed(e.to_string()))
            }
            Err(e) => {
                let kind = match &e {
                    PairError::BadKey | PairError::BadName(_) => "bad request",
                    _ => "pairing refused",
                };
                self.core.audit(
                    None,
                    "daemon",
                    "device-pairing-refused",
                    serde_json::json!({ "why": e.to_string(), "kind": kind }),
                );
                Err(zbus::fdo::Error::AccessDenied(e.to_string()))
            }
        }
    }

    async fn device_call_inner(&self, request_json: String, emitter: &SignalEmitter<'_>) -> zbus::fdo::Result<String> {
        let request: SignedRequest = serde_json::from_str(&request_json)
            .map_err(|e| zbus::fdo::Error::InvalidArgs(format!("the request is not a signed call: {e}")))?;
        let (method, args_json) = (request.method.clone(), request.args_json.clone());
        let device = match self.core.devices.authenticate(&request) {
            Ok(device) => device,
            Err(e) => {
                self.core.audit(
                    None,
                    "daemon",
                    "device-refused",
                    serde_json::json!({ "device_id": request.device_id, "method": method, "why": e.to_string() }),
                );
                return Err(zbus::fdo::Error::AccessDenied(e.to_string()));
            }
        };
        let refuse = |why: String| {
            self.core.audit(
                None,
                &device.name,
                "device-refused",
                serde_json::json!({ "device_id": device.id, "method": method, "why": why }),
            );
            zbus::fdo::Error::AccessDenied(why)
        };
        let Some(needs) = device_method_role(&method) else {
            return Err(refuse(if device_never(&method) {
                format!("{method} happens on this computer and cannot be called from a device")
            } else {
                format!("unknown method over a device call: {method}")
            }));
        };
        if needs == Role::Full && device.role != Role::Full {
            return Err(refuse(format!(
                "this device may not call {method}: it is paired as an approver"
            )));
        }
        let args: Vec<serde_json::Value> = match serde_json::from_str(&args_json) {
            Ok(serde_json::Value::Array(a)) => a,
            _ => return Err(zbus::fdo::Error::InvalidArgs("args_json must be a JSON array".into())),
        };
        let value = self.run_device_method(&device, &method, &args, emitter).await?;
        if device_method_writes(&method) {
            self.core.audit(
                None,
                &device.name,
                "device-call",
                serde_json::json!({ "device_id": device.id, "name": device.name, "method": method }),
            );
        }
        Ok(serde_json::json!({ "ok": value }).to_string())
    }

    pub(crate) async fn approve_inner(&self, id: String, device: String) -> zbus::fdo::Result<String> {
        let approval = self
            .core
            .approvals
            .decide(&id, true, &device, "")
            .await
            .map_err(approval_error)?;
        Ok(approval_json(&approval))
    }

    pub(crate) async fn release_kill_switch_inner(&self, by: String) -> zbus::fdo::Result<String> {
        if by.trim().is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs("by must name the device".into()));
        }
        if self.core.kill.release(by.trim(), now_secs()) {
            self.core
                .audit(None, by.trim(), "kill-switch", serde_json::json!({ "engaged": false }));
            if let Some(remote) = &self.core.remote {
                remote.resume().await;
            }
        }
        self.core.tell_screen(false).await;
        Ok(self.core.kill.status().to_json())
    }

    pub(crate) async fn set_config_inner(&self, config_json: String, by: String) -> zbus::fdo::Result<String> {
        if by.trim().is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs("by must name the device".into()));
        }
        let value: serde_json::Value = serde_json::from_str(&config_json)
            .map_err(|e| zbus::fdo::Error::InvalidArgs(format!("the settings are not JSON: {e}")))?;
        let config = Config::from_json(&value).map_err(|e| zbus::fdo::Error::InvalidArgs(e.to_string()))?;
        let path = &self.core.config_path;
        if path.exists() {
            let mut backup = path.clone().into_os_string();
            backup.push(".bak");
            let _ = std::fs::copy(path, PathBuf::from(backup));
        }
        if let Some(dir) = path.parent().filter(|p| !p.as_os_str().is_empty()) {
            let _ = std::fs::create_dir_all(dir);
        }
        let mut tmp = path.clone().into_os_string();
        tmp.push(".tmp");
        let tmp = PathBuf::from(tmp);
        std::fs::write(&tmp, config.to_toml())
            .and_then(|_| std::fs::rename(&tmp, path))
            .map_err(|e| zbus::fdo::Error::Failed(format!("could not save the settings: {e}")))?;
        self.core.audit(
            None,
            by.trim(),
            "config-changed",
            serde_json::json!({
                "authority": config.authority.as_str(),
                "approval_expiry_secs": config.approval_expiry_secs,
                "fallback": config.fallback_enabled,
                "main": config.main,
                "backends": config.backends.iter().map(|b| b.name.clone()).collect::<Vec<_>>(),
                "routes": config.routes.keys().cloned().collect::<Vec<_>>(),
            }),
        );
        Ok(self.get_config().await)
    }

    pub(crate) async fn set_remote_access_inner(&self, enabled: bool) -> zbus::fdo::Result<String> {
        let remote = self.core.remote()?;
        if enabled && self.core.kill.is_engaged() {
            return Err(zbus::fdo::Error::Failed(self.core.paused_message()));
        }
        let status = remote.set_enabled(enabled).await;
        self.core.audit(
            None,
            "user",
            "remote-access",
            serde_json::json!({ "enabled": status.enabled }),
        );
        Ok(status.to_json())
    }

}

/// The audit query a client sent as JSON.
fn audit_query(text: &str) -> zbus::fdo::Result<nisse_audit::Query> {
    let v: serde_json::Value = if text.trim().is_empty() {
        serde_json::json!({})
    } else {
        serde_json::from_str(text).map_err(|e| zbus::fdo::Error::InvalidArgs(format!("the query is not JSON: {e}")))?
    };
    let word = |key: &str| v[key].as_str().map(String::from).filter(|s| !s.is_empty());
    Ok(nisse_audit::Query {
        session: word("session"),
        tool: word("tool"),
        kind: word("kind"),
        source: word("source"),
        since: word("since"),
        until: word("until"),
        text: word("text"),
        limit: v["limit"].as_u64().unwrap_or(0) as usize,
        offset: v["offset"].as_u64().unwrap_or(0) as usize,
    })
}

fn approval_json(approval: &Approval) -> String {
    serde_json::to_string(approval).unwrap_or_default()
}

fn approval_error(e: DecideError) -> zbus::fdo::Error {
    zbus::fdo::Error::Failed(e.to_string())
}

fn item_state(word: &str) -> Option<nisse_inbox::State> {
    use nisse_inbox::State;
    match word {
        "new" => Some(State::New),
        "todo" => Some(State::Todo),
        "archived" => Some(State::Archived),
        "answered" => Some(State::Answered),
        _ => None,
    }
}

/// The states a `ListItems` call asks for; the new ones when the text is empty, unreadable or names none that exist.
fn parse_item_states(json: &str) -> Vec<nisse_inbox::State> {
    let wanted: Vec<nisse_inbox::State> = serde_json::from_str::<Vec<String>>(json).unwrap_or_default().iter().filter_map(|w| item_state(w)).collect();
    if wanted.is_empty() {
        vec![nisse_inbox::State::New]
    } else {
        wanted
    }
}

/// Emits `ItemsChanged` whenever the notification monitor adds an item (N-940). Call once after the daemon is served.
pub async fn forward_inbox_signals(connection: &zbus::Connection, mut changed: mpsc::UnboundedReceiver<()>) -> zbus::Result<()> {
    let iface = connection.object_server().interface::<_, Daemon>("/org/nisse/Daemon1").await?;
    let emitter = iface.signal_emitter().to_owned();
    let news = Arc::clone(&iface.get().await.core.items_news);
    tokio::spawn(async move {
        while changed.recv().await.is_some() {
            news.notify_waiters();
            let _ = Daemon::items_changed(&emitter).await;
        }
    });
    Ok(())
}

/// Emits `EntriesChanged` whenever the Schedule changed: found in a window, sent by a device, or done by the person (N-940i). Call once after the daemon is served.
pub async fn forward_entry_signals(connection: &zbus::Connection) -> zbus::Result<()> {
    let iface = connection.object_server().interface::<_, Daemon>("/org/nisse/Daemon1").await?;
    let emitter = iface.signal_emitter().to_owned();
    let mut news = iface.get().await.core.entries_news.subscribe();
    tokio::spawn(async move {
        while news.changed().await.is_ok() {
            let _ = Daemon::entries_changed(&emitter).await;
        }
    });
    Ok(())
}

/// Emits `KillSwitchChanged` whenever the switch is turned on or off. Call once after the daemon is served.
pub async fn forward_killswitch_signals(connection: &zbus::Connection, kill: Arc<KillSwitch>) -> zbus::Result<()> {
    let iface = connection
        .object_server()
        .interface::<_, Daemon>("/org/nisse/Daemon1")
        .await?;
    let emitter = iface.signal_emitter().to_owned();
    let mut changes = kill.subscribe();
    tokio::spawn(async move {
        while changes.changed().await.is_ok() {
            let _ = Daemon::kill_switch_changed(&emitter, &kill.status().to_json()).await;
        }
    });
    Ok(())
}

const SAY_AGAIN: std::time::Duration = std::time::Duration::from_secs(2);

/// Tells the screen service whether an approval is waiting: once at the start, then at every change of that, and again
/// after a moment for as long as the service did not take it (N-621).
pub fn forward_screen_approvals(queue: Arc<ApprovalQueue>, socket: PathBuf) {
    // Subscribed before the first look, so that nothing slips between.
    let mut changes = queue.subscribe();
    tokio::spawn(async move {
        let mut told = None;
        loop {
            let waiting = !queue.list(Some(ApprovalState::Pending)).await.is_empty();
            if told != Some(waiting) {
                match crate::screen::tell_approvals(&socket, waiting).await {
                    Ok(()) => told = Some(waiting),
                    Err(error) => eprintln!("nisse-daemon: screen control was not told about approvals: {error}"),
                }
            }
            let change = if told == Some(waiting) {
                changes.recv().await
            } else {
                match tokio::time::timeout(SAY_AGAIN, changes.recv()).await {
                    Ok(change) => change,
                    Err(_) => continue,
                }
            };
            if matches!(change, Err(tokio::sync::broadcast::error::RecvError::Closed)) {
                return;
            }
        }
    });
}

/// Takes back what was said about a waiting approval, as the daemon stops: nobody is left to answer it, and a "waiting"
/// left behind would keep the AI from pressing anything, the login screen included.
pub async fn end_screen_approvals(socket: &std::path::Path) {
    if let Err(error) = crate::screen::tell_approvals(socket, false).await {
        eprintln!("nisse-daemon: screen control was not told the approvals are gone: {error}");
    }
}

/// Emits `ScreenUseChanged` when the AI starts or stops using the screen (N-621). Call once after the daemon is served.
pub async fn forward_screen_use(connection: &zbus::Connection, mark: PathBuf) -> zbus::Result<()> {
    let iface = connection
        .object_server()
        .interface::<_, Daemon>("/org/nisse/Daemon1")
        .await?;
    let emitter = iface.signal_emitter().to_owned();
    tokio::spawn(async move {
        let mut said = false;
        loop {
            tokio::time::sleep(std::time::Duration::from_millis(500)).await;
            let now = crate::screen::in_use(&mark);
            if now != said {
                said = now;
                let _ = Daemon::screen_use_changed(&emitter, now).await;
            }
        }
    });
    Ok(())
}

/// Emits `UsageChanged` whenever usage was recorded. Call once after the daemon is served.
pub async fn forward_usage_signals(connection: &zbus::Connection, usage: Arc<UsageTracker>) -> zbus::Result<()> {
    let iface = connection
        .object_server()
        .interface::<_, Daemon>("/org/nisse/Daemon1")
        .await?;
    let emitter = iface.signal_emitter().to_owned();
    let mut changes = usage.subscribe();
    tokio::spawn(async move {
        while changes.changed().await.is_ok() {
            let json = usage.snapshot(now_secs()).to_string();
            let _ = Daemon::usage_changed(&emitter, &json).await;
        }
    });
    Ok(())
}

/// Emits `RemoteAccessChanged` whenever the remote access status changes. Call once after the daemon is served.
pub async fn forward_remote_signals(connection: &zbus::Connection, remote: Arc<RemoteAccess>) -> zbus::Result<()> {
    let iface = connection
        .object_server()
        .interface::<_, Daemon>("/org/nisse/Daemon1")
        .await?;
    let emitter = iface.signal_emitter().to_owned();
    let mut changes = remote.subscribe();
    tokio::spawn(async move {
        while changes.changed().await.is_ok() {
            let json = remote.status().await.to_json();
            let _ = Daemon::remote_access_changed(&emitter, &json).await;
        }
    });
    Ok(())
}

/// Emits `ApprovalChanged` for every change to the queue and expires approvals on time. Call once after the
/// daemon is served on `connection`.
pub async fn forward_approval_signals(connection: &zbus::Connection, queue: Arc<ApprovalQueue>) -> zbus::Result<()> {
    let iface = connection
        .object_server()
        .interface::<_, Daemon>("/org/nisse/Daemon1")
        .await?;
    let emitter = iface.signal_emitter().to_owned();
    let mut changes = queue.subscribe();
    let sweeper = Arc::clone(&queue);
    tokio::spawn(async move {
        loop {
            tokio::time::sleep(std::time::Duration::from_millis(500)).await;
            sweeper.sweep().await;
        }
    });
    tokio::spawn(async move {
        loop {
            match changes.recv().await {
                Ok(change) => {
                    let _ = Daemon::approval_changed(&emitter, &change.id, change.state.as_str()).await;
                }
                Err(tokio::sync::broadcast::error::RecvError::Lagged(_)) => continue,
                Err(tokio::sync::broadcast::error::RecvError::Closed) => return,
            }
        }
    });
    Ok(())
}

/// Reads the account's limits through the CLI's `/usage` report and records them (see `Daemon::usage_refresher`).
pub struct UsageRefresher(Core);

impl UsageRefresher {
    /// True if a report was read and understood.
    pub async fn refresh(&self) -> bool {
        self.0.refresh_usage().await
    }
}

fn now_ms() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_millis() as i64)
        .unwrap_or(0)
}

fn now_secs() -> i64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_secs() as i64)
        .unwrap_or(0)
}

/// One turn: run the agent for `text` and turn its events into D-Bus signals. `drive` sends the `SessionDone`.
async fn run_turn(core: &Core, emitter: &SignalEmitter<'static>, session_id: &str, text: String) {
    if core.kill.is_engaged() {
        core.emit_error(emitter, session_id, &core.paused_message()).await;
        return;
    }
    let started = core.sessions.get(session_id).await.unwrap_or(false);
    let config = core.config();
    // The backend this session was pointed at, else the default for chat. A session pointed at a backend that has left
    // the configuration is NOT sent anywhere else: someone who chose a local backend chose it to keep the work off the
    // cloud, so the turn fails loudly instead.
    let pinned = core
        .sessions
        .list()
        .await
        .into_iter()
        .find(|s| s.id == session_id)
        .and_then(|s| s.backend);
    let requested: &Backend = match &pinned {
        Some(name) => match config.backends.iter().find(|b| &b.name == name) {
            Some(backend) => backend,
            None => {
                let message = format!(
                    "This session is set to the backend {name:?}, which is not in the configuration any more. \
                     Pick another backend for it, or add {name:?} back."
                );
                core.emit_error(emitter, session_id, &message).await;
                return;
            }
        },
        None => config.backend_for(Category::Chat),
    };
    // The requested backend may be away (another computer's Ollama): step up through the fallbacks named in the
    // configuration, tell the chat, or fail loudly when there is nowhere to go (N-212, N-213).
    let resolved = match core.resolver.resolve(&config, requested).await {
        Ok(resolved) => resolved,
        Err(unreachable) => {
            core.emit_error(emitter, session_id, &unreachable.to_string()).await;
            return;
        }
    };
    // One line per spell offline: said on the first turn that steps down, not repeated, and said again after the internet has been back.
    let say_note = if resolved.offline {
        core.offline_told.lock().expect("offline_told lock").insert(session_id.to_string())
    } else {
        core.offline_told.lock().expect("offline_told lock").remove(session_id);
        true
    };
    if let Some(note) = resolved.note.as_ref().filter(|_| say_note) {
        core.audit(
            Some(session_id),
            "daemon",
            "backend-fallback",
            serde_json::json!({ "requested": resolved.requested, "used": resolved.backend.name }),
        );
        core.emit_chunk(emitter, session_id, &format!("{note}\n\n")).await;
    }
    let backend = &resolved.backend;
    let backend_name = backend.name.clone();
    // A model too small for tools, or with them switched off (N-923k): chat and pictures only. Said once per session, in plain words; offline has its own line.
    let tools = core.resolver.tools_state(backend).await;
    let tools_ok = tools == crate::backend::ToolsState::Allowed;
    if let (Some(note), false) = (tools.note(), resolved.offline) {
        if core.chat_only_told.lock().expect("chat_only_told lock").insert(session_id.to_string()) {
            core.emit_chunk(emitter, session_id, &format!("{note}\n\n")).await;
        }
    } else if tools_ok {
        core.chat_only_told.lock().expect("chat_only_told lock").remove(session_id);
    }
    // An `api` backend's key is read from the wallet now, for this turn only (N-921f): it is in no file, and the audit log and the
    // chat never carry it.
    let api_key = match core.api_key_for(backend) {
        Ok(key) => key,
        Err(message) => {
            core.emit_error(emitter, session_id, &message).await;
            return;
        }
    };
    let (backend_env, _gateway) = match core.claude_env_for(backend, api_key.as_deref()).await {
        Ok(got) => got,
        Err(message) => {
            core.emit_error(emitter, session_id, &message).await;
            return;
        }
    };
    // The rollback net (N-306): a snapshot before the AI can change anything. The turn runs whether or not one exists.
    let batch = core.begin_batch(emitter, session_id).await;
    let mutated = batch.as_ref().map(|b| Arc::clone(&b.mutated));
    let request = RunRequest {
        session_id: session_id.to_string(),
        prompt: text,
        kind: backend.kind,
        model: backend.model.clone(),
        // offline, or an Ollama model that is too small for tools or has them switched off (N-923k): chat and pictures only
        chat_only: resolved.offline || !tools_ok,
        env: {
            let mut env = backend_env;
            // In nisse's limited sudo mode a session's sudo asks through a popup (N-306a): its shell finds the shim first.
            env.extend(crate::sudo::session_env(
                &core.sudo_shim_dir,
                std::env::var("PATH").ok().as_deref(),
            ));
            // a "Change This" session works in its staged folder only: the runner starts the CLI there and the guard hook reads this (N-940)
            if let Some(dir) = core.confine.lock().ok().and_then(|m| m.get(session_id).cloned()) {
                env.push(("NISSE_CONFINE_DIR".to_string(), dir.display().to_string()));
            }
            env
        },
        resume: started,
        authority: config.authority,
        // Every turn carries the queue: supervised turns ask through it for the CLI's own permission prompts, and the
        // runner reads it for approvals the guardrail hook holds inside the CLI (N-204). The local panel is the asker
        // until pairing (N-221).
        approvals: Some(ApprovalHook {
            queue: Arc::clone(&core.approvals),
            expiry_secs: config.approval_expiry_secs,
            asked_by: "desktop".to_string(),
        }),
    };
    // reading the model from the disk takes minutes on a small computer, and nothing else would say that anything is happening (N-923f)
    if backend.target() == nisse_config::Target::LocalOllama {
        let _ = Daemon::activity(emitter, session_id, crate::activity::LOCAL_MODEL).await;
    }
    let (tx, mut rx) = mpsc::channel(32);
    let runner = Arc::clone(&core.runner);
    // Both halves live in this future, so aborting the driver drops the runner too (kill_on_drop stops the CLI).
    let produce = async move { runner.run(request, tx).await };
    let consume = async {
        let mut saw_done = false;
        while let Some(event) = rx.recv().await {
            match event {
                RunEvent::Started => {
                    // The session exists from here on, even if this turn fails: continue it with --resume.
                    core.remember(session_id, true).await;
                }
                RunEvent::Text(chunk) => {
                    core.emit_chunk(emitter, session_id, &chunk).await;
                }
                RunEvent::Error(message) => {
                    core.emit_error(emitter, session_id, &message).await;
                }
                RunEvent::Done => saw_done = true,
                RunEvent::ToolUse(name) => {
                    let _ = Daemon::activity(emitter, session_id, &crate::activity::tool_phrase(&name)).await;
                    if !is_read_only_tool(&name) {
                        if let Some(mutated) = &mutated {
                            mutated.store(true, Ordering::SeqCst);
                        }
                    }
                }
                RunEvent::RateLimit(limits) => core.usage.record_rate_limit(limits, now_secs()),
                RunEvent::Tokens(used) => core.usage.record_tokens(&backend_name, &used, now_secs()),
            }
        }
        if !saw_done {
            core.emit_error(emitter, session_id, "the agent stopped unexpectedly")
                .await;
        }
    };
    tokio::join!(produce, consume);
    // Both snapshots exist before the turn's Done goes out, so a person who acts on Done finds the pair.
    if let Some(batch) = batch {
        batch.finish().await;
    }
}

/// Runs `first`, then whatever was queued behind it, until the queue is empty or this driver is cancelled.
async fn drive(core: Core, emitter: SignalEmitter<'static>, session_id: String, first: String, generation: u64) {
    let mut text = first;
    loop {
        run_turn(&core, &emitter, &session_id, text).await;
        let mut runs = core.runs.lock().await;
        let Some(state) = runs.get_mut(&session_id) else {
            return;
        };
        if state.generation != generation {
            return; // cancelled while this turn was finishing: Cancel sent the Done, the newer state is not ours
        }
        let next = state.queue.pop_front();
        if next.is_none() {
            state.running = false;
            state.abort = None;
        }
        // Done goes out while the lock is held, so a Cancel can never find a turn "running" whose Done is already
        // sent: every message ends with exactly one SessionDone, from the turn or from Cancel.
        core.emit_done(&emitter, &session_id).await;
        match next {
            Some(next) => text = next,
            None => return,
        }
    }
}

/// The instruction a "Change This" session gets for one section (N-940, N-940g), or None for a section that is not changeable. The session works in a copy of the section's
/// folder only; the shell loads the copy live and undoes it at once when it cannot.
fn change_prompt(section: &str, request: &str) -> Option<String> {
    match section {
        "widgets" => Some(format!(
            "You are changing the widgets of the nisse desktop for the person at this computer. Your working folder is a copy of the widgets folder: change files only inside it, \
and nothing else on this computer. Each widget is a folder with a manifest.json (id, title, order, enabledByDefault, main) and a QML file, which imports Nisse.Shell \
for Theme and the shared pieces. Keep every widget loadable: a widget that fails to load is undone at once. The person asked: {request}"
        )),
        "layout" => Some(format!(
            "You are changing the look and layout of the columns of the nisse desktop for the person at this computer. Your working folder is a copy of the layout folder: change \
files only inside it, and nothing else on this computer. The look is one file there, look.json, a JSON object; every key is optional and a key you leave out keeps its default: \
order (a list with \"applications\" and \"actions\", each once, first is leftmost), applicationsShare and actionsShare (width shares, numbers from 0.5 to 2, default 1), \
textScale (0.8 to 1.5, default 1), spacing (\"compact\", \"normal\" or \"roomy\"), accent (a color like \"#e0623f\", the default; it must be light enough to carry dark text). \
Write look.json with only the keys the request needs, keeping the keys it already has. Nothing else in the folder is used. A file that is not valid is undone at once. \
The person asked: {request}"
        )),
        "shell" => Some(format!(
            "You are changing the AI Native desktop of nisse itself for the person at this computer. Your working folder is a copy of the Plasma containment that draws it: change \
files only inside it, and nothing else on this computer. contents/ui/main.qml is the desktop; it puts the columns side by side and connects them to the applications list, the \
widgets and Plasma's windows. The columns are types of the QML module Nisse.Shell; their source is in /usr/share/nisse/shell/reference for you to read. To change a column, copy \
its file into contents/ui under another name and use that; Nisse.Shell's own types keep their names. Keep ChangeController, both columns and Plasmoid.onActivated working, or the \
person loses their applications and the way to ask you for changes. Do not touch metadata.json. Use only modules that main.qml or the reference files import. The desktop starts \
again with your version; a file that does not load is undone at once. The person asked: {request}"
        )),
        _ => None,
    }
}

/// How long Keep? waits for the whole desktop, counted from when it is up again.
const SHELL_COUNTDOWN_MS: u64 = 30_000;

/// Makes the running desktop agree with the person's version of it, after a change of the section `shell` was taken back.
async fn put_shell_back(own: Option<Arc<nisse_shellmode::own_shell::OwnShell>>, section: &str) {
    let (Some(own), "shell") = (own, section) else { return };
    let _ = tokio::task::spawn_blocking(move || {
        if let Err(e) = own.sync() {
            eprintln!("nisse-daemon: the desktop could not be put back: {e}");
        }
        own.restart_plasma();
    })
    .await;
}

#[interface(name = "org.nisse.Daemon1")]
impl Daemon {
    async fn new_session(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> String {
        let id = Uuid::new_v4().to_string();
        self.core.remember(&id, false).await;
        let _ = Self::sessions_changed(&emitter).await;
        id
    }

    /// The sessions, oldest first, one JSON object per string: `id`, `title` (null until renamed: clients show the
    /// date and time), `created_at` (unix milliseconds), `started`, `keep` ("always", "library" or "drop": what the
    /// next daemon start does to it), `open` (false for a library session waiting to be reopened: clients show it in
    /// their library, not as a tab), `running` (a turn is in progress) and `pending_approvals` (how many are waiting).
    async fn list_sessions(&self) -> Vec<String> {
        let mut out = Vec::new();
        for info in self.core.sessions.list().await {
            let running = self.core.runs.lock().await.get(&info.id).is_some_and(|r| r.running);
            let pending = self.core.approvals.pending_count_for(&info.id).await;
            let session = Session {
                id: info.id,
                title: info.title,
                created_at: info.created_ms,
                started: info.started,
                keep: info.keep,
                open: info.open,
                backend: info.backend,
                running,
                pending_approvals: pending as u32,
            };
            if let Ok(json) = serde_json::to_string(&session) {
                out.push(json);
            }
        }
        out
    }

    /// What happened in a session after event number `after_seq`, as the protocol's `EventsPage` JSON: `events` (oldest
    /// first, at most `limit`, 500 when 0 and never more than 1000), `after`, `last_seq` (the newest number) and `gap`
    /// (events right after `after_seq` are gone because the log keeps a limited number). A client that remembers the last
    /// number it saw asks from there and gets every event it missed exactly once, in order; the same events arrive live as
    /// `SessionEvent` signals. An error for an unknown session.
    async fn events_since(&self, session_id: String, after_seq: u64, limit: u32) -> zbus::fdo::Result<String> {
        if self.core.sessions.get(&session_id).await.is_none() {
            return Err(zbus::fdo::Error::Failed(format!("unknown session: {session_id}")));
        }
        let page = if limit == 0 { 500 } else { limit.min(1000) } as usize;
        let events = self.core.events.since(&session_id, after_seq, page).await;
        serde_json::to_string(&events).map_err(|e| zbus::fdo::Error::Failed(e.to_string()))
    }

    /// Sets what the next daemon start does to a session: "always" (comes back as a tab), "library" (comes back in the
    /// library, the default) or "drop" (forgotten). An error for an unknown session or level.
    async fn set_keep_mode(
        &self,
        session_id: String,
        mode: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<()> {
        let keep =
            Keep::parse(&mode).ok_or_else(|| zbus::fdo::Error::InvalidArgs(format!("unknown keep mode: {mode}")))?;
        match self.core.sessions.set_keep(&session_id, keep).await {
            Ok(problem) => {
                self.core.warn_save(problem);
                let _ = Self::sessions_changed(&emitter).await;
                Ok(())
            }
            Err(message) => Err(zbus::fdo::Error::Failed(message)),
        }
    }

    /// Shows a library session as a tab again. An error for an unknown session.
    async fn open_session(
        &self,
        session_id: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<()> {
        match self.core.sessions.set_open(&session_id, true).await {
            Ok(problem) => {
                self.core.warn_save(problem);
                let _ = Self::sessions_changed(&emitter).await;
                Ok(())
            }
            Err(message) => Err(zbus::fdo::Error::Failed(message)),
        }
    }

    /// Whether remote access is on and whether its server is up, as JSON: `enabled`, `running`, `restarts`, `error`.
    /// An error if the daemon was built without the switch.
    async fn get_remote_access(&self) -> zbus::fdo::Result<String> {
        let remote = self.core.remote()?;
        Ok(remote.status().await.to_json())
    }

    /// Turns remote access on (the daemon runs `claude remote-control` so claude.ai and the phone app can start
    /// sessions on this machine) or off. Returns the status right after; the server comes up in the background, and
    /// `RemoteAccessChanged` follows every change of it. The sessions it starts are Claude's own: they are not tabs and
    /// their approvals are not in the approvals queue.
    async fn set_remote_access(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, enabled: bool) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "SetRemoteAccess", screen_busy(&self.core)).await?;
        self.set_remote_access_inner(enabled).await
    }

    /// Points a session at one of the configured backends (a name from `ListBackends`), or, with an empty name, back at
    /// the default. Its next turn goes there; a conversation already started continues on the new backend. An error for
    /// an unknown session or a backend that is not in the configuration.
    async fn set_session_backend(
        &self,
        session_id: String,
        backend: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<()> {
        let choice = Some(backend).filter(|b| !b.is_empty());
        if let Some(name) = &choice {
            if !self.core.config().backends.iter().any(|b| &b.name == name) {
                return Err(zbus::fdo::Error::InvalidArgs(format!(
                    "no backend named {name:?} in the configuration"
                )));
            }
        }
        match self.core.sessions.set_backend(&session_id, choice.clone()).await {
            Ok(problem) => {
                self.core.warn_save(problem);
                self.core.audit(
                    Some(&session_id),
                    "user",
                    "session-backend",
                    serde_json::json!({ "backend": choice }),
                );
                let _ = Self::sessions_changed(&emitter).await;
                Ok(())
            }
            Err(message) => Err(zbus::fdo::Error::Failed(message)),
        }
    }

    /// The configured backends for a picker, one JSON object per string: `name`, `kind`, `target` ("max-account",
    /// "local-ollama" or "remote-ollama"), `model`, `base_url`, and `default` (it is what chat uses when a session has
    /// no backend of its own).
    async fn list_backends(&self) -> Vec<String> {
        let config = self.core.config();
        let default = config.backend_for(Category::Chat).name.clone();
        config
            .backends
            .iter()
            .map(|b| {
                serde_json::json!({
                    "name": b.name,
                    "kind": b.kind.as_str(),
                    "target": b.target().as_str(),
                    "model": b.model,
                    "base_url": b.base_url,
                    "default": b.name == default,
                })
                .to_string()
            })
            .collect()
    }

    /// The backend a turn of this category goes to right now, as JSON (`category`, `requested`, `name`, `kind`, `target`,
    /// `fell_back`, `note`): the route (or main) checked for reachability, stepping up through its fallbacks. An error
    /// for an unknown category or when nothing in the chain is reachable. Every tool that needs a backend asks this.
    async fn resolve_backend(&self, category: String) -> zbus::fdo::Result<String> {
        let category = Category::parse(&category)
            .ok_or_else(|| zbus::fdo::Error::InvalidArgs(format!("unknown category: {category}")))?;
        let config = self.core.config();
        let requested = config.backend_for(category);
        let resolved = self
            .core
            .resolver
            .resolve(&config, requested)
            .await
            .map_err(|e| zbus::fdo::Error::Failed(e.to_string()))?;
        Ok(serde_json::json!({
            "category": category.as_str(),
            "requested": resolved.requested,
            "name": resolved.backend.name,
            "kind": resolved.backend.kind.as_str(),
            "target": resolved.backend.target().as_str(),
            "fell_back": resolved.fell_back,
            "note": resolved.note,
        })
        .to_string())
    }

    /// The settings the daemon is using, for the settings panel, as JSON: `config` (authority, approval_expiry_secs,
    /// fallback, main, backends, routes, and each backend's `targets` entry), `source` ("file", "default" when there is no
    /// file, or "broken" when the file cannot be used, in which case `config` is what the daemon really uses: the safe
    /// default), `error` (why a broken file is broken), `path` and `system_eye_model` (whether the eye of a person who
    /// chose none is a model, N-621).
    async fn get_config(&self) -> String {
        let (config, source, error) = match load(&self.core.config_path) {
            Ok(config) => (config, "file", None),
            Err(ConfigError::NotFound) => (self.core.default_config(), "default", None),
            Err(e) => (self.core.config(), "broken", Some(e.to_string())),
        };
        // each Ollama model's size and whether it has tools (N-923k), for the settings page's switch; asked together, so one server that is away costs one wait
        let mut asking = tokio::task::JoinSet::new();
        for b in config.backends.iter().filter(|b| b.kind == BackendKind::Ollama) {
            let (resolver, b) = (Arc::clone(&self.core.resolver), b.clone());
            asking.spawn(async move {
                let (billions, state) = resolver.tools_info(&b).await;
                (b.name.clone(), serde_json::json!({ "billions": billions, "tools": state.as_str() }))
            });
        }
        let mut sizes = Vec::new();
        while let Some(done) = asking.join_next().await {
            sizes.extend(done);
        }
        let models: serde_json::Map<String, serde_json::Value> = sizes.into_iter().collect();
        serde_json::json!({
            "config": config.to_json(),
            "models": models,
            "source": source,
            "error": error,
            "path": self.core.config_path.to_string_lossy(),
            "system_eye_model": matches!(
                nisse_config::load_system_eye(&self.core.system_eye),
                Ok(Some(backend)) if backend.kind == BackendKind::Ollama
            ),
        })
        .to_string()
    }

    /// Saves settings from the panel (`config_json` is the `config` object of `GetConfig`, edited) as the file the daemon
    /// reads, after checking them exactly like the file is checked: an invalid config is refused with the reason and
    /// nothing is written. The previous file is kept as `<file>.bak` (even a broken one). Comments in a hand-edited file
    /// are not kept. `by` names the device (required). Returns `GetConfig`'s JSON as it is now. Takes effect on the next
    /// call: the daemon reads the file every time (a remote access server already running keeps the permission mode it
    /// was started with until it restarts).
    async fn set_config(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, config_json: String, by: String) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "SetConfig", screen_busy(&self.core)).await?;
        self.set_config_inner(config_json, by).await
    }

    /// Starts pairing a device (from the computer: the panel shows the code). Returns JSON: `code` (8 digits, works once, for
    /// five minutes; five wrong tries cancel it), `expires_at` (unix seconds), `name` and `role`. `role` is `full`
    /// (everything the desktop panel can do except pairing and revoking devices) or `approver` (see, approve or deny, turn
    /// the kill switch ON).
    async fn start_pairing(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, name: String, role: String) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "StartPairing", screen_busy(&self.core)).await?;
        let role = Role::parse(&role)
            .ok_or_else(|| zbus::fdo::Error::InvalidArgs("role is \"full\" or \"approver\"".into()))?;
        let offer = self
            .core
            .devices
            .start_pairing(&name, role)
            .map_err(|e| zbus::fdo::Error::InvalidArgs(e.to_string()))?;
        self.core.audit(
            None,
            "desktop",
            "device-pairing-started",
            serde_json::json!({ "name": name.trim(), "role": role.as_str() }),
        );
        // the link and its QR code are there only while the port is open: without it a device has no way to answer
        let link = self.core.sync.as_ref().and_then(|s| s.link(&offer.code)).unwrap_or_default();
        Ok(serde_json::json!({
            "code": offer.code,
            "expires_at": offer.expires_at,
            "name": name.trim(),
            "role": role.as_str(),
            "qr": if link.is_empty() { Vec::new() } else { crate::syncport::qr_rows(&link) },
            "link": link,
        })
        .to_string())
    }

    /// Cancels the pairing that is waiting, if any.
    async fn cancel_pairing(&self) {
        self.core.devices.cancel_pairing();
    }

    /// A device presents the one-time code and its own Ed25519 public key (64 hex characters). Returns the paired device as
    /// JSON (its `id` is what it puts in every signed call). Refused for a wrong or used or expired code.
    async fn complete_pairing(
        &self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection,
        code: String,
        public_key_hex: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "CompletePairing", screen_busy(&self.core)).await?;
        self.complete_pairing_inner(&code, &public_key_hex, &emitter).await
    }

    /// The paired devices, one JSON object per string (`id`, `name`, `role`, `public_key_hex`, `created_at`, `last_seen`,
    /// `revoked_at`). Revoked ones stay in the list.
    async fn list_devices(&self) -> Vec<String> {
        self.core
            .devices
            .list()
            .iter()
            .filter_map(|d| serde_json::to_string(d).ok())
            .collect()
    }

    /// Revokes a device: its calls are refused from now on. `by` names who did it (required).
    async fn revoke_device(
        &self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection,
        id: String,
        by: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "RevokeDevice", screen_busy(&self.core)).await?;
        if by.trim().is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs("by must name the device".into()));
        }
        let device = self.core.devices.revoke(&id).map_err(zbus::fdo::Error::InvalidArgs)?;
        self.core.audit(
            None,
            by.trim(),
            "device-revoked",
            serde_json::json!({ "device_id": device.id, "name": device.name }),
        );
        let _ = Self::devices_changed(&emitter).await;
        serde_json::to_string(&device).map_err(|e| zbus::fdo::Error::Failed(e.to_string()))
    }

    /// A call from a paired device: `request_json` is the protocol's `SignedRequest`. The device signs `"nisse-v1\n<device_id>\n
    /// <ts_ms>\n<nonce>\n<method>\n<args_json>"` (one line each, joined by newlines) with its private key; `args_json` is a JSON
    /// array and is signed exactly as sent. Refused (access denied, with the reason) unless the device is paired and not
    /// revoked, `ts_ms` is within a minute of this computer's clock, the signature is valid, the nonce is new, and the
    /// device's role allows the method. Returns `{"ok": <result>}` as JSON. Pairing and revoking devices are never
    /// reachable this way: they happen on the computer.
    async fn device_call(
        &self,
        request_json: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<String> {
        self.device_call_inner(request_json, &emitter).await
    }

    /// How the first-boot setup stands, as JSON: `claude` is "installed", "waiting-for-network" (the fetch of Claude Code
    /// tries again every two minutes), "failed" (it tries again too), "no-room" (too little free space, found before downloading;
    /// it tries again too, N-515d), "not-started" (no status yet) or "unknown"; `windows` is "preparing", "fixing", "installing MEGABYTES" or empty (N-927g). Read from the files
    /// `nisse-fetch-claude` and `nisse-win-run` write, every time.
    async fn get_setup_status(&self) -> String {
        let claude = match std::fs::read_to_string(&self.core.fetch_status) {
            Ok(text) => match text.trim() {
                "installed" => "installed",
                "waiting-for-network" => "waiting-for-network",
                "failed" => "failed",
                "no-room" => "no-room",
                _ => "unknown",
            },
            Err(_) => "not-started",
        };
        // `windows` is what Windows programs are waiting for right now: "preparing" (the first one builds the base Windows folder) or
        // "fixing" (the doctor or a recipe adds something) or "installing MEGABYTES" (a long install, N-927k); empty when nothing is, and for a word this daemon does not know (N-927g).
        // A computer turned off in the middle leaves the word behind, so an old one counts as nothing: `installing` is written again every ten seconds, the others once.
        let age = std::fs::metadata(&self.core.windows_status).and_then(|m| m.modified()).ok().and_then(|at| at.elapsed().ok());
        let within = |seconds| age.is_some_and(|a| a < std::time::Duration::from_secs(seconds));
        let windows = match std::fs::read_to_string(&self.core.windows_status) {
            Ok(text) => match text.trim() {
                word @ ("preparing" | "fixing") if within(2 * 3600) => word.to_string(),
                word if word.strip_prefix("installing ").is_some_and(|n| n.parse::<u32>().is_ok()) && within(300) => word.to_string(),
                _ => String::new(),
            },
            Err(_) => String::new(),
        };
        serde_json::json!({ "claude": claude, "windows": windows }).to_string()
    }

    /// The changes a person can go back to (N-311), newest first, one `UndoEntry` JSON per string: `id` (the BEFORE snapshot, the
    /// number `Undo` takes), `kind` (`ai-turn`, `update` or `package`), `at` (unix ms), `session` and `title` of the chat of an AI
    /// turn, `post`, `bootable` and, when not, `reason`. An AI turn still running is not listed. Empty when this daemon was built
    /// without the undo tool (live media and a root that is not btrfs have nothing to list either); a tool that fails is an error
    /// in words, not an empty list. N-311a: a change an undo undid has `undone_at` (unix ms, else null), and each undo is a line of
    /// its own in its place among them, `UndoRow` JSON: `kind` `undo`, `at`, `to`, `count` (the changes it undid) and `automatic`.
    async fn list_undo(&self) -> zbus::fdo::Result<Vec<String>> {
        let Some(tool) = self.core.undo.clone() else {
            return Ok(Vec::new());
        };
        let listing = tool.list().await.map_err(zbus::fdo::Error::Failed)?;
        let (titles, running) = self.core.undo_context().await;
        let mut entries = build_entries(&listing.rows, &titles, &running);
        let undos = apply_undos(&mut entries, &listing.undos);
        let mut lines: Vec<(i64, bool, String)> = entries
            .iter()
            .filter_map(|e| serde_json::to_string(e).ok().map(|j| (e.at, false, j)))
            .chain(
                undos
                    .iter()
                    .filter_map(|u| serde_json::to_string(u).ok().map(|j| (u.at, true, j))),
            )
            .collect();
        // newest first (a stable sort, so the changes keep their own order); at the same moment the undo comes first, it came last
        lines.sort_by(|a, b| b.0.cmp(&a.0).then(b.1.cmp(&a.1)));
        Ok(lines.into_iter().map(|(_, _, j)| j).collect())
    }

    /// The person's saved setup description (N-708), or empty when there is none.
    async fn get_setup_prompt(&self) -> String {
        self.core
            .setup
            .as_ref()
            .and_then(|s| std::fs::read_to_string(&s.prompt).ok())
            .unwrap_or_default()
    }

    /// Sets the computer up from the person's own description (N-708): keeps it on this machine only (readable by the person
    /// alone), starts a session titled Setup and sends it the approved preamble (N-707) and then the description. The progress
    /// is that session's chat, and its last reply is the summary. Running it again is the same call; the preamble has the AI
    /// check each step first. Returns the session's id.
    async fn run_setup(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, prompt: String, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> zbus::fdo::Result<String> {
        // the setup description is the person's: the AI may not overwrite it (second review of Milestone 2, M4)
        person_confirmed(conn, &header, "RunSetup", screen_busy(&self.core)).await?;
        let Some(setup) = self.core.setup.clone() else {
            return Err(zbus::fdo::Error::Failed("This daemon was built without the setup.".into()));
        };
        let prompt = prompt.trim().to_string();
        if prompt.is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs("Write what you want set up first.".into()));
        }
        if prompt.chars().count() > 20_000 {
            return Err(zbus::fdo::Error::InvalidArgs("That description is too long (20,000 characters at most).".into()));
        }
        let preamble = std::fs::read_to_string(&setup.preamble)
            .map_err(|e| zbus::fdo::Error::Failed(format!("The setup preamble could not be read ({e}).")))?;
        save_private(&setup.prompt, &prompt)
            .map_err(|e| zbus::fdo::Error::Failed(format!("The description could not be saved ({e}).")))?;
        let id = self.new_session(emitter.clone()).await;
        self.rename_session(id.clone(), "Setup".into(), emitter.clone()).await?;
        self.core.audit(
            Some(&id),
            "user",
            "setup-run",
            serde_json::json!({ "characters": prompt.chars().count() }),
        );
        let message = format!("{}\n\n# What the person wants\n\n{}\n", preamble.trim_end(), prompt);
        self.send_message(id.clone(), message, emitter).await;
        Ok(id)
    }

    /// The AI asks the person for a secret (N-706): returns the ask's id at once and sends `SecretRequested`; the panel shows a
    /// password box, stores the value in the wallet itself and calls `AnswerSecret`. The AI's tool then waits with `WaitSecret`.
    async fn request_secret(
        &self,
        name: String,
        why: String,
        session: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<String> {
        nisse_secrets::valid_name(&name).map_err(zbus::fdo::Error::InvalidArgs)?;
        let why: String = why.chars().filter(|c| !c.is_control()).take(300).collect();
        let id = Uuid::new_v4().to_string();
        let ask = SecretAsk { id: id.clone(), name: name.clone(), why: why.clone(), session: session.clone(), asked_at: unix_now(), answer: None };
        {
            let mut asks = self.core.secret_asks.lock();
            // forget asks long over
            asks.retain(|_, a| unix_now() - a.asked_at <= 2 * SECRET_ASK_SECS);
            asks.insert(id.clone(), ask);
        }
        let session_ref = (!session.is_empty()).then_some(session.as_str());
        self.core.audit(session_ref, "claude", "secret-asked", serde_json::json!({ "name": name, "why": why }));
        let _ = Self::secret_requested(&emitter, &id, &name, &why, &session).await;
        Ok(id)
    }

    /// Waits up to `seconds` (1 to 60) for the answer to an ask: pending, stored, declined or timed out (after 15 minutes).
    async fn wait_secret(&self, id: String, seconds: u32) -> zbus::fdo::Result<String> {
        let deadline = tokio::time::Instant::now() + std::time::Duration::from_secs(u64::from(seconds.clamp(1, 60)));
        loop {
            // made before the state is read, so an answer in between still wakes it
            let changed = self.core.secret_asks.changed.notified();
            let state = self
                .core
                .secret_asks
                .state(&id)
                .ok_or_else(|| zbus::fdo::Error::Failed(format!("There is no ask for a secret with the id {id}.")))?;
            if state != "pending" {
                return Ok(state);
            }
            if tokio::time::timeout_at(deadline, changed).await.is_err() {
                return Ok(self.core.secret_asks.state(&id).unwrap_or_else(|| "timed out".into()));
            }
        }
    }

    /// The password box and nothing else (N-812d): the panel asks it before it puts a secret in the wallet, so a cancelled box
    /// leaves nothing saved; the AnswerSecret that follows is answered at once, the password being kept for the panel.
    async fn confirm(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection) -> zbus::fdo::Result<()> {
        person_confirmed(conn, &header, "Confirm", screen_busy(&self.core)).await
    }

    /// The panel's answer to an ask: stored (the value is in the wallet) or declined. Once only.
    async fn answer_secret(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, id: String, answer: String) -> zbus::fdo::Result<()> {
        person_confirmed(conn, &header, "AnswerSecret", screen_busy(&self.core)).await?;
        if answer != "stored" && answer != "declined" {
            return Err(zbus::fdo::Error::InvalidArgs(format!("{answer:?} is not an answer: stored or declined.")));
        }
        let (name, session) = {
            let mut asks = self.core.secret_asks.lock();
            let ask = asks
                .get_mut(&id)
                .ok_or_else(|| zbus::fdo::Error::Failed(format!("There is no ask for a secret with the id {id}.")))?;
            if ask.answer.is_some() || unix_now() - ask.asked_at > SECRET_ASK_SECS {
                return Err(zbus::fdo::Error::Failed(format!("The ask for {} was already answered or timed out.", ask.name)));
            }
            ask.answer = Some(answer.clone());
            (ask.name.clone(), ask.session.clone())
        };
        self.core.secret_asks.changed.notify_waiters();
        let session_ref = (!session.is_empty()).then_some(session.as_str());
        self.core.audit(session_ref, "person", "secret-answered", serde_json::json!({ "name": name, "answer": answer }));
        Ok(())
    }

    /// The asks still waiting on the person, oldest first, one JSON object per string: `id`, `name`, `why`, `session`,
    /// `asked_at` (unix seconds). For a panel that starts while an ask waits.
    async fn pending_secrets(&self) -> Vec<String> {
        let now = unix_now();
        let mut asks: Vec<SecretAsk> = self
            .core
            .secret_asks
            .lock()
            .values()
            .filter(|a| a.answer.is_none() && now - a.asked_at <= SECRET_ASK_SECS)
            .cloned()
            .collect();
        asks.sort_by_key(|a| a.asked_at);
        asks.iter().filter_map(|a| serde_json::to_string(a).ok()).collect()
    }

    /// Every secret this computer keeps, by area, without a value (`nisse_secrets::ledger`), as one JSON object.
    async fn list_secrets(&self) -> zbus::fdo::Result<String> {
        let Some(secrets) = self.core.secrets.clone() else {
            return Err(zbus::fdo::Error::Failed("This daemon was built without the secrets ledger.".into()));
        };
        let ledger = tokio::task::spawn_blocking(move || {
            let mut runner = secrets.runner.lock().unwrap_or_else(|p| p.into_inner());
            nisse_secrets::ledger(runner.as_mut(), &secrets.home)
        })
        .await
        .map_err(|e| zbus::fdo::Error::Failed(e.to_string()))?;
        Ok(ledger.to_string())
    }

    /// Removes nisse's own secret `name` from the wallet (Settings' Remove). Recorded in the audit log.
    async fn remove_secret(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, name: String) -> zbus::fdo::Result<()> {
        person_confirmed(conn, &header, "RemoveSecret", screen_busy(&self.core)).await?;
        let Some(secrets) = self.core.secrets.clone() else {
            return Err(zbus::fdo::Error::Failed("This daemon was built without the secrets ledger.".into()));
        };
        let gone = name.clone();
        tokio::task::spawn_blocking(move || {
            let mut runner = secrets.runner.lock().unwrap_or_else(|p| p.into_inner());
            nisse_secrets::remove(runner.as_mut(), &gone)
        })
        .await
        .map_err(|e| zbus::fdo::Error::Failed(e.to_string()))?
        .map_err(zbus::fdo::Error::Failed)?;
        self.core.audit(None, "person", "secret-removed", serde_json::json!({ "name": name }));
        Ok(())
    }

    /// The AI's quiet jobs (N-701), sorted by name, one JSON object per string: `name`, `purpose`, `schedule`, `command`,
    /// `session`, `created` and `last` (`result` ok or failed, `exit`, `finished`, `tail`; null before the first run).
    async fn list_jobs(&self) -> Vec<String> {
        let Some(jobs) = self.core.jobs.clone() else {
            return Vec::new();
        };
        let list = tokio::task::spawn_blocking(move || nisse_jobs::list(&jobs.paths)).await.unwrap_or_default();
        list.iter().map(|j| j.to_string()).collect()
    }

    /// Stops a quiet job and deletes it: the person's Stop button (N-701). Recorded in the audit log.
    async fn remove_job(&self, name: String) -> zbus::fdo::Result<()> {
        let Some(jobs) = self.core.jobs.clone() else {
            return Err(zbus::fdo::Error::Failed("This computer has no jobs.".into()));
        };
        let job = name.clone();
        tokio::task::spawn_blocking(move || {
            let mut runner = jobs.runner.lock().unwrap_or_else(|p| p.into_inner());
            nisse_jobs::remove(&jobs.paths, &job, runner.as_mut())
        })
        .await
        .map_err(|e| zbus::fdo::Error::Failed(e.to_string()))?
        .map_err(zbus::fdo::Error::Failed)?;
        self.core.audit(None, "person", "job-removed", serde_json::json!({ "job": name }));
        Ok(())
    }

    /// Puts the system back to the state BEFORE the change `snapshot` (an `id` of `ListUndo`) and restarts the computer at once.
    /// That undoes every change made since, not just this one; home and data are not covered (they are not in the snapshots).
    /// Refused, in words: while any chat is working (the restart would cut it off), for a number `ListUndo` does not list, and for
    /// a snapshot that cannot boot any more. `by` names the device (required). The audit record is written BEFORE the tool runs,
    /// because the computer restarts as it ends. Returns `{"snapshot": N, "restarting": true}`.
    async fn undo(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, snapshot: u64, by: String) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "Undo", screen_busy(&self.core)).await?;
        if by.trim().is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs("by must name the device".into()));
        }
        let Some(tool) = self.core.undo.clone() else {
            return Err(zbus::fdo::Error::Failed(
                "undo is not available on this system (it needs the installed system with snapshots)".into(),
            ));
        };
        let (titles, running) = self.core.undo_context().await;
        if !running.is_empty() {
            return Err(zbus::fdo::Error::Failed(
                "a chat is still working: stop it first, because the restart would cut it off".into(),
            ));
        }
        let listing = tool.list().await.map_err(zbus::fdo::Error::Failed)?;
        let mut entries = build_entries(&listing.rows, &titles, &running);
        apply_undos(&mut entries, &listing.undos);
        let Some(entry) = entries.iter().find(|e| e.id == snapshot) else {
            return Err(zbus::fdo::Error::Failed(
                "that is not a change nisse can undo (it may be gone already: look at the list again)".into(),
            ));
        };
        if entry.undone_at.is_some() {
            return Err(zbus::fdo::Error::Failed(
                "that change was undone already: look at the list again".into(),
            ));
        }
        if !entry.bootable {
            return Err(zbus::fdo::Error::Failed(format!(
                "that change cannot be undone any more: {}",
                entry.reason.as_deref().unwrap_or("its snapshot cannot boot")
            )));
        }
        self.core.audit(
            entry.session.as_deref(),
            by.trim(),
            "rollback",
            serde_json::json!({ "snapshot": snapshot, "kind": entry.kind, "post": entry.post, "at": entry.at }),
        );
        if let Err(error) = tool.rollback(snapshot, "undone from the panel").await {
            self.core.audit(
                entry.session.as_deref(),
                by.trim(),
                "rollback-failed",
                serde_json::json!({ "snapshot": snapshot, "error": error }),
            );
            return Err(zbus::fdo::Error::Failed(error));
        }
        Ok(serde_json::json!({ "snapshot": snapshot, "restarting": true }).to_string())
    }

    /// Whether the AI used the screen in the last few seconds (N-621).
    async fn get_screen_use(&self) -> bool {
        self.core.screen_mark.as_deref().is_some_and(crate::screen::in_use)
    }

    /// Whether the kill switch is on, as JSON: `engaged`, `by` (the device), `reason`, `since` (unix seconds).
    async fn get_kill_switch(&self) -> String {
        self.core.kill.status().to_json()
    }

    /// Stops all AI activity at once: every running turn and everything it started (the whole process tree) is killed,
    /// queued messages are dropped, approvals waiting for an answer are denied, the remote access server is stopped, and
    /// new work is refused until `ReleaseKillSwitch`. Nothing is rolled back. `by` names the device (required); the
    /// first person to engage it stays on record. Returns the status.
    async fn engage_kill_switch(
        &self,
        by: String,
        reason: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<String> {
        if by.trim().is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs("by must name the device".into()));
        }
        if self.core.kill.engage(by.trim(), &reason, now_secs()) {
            let status = self.core.kill.status();
            self.core.audit(
                None,
                by.trim(),
                "kill-switch",
                serde_json::json!({ "engaged": true, "reason": status.reason }),
            );
            // Running turns first: each gets a plain line, then exactly one SessionDone.
            let running: Vec<String> = {
                let runs = self.core.runs.lock().await;
                runs.iter()
                    .filter(|(_, r)| r.running)
                    .map(|(id, _)| id.clone())
                    .collect()
            };
            let line = format!(
                "AI activity was stopped by the kill switch (turned on by {}).",
                by.trim()
            );
            for id in running {
                self.core.emit_error(&emitter, &id, &line).await;
                self.stop_run(&id, &emitter).await;
            }
            // what the AI detached from its process tree (setsid, a double fork) is still in this unit
            crate::runner::kill_detached();
            // What waits for an answer will never get one that matters.
            for approval in self.core.approvals.list(Some(ApprovalState::Pending)).await {
                let _ = self
                    .core
                    .approvals
                    .decide(&approval.id, false, by.trim(), "the kill switch was turned on")
                    .await;
            }
            if let Some(remote) = &self.core.remote {
                remote.stop_for_exit().await;
            }
        }
        // Even when it was already on: a service that missed it the first time is put right.
        self.core.tell_screen(true).await;
        // The AI's quiet jobs too (review of Milestone 2, finding 6): one running now is stopped; later runs read the
        // switch's file themselves and record "stopped" (nisse-jobs run).
        let _ = tokio::process::Command::new("systemctl")
            .args(["--user", "stop", "nisse-job-*.service"])
            .stdin(std::process::Stdio::null())
            .stdout(std::process::Stdio::null())
            .stderr(std::process::Stdio::null())
            .status()
            .await;
        Ok(self.core.kill.status().to_json())
    }

    /// Turns the kill switch off: new work is accepted again, and the remote access server comes back if its switch is
    /// on. Nothing that was stopped is restarted. `by` names the device (required). Returns the status.
    async fn release_kill_switch(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, by: String) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "ReleaseKillSwitch", screen_busy(&self.core)).await?;
        self.release_kill_switch_inner(by).await
    }

    /// How much of the account's limits is used and how many tokens went where, as JSON: `max` (`five_hour` and
    /// `seven_day` with `utilization` 0 to 1, `resets_at`, `status`, `expired`; `observed_at`; `others`) and `tokens`
    /// (`today` and `week`, per backend). The windows come from what the CLI reported at the start of the last turn
    /// (and from `RefreshUsage`), so they are as old as `observed_at`.
    async fn get_usage(&self) -> String {
        self.core.usage.snapshot(now_secs()).to_string()
    }

    /// Reads the account's limits now (the CLI's `/usage` report: no model call, no cost) and returns the same JSON as
    /// `GetUsage` plus `refreshed`, false when the report could not be had or understood (the numbers are then the
    /// last known).
    async fn refresh_usage(&self) -> String {
        let refreshed = self.core.refresh_usage().await;
        let mut snapshot = self.core.usage.snapshot(now_secs());
        snapshot["refreshed"] = serde_json::Value::Bool(refreshed);
        snapshot.to_string()
    }

    /// Names a session; an empty name goes back to none. Every client is told through `SessionsChanged`.
    async fn rename_session(
        &self,
        session_id: String,
        title: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<()> {
        match self.core.sessions.rename(&session_id, &title).await {
            Ok(problem) => {
                if let Some(problem) = problem {
                    self.core
                        .audit(None, "daemon", "state-warning", serde_json::json!({ "error": problem }));
                }
                let _ = Self::sessions_changed(&emitter).await;
                Ok(())
            }
            Err(message) => Err(zbus::fdo::Error::Failed(message)),
        }
    }

    /// Closes a session: stops its running turn (one `SessionDone`), drops its queued messages, denies the approvals
    /// still waiting on it and forgets it. An error for an unknown session.
    async fn close_session(
        &self,
        session_id: String,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> zbus::fdo::Result<()> {
        if self.core.sessions.get(&session_id).await.is_none() {
            return Err(zbus::fdo::Error::Failed(format!("unknown session: {session_id}")));
        }
        self.stop_run(&session_id, &emitter).await;
        self.core.runs.lock().await.remove(&session_id);
        let denied = self
            .core
            .approvals
            .deny_pending_for(&session_id, "daemon", "the session was closed")
            .await;
        self.core.events.forget(&session_id).await;
        let (_, problem) = self.core.sessions.remove(&session_id).await;
        if let Some(problem) = problem {
            self.core
                .audit(None, "daemon", "state-warning", serde_json::json!({ "error": problem }));
        }
        self.core.audit(
            Some(&session_id),
            "user",
            "session-closed",
            serde_json::json!({ "approvals_denied": denied }),
        );
        let _ = Self::sessions_changed(&emitter).await;
        Ok(())
    }

    async fn send_message(&self, session_id: String, text: String, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) {
        if self.core.sessions.get(&session_id).await.is_none() {
            let _ = Self::session_error(&emitter, &session_id, &format!("unknown session: {session_id}")).await;
            let _ = Self::session_done(&emitter, &session_id).await; // every message ends with a Done: the panel unlocks
            return;
        }
        self.core
            .emit_event(&emitter, &session_id, EventKind::UserMessage { text: text.clone() })
            .await;
        if self.core.kill.is_engaged() {
            self.core
                .emit_error(&emitter, &session_id, &self.core.paused_message())
                .await;
            self.core.emit_done(&emitter, &session_id).await;
            return;
        }
        // Talking to a library session (from any client) brings it back as a tab.
        if self
            .core
            .sessions
            .list()
            .await
            .iter()
            .any(|s| s.id == session_id && !s.open)
        {
            if let Ok(problem) = self.core.sessions.set_open(&session_id, true).await {
                self.core.warn_save(problem);
                let _ = Self::sessions_changed(&emitter).await;
            }
        }
        self.core.audit(
            Some(&session_id),
            "user",
            "message",
            serde_json::json!({ "text": text }),
        );

        let mut runs = self.core.runs.lock().await;
        let state = runs.entry(session_id.clone()).or_default();
        if state.running {
            state.queue.push_back(text);
            return;
        }
        state.running = true;
        state.generation += 1;
        let handle = tokio::spawn(drive(
            self.core.clone(),
            emitter.to_owned(),
            session_id,
            text,
            state.generation,
        ));
        state.abort = Some(handle.abort_handle());
    }

    /// Stops the running turn of `session_id` and drops its queued messages. Returns false (and emits nothing) if
    /// the session was not running; otherwise emits exactly one SessionDone.
    async fn cancel(&self, session_id: String, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> bool {
        if !self.stop_run(&session_id, &emitter).await {
            return false;
        }
        self.core
            .audit(Some(&session_id), "user", "cancel", serde_json::json!({}));
        true
    }

    /// (name, kind, base_url, model) of the backend used for chat when a session has none of its own; empty strings
    /// where a field does not apply.
    async fn get_backend(&self) -> (String, String, String, String) {
        let config = self.core.config();
        let backend = config.backend_for(Category::Chat);
        let kind = backend.kind.as_str();
        (
            backend.name.clone(),
            kind.to_string(),
            backend.base_url.clone().unwrap_or_default(),
            backend.model.clone().unwrap_or_default(),
        )
    }

    /// "autonomous" or "supervised": how much the AI may do without asking.
    async fn get_authority(&self) -> String {
        self.core.config().authority.as_str().to_string()
    }

    /// The last `n` audit records, one JSON object per string.
    async fn audit_tail(&self, n: u32) -> Vec<String> {
        nisse_audit::tail(&self.core.audit_path, n as usize)
            .unwrap_or_default()
            .iter()
            .filter_map(|record| serde_json::to_string(record).ok())
            .collect()
    }

    /// Searches the audit log: `query_json` has any of `session`, `tool`, `kind`, `source` ("daemon" or "terminal"), `since`
    /// and `until` (RFC 3339, inclusive), `text` (what was said or run, any case), `limit` (default 100, at most 1000) and
    /// `offset`. Returns JSON: `records` (newest first, in the log's own record format), `total` (all matches), `scanned`,
    /// `offset`, `limit`. An error for a query that is not JSON or a time that cannot be read.
    async fn search_audit(&self, query_json: String) -> zbus::fdo::Result<String> {
        let query = audit_query(&query_json)?;
        let (limit, offset) = (query.limit, query.offset);
        let page = nisse_audit::search(&self.core.audit_path, &query)
            .map_err(|e| zbus::fdo::Error::InvalidArgs(e.to_string()))?;
        Ok(serde_json::json!({
            "records": page.records,
            "total": page.total,
            "scanned": page.scanned,
            "offset": offset,
            "limit": if limit == 0 { nisse_audit::DEFAULT_PAGE } else { limit.min(nisse_audit::PAGE_LIMIT) },
        })
        .to_string())
    }

    /// Every record that matches (same query as `SearchAudit`, but `limit` and `offset` do not apply; at most 50,000),
    /// newest first, one JSON record per line in the audit log's own format, so another client can read it the same way.
    async fn export_audit(&self, query_json: String) -> zbus::fdo::Result<String> {
        let query = audit_query(&query_json)?;
        nisse_audit::export_jsonl(&self.core.audit_path, &query)
            .map_err(|e| zbus::fdo::Error::InvalidArgs(e.to_string()))
    }

    /// Asks for an approval and returns its id. `detail_json` is whatever the decider needs to see (a JSON object, or
    /// empty). It expires after the configured `approval_expiry_secs`.
    async fn request_approval(
        &self,
        session_id: String,
        asked_by: String,
        tool: String,
        summary: String,
        detail_json: String,
    ) -> zbus::fdo::Result<String> {
        if asked_by.is_empty() {
            return Err(zbus::fdo::Error::InvalidArgs(
                "asked_by must name the asking device".into(),
            ));
        }
        if self.core.kill.is_engaged() {
            return Err(zbus::fdo::Error::Failed(self.core.paused_message()));
        }
        let detail = if detail_json.trim().is_empty() {
            serde_json::json!({})
        } else {
            serde_json::from_str(&detail_json)
                .map_err(|e| zbus::fdo::Error::InvalidArgs(format!("detail is not JSON: {e}")))?
        };
        let approval = self
            .core
            .approvals
            .request(
                NewApproval {
                    session: Some(session_id).filter(|s| !s.is_empty()),
                    asked_by,
                    tool,
                    summary,
                    detail,
                },
                self.core.config().approval_expiry_secs,
            )
            .await;
        Ok(approval.id)
    }

    /// Blocks until the approval is decided or expires, then returns it as JSON.
    async fn wait_approval(&self, id: String) -> zbus::fdo::Result<String> {
        match self.core.approvals.wait(&id).await {
            Some(approval) => Ok(approval_json(&approval)),
            None => Err(approval_error(DecideError::NotFound)),
        }
    }

    /// Like `WaitApproval`, but gives up after `seconds` (at most 60) and returns the approval as it is then, still
    /// pending if nobody has answered. For clients that wait a long time: one call that blocks for the whole approval
    /// time can be cut off by the bus, so they ask again and again.
    async fn wait_approval_for(&self, id: String, seconds: u32) -> zbus::fdo::Result<String> {
        let limit = std::time::Duration::from_secs(u64::from(seconds.clamp(1, 60)));
        match tokio::time::timeout(limit, self.core.approvals.wait(&id)).await {
            Ok(Some(approval)) => Ok(approval_json(&approval)),
            Ok(None) => Err(approval_error(DecideError::NotFound)),
            Err(_) => match self.core.approvals.get(&id).await {
                Some(approval) => Ok(approval_json(&approval)),
                None => Err(approval_error(DecideError::NotFound)),
            },
        }
    }

    /// The approvals, oldest first, one JSON object per string. `state` is "pending", "approved", "denied" or
    /// "expired"; empty means all.
    async fn list_approvals(&self, state: String) -> zbus::fdo::Result<Vec<String>> {
        let filter = if state.is_empty() {
            None
        } else {
            Some(
                ApprovalState::parse(&state)
                    .ok_or_else(|| zbus::fdo::Error::InvalidArgs(format!("unknown approval state: {state}")))?,
            )
        };
        Ok(self
            .core
            .approvals
            .list(filter)
            .await
            .iter()
            .map(approval_json)
            .collect())
    }

    /// Approves `id` as `device`; returns the approval as JSON. An error if it was already decided or expired.
    async fn approve(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, id: String, device: String) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "Approve", screen_busy(&self.core)).await?;
        self.approve_inner(id, device).await
    }

    /// Denies `id` as `device` with an optional reason; returns the approval as JSON.
    async fn deny(&self, id: String, device: String, reason: String) -> zbus::fdo::Result<String> {
        let approval = self
            .core
            .approvals
            .decide(&id, false, &device, &reason)
            .await
            .map_err(approval_error)?;
        Ok(approval_json(&approval))
    }

    /// The AI asks the person for a secret (N-706): the panel shows a password box for `name`, saying `why`.
    #[zbus(signal)]
    async fn secret_requested(emitter: &SignalEmitter<'_>, id: &str, name: &str, why: &str, session: &str) -> zbus::Result<()>;

    /// New Messages and To-Do (N-940): the items in the given states as a JSON array of the protocol's `InboxItem`, newest first. `states_json` is a JSON array of
    /// `new`, `todo`, `archived` and `answered`; empty or unreadable means the new ones. Empty when the AI Native shell is not in use.
    async fn list_items(&self, states_json: &str) -> String {
        let Some(inbox) = &self.core.inbox else { return "[]".to_string() };
        let items = inbox.lock().map(|store| store.list(&parse_item_states(states_json))).unwrap_or_default();
        serde_json::to_string(&items).unwrap_or_else(|_| "[]".to_string())
    }

    /// Moves an item to a state (`todo`, `archived`, `answered`, or `new` again). False for an unknown item or state. Signals `ItemsChanged`.
    async fn set_item_state(&self, id: &str, state: &str, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> bool {
        let (Some(inbox), Some(state)) = (&self.core.inbox, item_state(state)) else { return false };
        let done = inbox.lock().map(|mut store| store.set_state(id, state, now_ms() as u64).is_ok()).unwrap_or(false);
        if done {
            self.core.items_news.notify_waiters();
            let _ = Self::items_changed(&emitter).await;
        }
        done
    }

    /// Reverts the last change made to an item since the daemon started (the Archive undo); returns that item's id, or an empty string when there was nothing to undo.
    async fn undo_last_item_change(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> String {
        let Some(inbox) = &self.core.inbox else { return String::new() };
        let id = inbox.lock().ok().and_then(|mut store| store.undo_last(now_ms() as u64)).unwrap_or_default();
        if !id.is_empty() {
            self.core.items_news.notify_waiters();
            let _ = Self::items_changed(&emitter).await;
        }
        id
    }

    /// The Schedule box (N-940i): what is shown and not over yet, in order, as a JSON array of the protocol's `ScheduleEntry`. Empty when there is none.
    async fn list_entries(&self) -> String {
        let Some(schedule) = &self.core.schedule else { return "[]".to_string() };
        let now = now_ms() as u64;
        let entries = schedule.lock().map(|s| s.upcoming(now, &crate::local_time::date_of(now), &crate::local_time::midnight)).unwrap_or_default();
        serde_json::to_string(&entries).unwrap_or_else(|_| "[]".to_string())
    }

    /// The person adds an entry (N-940i): `day` is a date like `2026-12-28`, `start` and `end` are times of day (`15:00`, `3 PM`). With no start it lasts all day;
    /// `end` may be empty. Returns the new entry's id, or an empty string for a date or time that cannot be read. Signals `EntriesChanged`.
    async fn add_entry(&self, title: &str, day: &str, start: &str, end: &str) -> String {
        let (Some(schedule), Some(when)) = (&self.core.schedule, crate::schedule::when(day, "", start, end)) else { return String::new() };
        let id = schedule.lock().ok().and_then(|mut s| s.add(title, when, now_ms() as u64)).unwrap_or_default();
        if !id.is_empty() {
            self.core.entries_changed();
        }
        id
    }

    /// Hides an entry or brings it back (N-940i); with one that repeats, all of them. The AI learns from what is hidden. False for an unknown entry.
    async fn set_entry_hidden(&self, id: &str, hidden: bool) -> bool {
        let Some(schedule) = &self.core.schedule else { return false };
        let done = schedule.lock().map(|mut s| s.set_hidden(id, hidden, now_ms() as u64)).unwrap_or(false);
        if done {
            self.core.entries_changed();
        }
        done
    }

    /// Puts an application on the watch list (N-940): the AI reads that app's windows from now on and turns what it finds into items. The person's button and the AI
    /// (when the person asks it to) both call this; either is recorded in the audit log. False for an id that is not an application id, or when there is no list.
    async fn watch_app(&self, app_id: &str, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> bool {
        let Some(list) = &self.core.watch else { return false };
        let done = list.lock().map(|mut l| l.add(app_id).is_ok()).unwrap_or(false);
        if done {
            self.core.audit(None, "caller", "watch-app", serde_json::json!({ "app": app_id }));
            self.chosen(format!("{}{}", nisse_inbox::setup::WATCH, nisse_inbox::watchlist::plain_id(app_id)), true, &emitter).await;
        }
        done
    }

    /// Takes an application off the watch list; it is not read again. False when there is no list.
    async fn unwatch_app(&self, app_id: &str, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> bool {
        let Some(list) = &self.core.watch else { return false };
        let done = list.lock().map(|mut l| l.remove(app_id).is_ok()).unwrap_or(false);
        if done {
            self.core.audit(None, "caller", "unwatch-app", serde_json::json!({ "app": app_id }));
            self.chosen(format!("{}{}", nisse_inbox::setup::WATCH, nisse_inbox::watchlist::plain_id(app_id)), false, &emitter).await;
        }
        done
    }

    /// The watched applications as a JSON array of application ids, sorted.
    async fn list_watched(&self) -> String {
        let Some(list) = &self.core.watch else { return "[]".to_string() };
        let apps = list.lock().map(|l| l.list()).unwrap_or_default();
        serde_json::to_string(&apps).unwrap_or_else(|_| "[]".to_string())
    }

    /// Which widgets the person turned on or off in the Actions column, as a JSON object of widget id to true or false (N-940d). One that is not in it was never chosen and
    /// follows its own default. A paired phone shares these; `SharedSetupChanged` says when it changed one.
    async fn list_widget_choices(&self) -> String {
        let choices = self.core.shared.as_ref().and_then(|s| s.lock().ok().map(|s| s.with_prefix(nisse_inbox::setup::WIDGET))).unwrap_or_default();
        serde_json::to_string(&choices).unwrap_or_else(|_| "{}".to_string())
    }

    /// The person turned a widget on or off (N-940d). False for an id that is not a widget id.
    async fn set_widget_shown(&self, widget: &str, shown: bool, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> bool {
        let key = format!("{}{widget}", nisse_inbox::setup::WIDGET);
        self.chosen(key.clone(), shown, &emitter).await;
        self.core.shared.as_ref().and_then(|s| s.lock().ok().map(|s| s.choices().contains_key(&key))).unwrap_or(false)
    }

    /// The watch list or a widget choice changed, here or on a paired device (N-940d).
    #[zbus(signal)]
    async fn shared_setup_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;

    /// Sync with paired devices (N-940d) as JSON: `enabled`, `state` (`off`, `waiting` for a private network, `on` or `failed`), `networks` it listens on and `error`.
    async fn get_sync(&self) -> String {
        let status = self.core.sync.as_ref().map(|s| s.status());
        serde_json::to_string(&status).unwrap_or_default()
    }

    /// Turns the port for paired devices on or off. It opens only on Tailscale or Cloudflare WARP, never on an ordinary network. Returns the same JSON as `GetSync`.
    async fn set_sync(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, enabled: bool) -> zbus::fdo::Result<String> {
        person_confirmed(conn, &header, "SetSync", screen_busy(&self.core)).await?;
        let Some(sync) = &self.core.sync else { return Err(zbus::fdo::Error::Failed("This daemon was built without Sync.".into())) };
        sync.set_enabled(enabled).map_err(|e| zbus::fdo::Error::Failed(format!("The switch could not be saved ({e}).")))?;
        self.core.audit(None, "desktop", "sync", serde_json::json!({ "enabled": enabled }));
        Ok(self.get_sync().await)
    }

    /// Sync was turned on or off, or a private network came or went (N-940d).
    #[zbus(signal)]
    async fn sync_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;

    /// "Change This" (N-940): the person asks, in words, for a change to one section of the AI Native desktop (`widgets`). The section's folder is copied to a staged
    /// folder and a session of the active AI starts there, allowed to write only inside it (the guard rule); when it finishes the staged version is shown live and
    /// `ChangeReady` starts a 15 second countdown for Keep? Yes or No. Returns JSON: `{"ok": true, "session": id}` or `{"ok": false, "error": words}`.
    async fn change_section(
        &self,
        #[zbus(header)] header: zbus::message::Header<'_>,
        #[zbus(connection)] conn: &zbus::Connection,
        section: &str,
        request: &str,
        #[zbus(signal_emitter)] emitter: SignalEmitter<'_>,
    ) -> String {
        let fail = |why: &str| serde_json::json!({ "ok": false, "error": why }).to_string();
        if let Err(e) = person_only(conn, &header).await {
            return fail(&e.to_string());
        }
        let Some(changes) = self.core.changes.clone() else { return fail("This computer is not using the AI Native desktop.") };
        if request.trim().is_empty() {
            return fail("Say what to change.");
        }
        if self.core.kill.is_engaged() {
            return fail(&self.core.paused_message());
        }
        let Some(prompt) = change_prompt(section, request).filter(|_| section != "shell" || self.core.own_shell.is_some()) else { return fail("That section cannot be changed.") };
        let staged = match changes.lock().map(|mut m| m.begin(section)) {
            Ok(Ok(staged)) => staged,
            Ok(Err(e)) if e.kind() == std::io::ErrorKind::AlreadyExists => return fail("Another change is waiting for your answer."),
            Ok(Err(e)) => return fail(&format!("That section cannot be changed ({e}).")),
            Err(_) => return fail("The change service is not available."),
        };
        if let (Some(own), "shell") = (&self.core.own_shell, section) {
            if let Err(e) = own.seed(&staged) {
                let _ = changes.lock().map(|mut m| m.answer(false));
                return fail(&format!("The desktop could not be copied ({e})."));
            }
        }
        let id = Uuid::new_v4().to_string();
        self.core.remember(&id, false).await;
        if let Ok(problem) = self.core.sessions.set_open(&id, false).await {
            self.core.warn_save(problem); // a throwaway session stays out of the tabs
        }
        if let Ok(mut map) = self.core.confine.lock() {
            map.insert(id.clone(), staged);
        }
        self.core.audit(Some(&id), "user", "change-this", serde_json::json!({ "section": section, "request": request }));
        let core = self.core.clone();
        let owned = emitter.to_owned();
        let session = id.clone();
        let mut runs = self.core.runs.lock().await;
        let state = runs.entry(id.clone()).or_default();
        state.running = true;
        state.generation += 1;
        let generation = state.generation;
        let section = section.to_string();
        let handle = tokio::spawn(async move {
            drive(core.clone(), owned.clone(), session.clone(), prompt, generation).await;
            // the desktop takes a while to start again: until it is up the countdown is only a safety net
            let shell = core.own_shell.clone().filter(|_| section == "shell");
            let wait = if shell.is_some() { 4 * SHELL_COUNTDOWN_MS } else { CHANGE_COUNTDOWN_MS };
            let mut presented = changes.lock().map(|mut m| m.present(now_ms() as u64, wait)).map_err(|e| e.to_string());
            if let (Ok(Ok(())), Some(own)) = (&presented, shell) {
                let tried = tokio::task::spawn_blocking(move || own.sync().map_err(|e| e.to_string()).and_then(|_| own.restart_and_watch(std::time::Duration::from_secs(12)))).await;
                match tried.unwrap_or_else(|e| Err(e.to_string())) {
                    Ok(()) => {
                        let _ = changes.lock().map(|mut m| m.wait_until(now_ms() as u64 + SHELL_COUNTDOWN_MS));
                    }
                    Err(why) => presented = Ok(Err(std::io::Error::other(why))),
                }
            }
            match presented {
                Ok(Ok(())) => {
                    let seconds = if section == "shell" { SHELL_COUNTDOWN_MS } else { CHANGE_COUNTDOWN_MS } / 1000;
                    let _ = Daemon::change_ready(&owned, &section, seconds as u32).await;
                }
                other => {
                    let why = match other {
                        Ok(Err(e)) => e.to_string(),
                        Err(e) => e,
                        Ok(Ok(())) => unreachable!(),
                    };
                    let _ = changes.lock().map(|mut m| m.answer(false));
                    put_shell_back(core.own_shell.clone(), &section).await;
                    let _ = Daemon::change_reverted(&owned, &section, &format!("The change could not be shown, so it was undone ({why}).")).await;
                }
            }
            if let Ok(mut map) = core.confine.lock() {
                map.remove(&session);
            }
        });
        if let Some(state) = runs.get_mut(&id) {
            state.abort = Some(handle.abort_handle());
        }
        serde_json::json!({ "ok": true, "session": id }).to_string()
    }

    /// The answer to Keep?: true keeps the shown change (the old version stays as one step of undo), false puts the old version back. False when no change is waiting.
    async fn keep_change(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, keep: bool) -> bool {
        if person_only(conn, &header).await.is_err() {
            return false;
        }
        let Some(changes) = &self.core.changes else { return false };
        let settled = changes.lock().ok().and_then(|mut m| {
            let section = m.section()?.to_string();
            Some((section, m.answer(keep).is_ok()))
        });
        let Some((section, done)) = settled else { return false };
        if done && !keep {
            put_shell_back(self.core.own_shell.clone(), &section).await;
        }
        if done {
            self.core.audit(None, "user", if keep { "change-kept" } else { "change-reverted" }, serde_json::json!({ "section": section }));
        }
        done
    }

    /// The shell could not load the shown version: the old one is put back at once and `ChangeReverted` follows. False when no change is waiting.
    async fn change_load_failed(&self, #[zbus(signal_emitter)] emitter: SignalEmitter<'_>) -> bool {
        let Some(changes) = &self.core.changes else { return false };
        let section = changes.lock().ok().and_then(|m| m.section().map(String::from));
        let done = changes.lock().map(|mut m| m.load_failed().unwrap_or(false)).unwrap_or(false);
        if done {
            let section = section.unwrap_or_default();
            self.core.audit(None, "daemon", "change-reverted", serde_json::json!({ "section": section, "why": "load-failed" }));
            let _ = Self::change_reverted(&emitter, &section, "The new version could not load, so the old one is back.").await;
        }
        done
    }

    /// Goes back one step to the version before the last kept change of a section. False when there is none.
    async fn undo_change(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, section: &str) -> bool {
        if person_only(conn, &header).await.is_err() {
            return false;
        }
        let Some(changes) = &self.core.changes else { return false };
        let Some(root) = changes.lock().ok().map(|m| m.root().to_path_buf()) else { return false };
        let done = nisse_inbox::change::Change::undo_once(&root, section).unwrap_or(false);
        if done {
            self.core.audit(None, "user", "change-undone", serde_json::json!({ "section": section }));
            put_shell_back(self.core.own_shell.clone(), section).await;
        }
        done
    }

    /// A staged change is live: Keep? Yes or No, answered within `seconds` or it is undone.
    #[zbus(signal)]
    async fn change_ready(emitter: &SignalEmitter<'_>, section: &str, seconds: u32) -> zbus::Result<()>;

    /// A shown change was undone without an answer (the countdown ended, or it could not load): `why` says it in words.
    #[zbus(signal)]
    async fn change_reverted(emitter: &SignalEmitter<'_>, section: &str, why: &str) -> zbus::Result<()>;

    /// Which model reads the watched windows (N-940): `local`, `cloud`, `slow-local`, `ask` (a small computer, the person has not been asked yet) or `off`.
    async fn get_watch_mode(&self) -> String {
        self.core.watch_mode().await.as_str().to_string()
    }

    /// The person's answer to "may a cloud AI read the windows you watch?": true is yes, false is no. Asked once, on a computer too small for a good local model.
    async fn set_cloud_watching(&self, #[zbus(header)] header: zbus::message::Header<'_>, #[zbus(connection)] conn: &zbus::Connection, allow: bool) -> bool {
        if person_only(conn, &header).await.is_err() {
            return false;
        }
        let Some(file) = &self.core.watch_choice else { return false };
        let done = crate::watch::write_choice(file, if allow { crate::watch::CloudChoice::Yes } else { crate::watch::CloudChoice::No }).is_ok();
        if done {
            self.core.audit(None, "user", "cloud-watching", serde_json::json!({ "allow": allow }));
        }
        done
    }

    /// An item was added or changed: clients call `ListItems` again.
    #[zbus(signal)]
    async fn items_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;

    /// The Schedule changed: clients call `ListEntries` again.
    #[zbus(signal)]
    async fn entries_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;

    /// The session list changed (made, renamed or closed): clients call `ListSessions` again.
    #[zbus(signal)]
    async fn sessions_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;

    /// A device was paired or revoked: clients call `ListDevices` again.
    #[zbus(signal)]
    async fn devices_changed(emitter: &SignalEmitter<'_>) -> zbus::Result<()>;

    /// One event of a session (the protocol's `Event` as JSON, with its number): the live form of `EventsSince`.
    #[zbus(signal)]
    async fn session_event(emitter: &SignalEmitter<'_>, session_id: &str, event_json: &str) -> zbus::Result<()>;

    /// The AI started or stopped using the screen; the argument is the same as `GetScreenUse`.
    #[zbus(signal)]
    async fn screen_use_changed(emitter: &SignalEmitter<'_>, in_use: bool) -> zbus::Result<()>;

    /// The kill switch was turned on or off: the argument is the same JSON as `GetKillSwitch`.
    #[zbus(signal)]
    async fn kill_switch_changed(emitter: &SignalEmitter<'_>, status_json: &str) -> zbus::Result<()>;

    /// Usage numbers changed: the argument is the same JSON as `GetUsage`.
    #[zbus(signal)]
    async fn usage_changed(emitter: &SignalEmitter<'_>, usage_json: &str) -> zbus::Result<()>;

    /// The remote access status changed: the argument is the same JSON as `GetRemoteAccess`.
    #[zbus(signal)]
    async fn remote_access_changed(emitter: &SignalEmitter<'_>, status_json: &str) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn approval_changed(emitter: &SignalEmitter<'_>, id: &str, state: &str) -> zbus::Result<()>;

    /// What the AI is doing right now, in a plain phrase ("Reading a file..."): not kept in the event log, only for a panel that is watching (N-901p).
    #[zbus(signal)]
    async fn activity(emitter: &SignalEmitter<'_>, session_id: &str, text: &str) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn message_chunk(emitter: &SignalEmitter<'_>, session_id: &str, text: &str) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn session_done(emitter: &SignalEmitter<'_>, session_id: &str) -> zbus::Result<()>;

    #[zbus(signal)]
    async fn session_error(emitter: &SignalEmitter<'_>, session_id: &str, message: &str) -> zbus::Result<()>;
}
