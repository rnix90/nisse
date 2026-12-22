// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921b: the driver interface for the signed-in provider CLIs (Codex, Antigravity, Grok Build), proven with a stand-in CLI.
//! The stand-in speaks a toy line protocol (`{"type":"session","id":..}`, `{"type":"text","text":..}`); the real
//! protocols come with each driver (N-921c to N-921e).
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

use nisse_config::{Authority, BackendKind};
use nisse_daemon::provider::{CliDriver, DriverRunner, Parsed, RoutingRunner};
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use tokio::sync::mpsc;

struct StandIn;

impl CliDriver for StandIn {
    fn name(&self) -> &'static str {
        "Stand-in"
    }
    fn binary(&self) -> &'static str {
        "standin"
    }
    fn args(&self, req: &RunRequest, provider_session: Option<&str>) -> Vec<String> {
        let mut args = vec!["--turn".to_string()];
        if let Some(id) = provider_session {
            args.extend(["--resume".to_string(), id.to_string()]);
        }
        if let Some(model) = &req.model {
            args.extend(["--model".to_string(), model.clone()]);
        }
        args
    }
    fn parse_line(&self, line: &str) -> Parsed {
        let v: serde_json::Value = serde_json::from_str(line).unwrap_or_default();
        match v["type"].as_str() {
            Some("session") => Parsed::session(v["id"].as_str().unwrap_or_default()),
            Some("text") => Parsed::events(vec![RunEvent::Text(v["text"].as_str().unwrap_or_default().to_string())]),
            _ => Parsed::default(),
        }
    }
    fn signed_out(&self, exit_code: Option<i32>, stderr: &str) -> bool {
        exit_code == Some(41) || stderr.contains("Not logged in")
    }
}

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-provider-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// A stand-in for the CLI binary: a shell script with the given body.
fn script(dir: &PathBuf, body: &str) -> PathBuf {
    let path = dir.join("standin");
    fs::write(&path, format!("#!/bin/sh\n{body}\n")).unwrap();
    fs::set_permissions(&path, fs::Permissions::from_mode(0o755)).unwrap();
    path
}

fn request(kind: BackendKind, resume: bool) -> RunRequest {
    RunRequest {
        session_id: "sess-1".into(),
        prompt: "hello there".into(),
        env: vec![],
        resume,
        authority: Authority::Autonomous,
        approvals: None,
        kind,
        model: None,
        chat_only: false,
    }
}

async fn collect(runner: &dyn AgentRunner, req: RunRequest) -> Vec<RunEvent> {
    // a script just written can still be open in another test's forked child: retry "Text file busy"
    let mut events = collect_once(runner, req.clone()).await;
    for _ in 0..5 {
        if !matches!(events.first(), Some(RunEvent::Error(m)) if m.contains("Text file busy")) {
            break;
        }
        tokio::time::sleep(Duration::from_millis(50)).await;
        events = collect_once(runner, req.clone()).await;
    }
    events
}

async fn collect_once(runner: &dyn AgentRunner, req: RunRequest) -> Vec<RunEvent> {
    let (tx, mut rx) = mpsc::channel(64);
    tokio::time::timeout(Duration::from_secs(10), runner.run(req, tx))
        .await
        .expect("the run finishes");
    let mut events = Vec::new();
    while let Ok(event) = rx.try_recv() {
        events.push(event);
    }
    events
}

fn driver(path: &PathBuf) -> DriverRunner {
    DriverRunner::new(Arc::new(StandIn)).with_binary(path)
}

const HELLO: &str = r#"cat >/dev/null
echo '{"type":"session","id":"prov-77"}'
echo '{"type":"text","text":"hi "}'
echo '{"type":"text","text":"there"}'"#;

#[tokio::test]
async fn a_turn_streams_text_and_ends_with_done() {
    let dir = scratch("hello");
    let runner = driver(&script(&dir, HELLO));
    let events = collect(&runner, request(BackendKind::Codex, false)).await;
    assert_eq!(
        events,
        vec![
            RunEvent::Started,
            RunEvent::Text("hi ".into()),
            RunEvent::Text("there".into()),
            RunEvent::Done
        ]
    );
}

#[tokio::test]
async fn the_message_goes_on_stdin_and_never_on_the_command_line() {
    let dir = scratch("stdin");
    let seen = dir.join("seen");
    let argv = dir.join("argv");
    let body = format!(
        "echo \"$@\" > {argv}\ncat > {seen}\necho '{{\"type\":\"text\",\"text\":\"ok\"}}'",
        argv = argv.display(),
        seen = seen.display()
    );
    let runner = driver(&script(&dir, &body));
    collect(&runner, request(BackendKind::Codex, false)).await;
    assert_eq!(fs::read_to_string(&seen).unwrap(), "hello there");
    assert!(!fs::read_to_string(&argv).unwrap().contains("hello"), "the prompt is on the command line");
}

#[tokio::test]
async fn the_models_name_reaches_the_cli() {
    let dir = scratch("model");
    let argv = dir.join("argv");
    let body = format!("echo \"$@\" > {}\ncat >/dev/null", argv.display());
    let runner = driver(&script(&dir, &body));
    let mut req = request(BackendKind::Antigravity, false);
    req.model = Some("a-model".into());
    collect(&runner, req).await;
    assert_eq!(fs::read_to_string(&argv).unwrap().trim(), "--turn --model a-model");
}

#[tokio::test]
async fn a_later_turn_resumes_with_the_providers_own_session_id() {
    let dir = scratch("resume");
    let argv = dir.join("argv");
    let body = format!("echo \"$@\" >> {}\ncat >/dev/null\necho '{{\"type\":\"session\",\"id\":\"prov-77\"}}'", argv.display());
    let runner = driver(&script(&dir, &body));
    collect(&runner, request(BackendKind::Codex, false)).await;
    collect(&runner, request(BackendKind::Codex, true)).await;
    let lines: Vec<String> = fs::read_to_string(&argv).unwrap().lines().map(String::from).collect();
    assert_eq!(lines, ["--turn", "--turn --resume prov-77"]);
}

#[tokio::test]
async fn the_session_id_survives_a_daemon_restart() {
    let dir = scratch("persist");
    let argv = dir.join("argv");
    let state = dir.join("provider-sessions.json");
    let body = format!("echo \"$@\" >> {}\ncat >/dev/null\necho '{{\"type\":\"session\",\"id\":\"prov-77\"}}'", argv.display());
    let path = script(&dir, &body);
    let first = driver(&path).with_state_file(&state);
    collect(&first, request(BackendKind::Codex, false)).await;
    let after_restart = driver(&path).with_state_file(&state);
    collect(&after_restart, request(BackendKind::Codex, true)).await;
    let lines: Vec<String> = fs::read_to_string(&argv).unwrap().lines().map(String::from).collect();
    assert_eq!(lines[1], "--turn --resume prov-77");
    assert!(!fs::read_to_string(&state).unwrap().contains("hello"), "the state holds ids only");
}

#[tokio::test]
async fn a_cli_that_is_not_signed_in_says_so_plainly() {
    let dir = scratch("signedout");
    let runner = driver(&script(&dir, "cat >/dev/null\necho 'Not logged in. Run login.' >&2\nexit 1"));
    let events = collect(&runner, request(BackendKind::Codex, false)).await;
    let [RunEvent::Error(message), RunEvent::Done] = &events[..] else { panic!("{events:?}") };
    assert!(message.contains("Stand-in is not signed in"), "{message}");
    assert!(message.contains("Settings"), "{message}");
}

#[tokio::test]
async fn any_other_failure_names_the_status_and_the_cli_s_own_words() {
    let dir = scratch("failed");
    let runner = driver(&script(&dir, "cat >/dev/null\necho 'quota exhausted' >&2\nexit 3"));
    let events = collect(&runner, request(BackendKind::Antigravity, false)).await;
    let [RunEvent::Error(message), RunEvent::Done] = &events[..] else { panic!("{events:?}") };
    assert!(message.contains("exited with status 3"), "{message}");
    assert!(message.contains("quota exhausted"), "{message}");
}

#[tokio::test]
async fn a_missing_cli_says_it_is_not_installed() {
    let dir = scratch("missing");
    let runner = DriverRunner::new(Arc::new(StandIn)).with_binary(dir.join("nothing-here"));
    let events = collect(&runner, request(BackendKind::Grok, false)).await;
    let [RunEvent::Error(message), RunEvent::Done] = &events[..] else { panic!("{events:?}") };
    assert!(message.contains("Stand-in is not installed"), "{message}");
}

#[tokio::test]
async fn a_cli_with_no_sign_of_life_is_stopped() {
    let dir = scratch("hung");
    let runner = driver(&script(&dir, "cat >/dev/null\nsleep 30")).with_hung_after(Duration::from_millis(400));
    let events = collect(&runner, request(BackendKind::Codex, false)).await;
    let [RunEvent::Error(message), RunEvent::Done] = &events[..] else { panic!("{events:?}") };
    assert!(message.contains("did not respond"), "{message}");
}

#[tokio::test]
async fn dropping_the_run_stops_the_cli_and_what_it_started() {
    let dir = scratch("cancel");
    let pidfile = dir.join("pid");
    let body = format!("echo $$ > {}\ncat >/dev/null\nsleep 30", pidfile.display());
    let runner = driver(&script(&dir, &body));
    let (tx, _rx) = mpsc::channel(8);
    let run = runner.run(request(BackendKind::Codex, false), tx);
    let _ = tokio::time::timeout(Duration::from_millis(800), run).await; // dropped: that is Cancel
    let pid: i32 = fs::read_to_string(&pidfile).unwrap().trim().parse().unwrap();
    tokio::time::sleep(Duration::from_millis(2600)).await; // SIGTERM now, SIGKILL after the grace
    assert!(!std::path::Path::new(&format!("/proc/{pid}")).exists(), "the CLI is still running");
}

// ---- the routing runner: one runner per kind of backend ----

struct Recorder(&'static str);

#[async_trait::async_trait]
impl AgentRunner for Recorder {
    async fn run(&self, _req: RunRequest, tx: mpsc::Sender<RunEvent>) {
        let _ = tx.send(RunEvent::Text(self.0.to_string())).await;
        let _ = tx.send(RunEvent::Done).await;
    }
    async fn usage_report(&self) -> Option<String> {
        Some(format!("usage from {}", self.0))
    }
}

fn router() -> RoutingRunner {
    RoutingRunner::new(Arc::new(Recorder("claude"))).with_driver(BackendKind::Codex, Arc::new(Recorder("codex")))
}

#[tokio::test]
async fn max_and_ollama_go_to_claude_code() {
    for kind in [BackendKind::Max, BackendKind::Ollama] {
        let events = collect(&router(), request(kind, false)).await;
        assert_eq!(events, vec![RunEvent::Text("claude".into()), RunEvent::Done]);
    }
}

#[tokio::test]
async fn a_provider_kind_goes_to_its_own_driver() {
    let events = collect(&router(), request(BackendKind::Codex, false)).await;
    assert_eq!(events, vec![RunEvent::Text("codex".into()), RunEvent::Done]);
}

#[tokio::test]
async fn a_provider_without_a_driver_says_so_instead_of_using_claude() {
    let events = collect(&router(), request(BackendKind::Grok, false)).await;
    let [RunEvent::Error(message), RunEvent::Done] = &events[..] else { panic!("{events:?}") };
    assert!(message.contains("grok"), "{message}");
    assert!(message.contains("not set up"), "{message}");
}

#[tokio::test]
async fn the_usage_report_is_claude_codes() {
    assert_eq!(router().usage_report().await.as_deref(), Some("usage from claude"));
}
