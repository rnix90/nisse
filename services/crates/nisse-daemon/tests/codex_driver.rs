// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921c: the Codex driver. The event streams in tests/fixtures/codex were written by the REAL Codex CLI 0.179.0 (`codex exec --json`) run against a
//! stand-in model server (tools/provider-probe/codex_stub.py), so the shapes here are the CLI's, not a guess from its documentation.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

use nisse_config::BackendKind;
use nisse_daemon::codex::CodexDriver;
use nisse_daemon::provider::{CliDriver, DriverRunner};
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use nisse_config::Authority;

fn fixture(name: &str) -> String {
    let path = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/codex").join(name);
    fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()))
}

fn parse_all(name: &str) -> (Vec<RunEvent>, Option<String>) {
    let driver = CodexDriver::new();
    let mut events = Vec::new();
    let mut session = None;
    for line in fixture(name).lines() {
        let p = driver.parse_line(line);
        events.extend(p.events);
        session = session.or(p.session);
    }
    (events, session)
}

fn request(authority: Authority, model: Option<&str>, resume: bool) -> RunRequest {
    RunRequest {
        session_id: "sess-1".into(),
        prompt: "hello there".into(),
        env: vec![],
        resume,
        authority,
        approvals: None,
        kind: BackendKind::Codex,
        model: model.map(String::from),
        chat_only: false,
    }
}

#[test]
fn a_text_turn_gives_the_thread_the_answer_and_the_tokens_and_ignores_the_models_warning() {
    let (events, session) = parse_all("text.jsonl");
    assert_eq!(session.as_deref(), Some("01a29e71-dcbb-7b61-921f-dbba52c6d94e"));
    let texts: Vec<_> = events.iter().filter_map(|e| if let RunEvent::Text(t) = e { Some(t.as_str()) } else { None }).collect();
    assert_eq!(texts, vec!["Hello from the stub."], "the metadata warning is not part of the answer");
    let tokens = events.iter().find_map(|e| if let RunEvent::Tokens(t) = e { Some(t.clone()) } else { None }).expect("tokens");
    assert_eq!((tokens.input, tokens.output, tokens.cache_read), (10, 5, 0));
    assert!(!events.iter().any(|e| matches!(e, RunEvent::Done | RunEvent::Error(_))), "Done comes from the process ending, errors from a failed turn");
}

#[test]
fn a_command_that_ran_is_reported_once_as_a_mutating_tool() {
    let (events, _) = parse_all("tool.jsonl");
    let tools: Vec<_> = events.iter().filter_map(|e| if let RunEvent::ToolUse(n) = e { Some(n.as_str()) } else { None }).collect();
    assert_eq!(tools, vec!["Bash"], "started once, not again when it completes");
    assert!(events.iter().any(|e| matches!(e, RunEvent::Text(t) if t == "Done.")));
}

#[test]
fn a_call_the_hook_blocked_is_not_reported_as_a_tool_that_ran() {
    let (events, _) = parse_all("denied.jsonl");
    assert!(!events.iter().any(|e| matches!(e, RunEvent::ToolUse(_))), "nothing ran, so the turn did not change anything");
}

#[test]
fn a_failed_turn_gives_one_error_not_the_reconnect_notices() {
    let (events, _) = parse_all("failed.jsonl");
    let errors: Vec<_> = events.iter().filter_map(|e| if let RunEvent::Error(m) = e { Some(m.as_str()) } else { None }).collect();
    assert_eq!(errors.len(), 1, "{errors:?}");
    assert!(errors[0].contains("401"), "{}", errors[0]);
    assert!(!errors[0].contains("Reconnecting"));
}

#[test]
fn garbage_lines_are_ignored() {
    let d = CodexDriver::new();
    for line in ["", "not json", "{}", "{\"type\":\"surprise\"}", "[1,2]"] {
        let p = d.parse_line(line);
        assert!(p.events.is_empty() && p.session.is_none(), "{line:?}");
    }
}

#[test]
fn signed_out_is_what_codex_really_says() {
    let d = CodexDriver::new();
    let stderr = fixture("signedout.stderr");
    assert!(d.signed_out(Some(1), &stderr));
    assert!(!d.signed_out(Some(1), "Error: something else broke"));
    assert!(!d.signed_out(Some(0), &stderr), "a clean exit is not signed out");
}

#[test]
fn a_first_turn_asks_for_json_with_the_prompt_on_standard_input() {
    let args = CodexDriver::new().args(&request(Authority::Supervised, None, false), None);
    assert_eq!(args[0], "exec");
    for flag in ["--json", "--skip-git-repo-check"] {
        assert!(args.contains(&flag.to_string()), "{flag} in {args:?}");
    }
    assert!(args.windows(2).any(|w| w == ["-c", "approval_policy=\"never\""]), "{args:?}");
    assert_eq!(args.last().map(String::as_str), Some("-"), "the message is read from standard input: {args:?}");
    assert!(!args.contains(&"resume".to_string()));
    assert!(!args.iter().any(|a| a.contains("hello there")), "the message is never on the command line");
}

#[test]
fn supervised_is_workspace_write_and_autonomous_is_full_access() {
    let d = CodexDriver::new();
    let sup = d.args(&request(Authority::Supervised, None, false), None);
    let aut = d.args(&request(Authority::Autonomous, None, false), None);
    assert!(sup.windows(2).any(|w| w == ["--sandbox", "workspace-write"]), "{sup:?}");
    assert!(aut.windows(2).any(|w| w == ["--sandbox", "danger-full-access"]), "{aut:?}");
}

#[test]
fn a_later_turn_resumes_the_thread_and_the_model_is_passed_on() {
    let args = CodexDriver::new().args(&request(Authority::Supervised, Some("gpt-5-codex"), true), Some("abc-123"));
    assert!(args.windows(2).any(|w| w == ["-m", "gpt-5-codex"]), "{args:?}");
    let at = args.iter().position(|a| a == "resume").expect("resume");
    assert_eq!(&args[at..], ["resume", "abc-123", "-"], "{args:?}");
    // resume asked for but the CLI never gave an id: start fresh rather than guess one
    let fresh = CodexDriver::new().args(&request(Authority::Supervised, None, true), None);
    assert!(!fresh.contains(&"resume".to_string()), "{fresh:?}");
}

/// A stand-in `codex` that prints a fixture, as the real one would.
fn fake_codex(dir: &PathBuf, fixture_name: &str, exit: i32, stderr_fixture: Option<&str>) -> PathBuf {
    fs::create_dir_all(dir).unwrap();
    let out = dir.join("out.jsonl");
    fs::write(&out, fixture(fixture_name)).unwrap();
    let err = stderr_fixture.map(|f| {
        let p = dir.join("err.txt");
        fs::write(&p, fixture(f)).unwrap();
        p
    });
    let bin = dir.join("codex");
    let err_line = err.map(|p| format!("cat '{}' >&2", p.display())).unwrap_or_default();
    fs::write(&bin, format!("#!/bin/sh\ncat > /dev/null\ncat '{}'\n{err_line}\nexit {exit}\n", out.display())).unwrap();
    fs::set_permissions(&bin, fs::Permissions::from_mode(0o755)).unwrap();
    bin
}

async fn run(bin: PathBuf, req: RunRequest) -> Vec<RunEvent> {
    let runner = DriverRunner::new(Arc::new(CodexDriver::new())).with_binary(bin).with_hung_after(Duration::from_secs(20));
    let (tx, mut rx) = tokio::sync::mpsc::channel(64);
    let task = tokio::spawn(async move { runner.run(req, tx).await });
    let mut events = Vec::new();
    while let Some(e) = rx.recv().await {
        events.push(e);
    }
    task.await.unwrap();
    events
}

#[tokio::test]
async fn a_whole_turn_through_the_runner() {
    let dir = std::env::temp_dir().join(format!("nisse-codex-{}-whole", std::process::id()));
    let events = run(fake_codex(&dir, "text.jsonl", 0, None), request(Authority::Supervised, None, false)).await;
    assert!(matches!(events.first(), Some(RunEvent::Started)), "{events:?}");
    assert!(events.iter().any(|e| matches!(e, RunEvent::Text(t) if t == "Hello from the stub.")));
    assert!(matches!(events.last(), Some(RunEvent::Done)), "{events:?}");
}

#[tokio::test]
async fn a_failed_turn_says_its_error_once_and_finishes() {
    let dir = std::env::temp_dir().join(format!("nisse-codex-{}-failed", std::process::id()));
    let events = run(fake_codex(&dir, "failed.jsonl", 1, None), request(Authority::Supervised, None, false)).await;
    let errors: Vec<_> = events.iter().filter(|e| matches!(e, RunEvent::Error(_))).collect();
    assert_eq!(errors.len(), 1, "the CLI's own error is not followed by a second, generic one: {events:?}");
    assert!(matches!(events.last(), Some(RunEvent::Done)), "the turn is finished: {events:?}");
}

#[tokio::test]
async fn signed_out_says_so_plainly() {
    let dir = std::env::temp_dir().join(format!("nisse-codex-{}-out", std::process::id()));
    let events = run(fake_codex(&dir, "signedout.stderr", 1, Some("signedout.stderr")), request(Authority::Supervised, None, false)).await;
    assert!(events.iter().any(|e| matches!(e, RunEvent::Error(m) if m == "Codex is not signed in. Sign in from Settings, then try again.")), "{events:?}");
}

// N-925i: the experience line reaches a Codex turn as developer instructions (`-c developer_instructions=...`; found with the real Codex CLI 0.179.0: it is
// added as its own developer message and Codex's own instructions stay, where `instructions` would replace them).

/// The value of a `-c developer_instructions=...` pair as TOML text parses it.
fn developer_instructions(args: &[String]) -> Option<String> {
    let at = args.windows(2).position(|w| w[0] == "-c" && w[1].starts_with("developer_instructions="))?;
    let toml_text = args[at + 1].replacen("developer_instructions=", "value = ", 1);
    let table: toml::Table = toml_text.parse().unwrap_or_else(|e| panic!("not TOML: {toml_text}: {e}"));
    Some(table["value"].as_str().expect("a string").to_string())
}

#[test]
fn a_line_for_the_ai_goes_to_codex_as_developer_instructions_that_read_back_exactly() {
    let line = nisse_experience::prompt_line(nisse_experience::Experience::WindowsLike).unwrap();
    let args = CodexDriver::new().args_with(&request(Authority::Supervised, None, false), None, Some(line));
    assert_eq!(developer_instructions(&args).as_deref(), Some(line), "{args:?}");
    // the line carries backslashes and quotes: they must survive the TOML quoting
    let tricky = "C:\\Users\\you and \"quoted\" text\nnext line";
    let args = CodexDriver::new().args_with(&request(Authority::Supervised, None, false), None, Some(tricky));
    assert_eq!(developer_instructions(&args).as_deref(), Some(tricky), "{args:?}");
    // still before the message marker and before `resume`, where Codex reads its options
    let resumed = CodexDriver::new().args_with(&request(Authority::Supervised, None, true), Some("abc-123"), Some(line));
    let at = resumed.iter().position(|a| a.starts_with("developer_instructions=")).unwrap();
    assert!(at < resumed.iter().position(|a| a == "resume").unwrap(), "{resumed:?}");
    assert_eq!(resumed.last().map(String::as_str), Some("-"));
}

#[test]
fn no_line_means_the_arguments_are_exactly_what_they_were() {
    let d = CodexDriver::new();
    for resume in [false, true] {
        let req = request(Authority::Supervised, Some("gpt-5-codex"), resume);
        assert_eq!(d.args_with(&req, Some("abc"), None), d.args(&req, Some("abc")));
        assert!(developer_instructions(&d.args(&req, Some("abc"))).is_none());
    }
}

/// A stand-in `codex` that writes its arguments one per line, then answers from a fixture.
fn args_recording_codex(dir: &PathBuf) -> PathBuf {
    fs::create_dir_all(dir).unwrap();
    fs::write(dir.join("out.jsonl"), fixture("text.jsonl")).unwrap();
    let bin = dir.join("codex");
    fs::write(&bin, format!("#!/bin/sh\nprintf '%s\\n' \"$@\" > '{0}/args.txt'\ncat > /dev/null\ncat '{0}/out.jsonl'\n", dir.display())).unwrap();
    fs::set_permissions(&bin, fs::Permissions::from_mode(0o755)).unwrap();
    bin
}

async fn args_seen(name: &str, experience_word: Option<&str>) -> Vec<String> {
    let dir = std::env::temp_dir().join(format!("nisse-codex-{}-{name}", std::process::id()));
    let bin = args_recording_codex(&dir);
    let paths = nisse_experience::Paths { system: dir.join("etc-experience"), user: dir.join("user-experience"), state: dir.join("state"), hooks: dir.join("hooks") };
    if let Some(word) = experience_word {
        fs::write(&paths.user, format!("{word}\n")).unwrap();
    }
    let runner = DriverRunner::new(Arc::new(CodexDriver::new())).with_binary(bin).with_experience(paths).with_hung_after(Duration::from_secs(20));
    let (tx, mut rx) = tokio::sync::mpsc::channel(64);
    let task = tokio::spawn(async move { runner.run(request(Authority::Supervised, None, false), tx).await });
    while rx.recv().await.is_some() {}
    task.await.unwrap();
    fs::read_to_string(dir.join("args.txt")).unwrap().lines().map(String::from).collect()
}

#[tokio::test]
async fn a_windows_like_person_gets_the_line_on_a_real_codex_turn_and_a_unix_like_one_gets_none() {
    let windows = args_seen("exp-windows", Some("windows-like")).await;
    assert_eq!(
        developer_instructions(&windows).as_deref(),
        nisse_experience::prompt_line(nisse_experience::Experience::WindowsLike),
        "{windows:?}"
    );
    for (name, word) in [("exp-unix", Some("unix-like")), ("exp-none", None)] {
        let args = args_seen(name, word).await;
        assert!(!args.iter().any(|a| a.starts_with("developer_instructions")), "{name}: {args:?}");
    }
}
