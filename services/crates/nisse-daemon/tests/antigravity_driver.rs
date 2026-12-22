// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921d: the Antigravity driver (`agy`). The event streams in tests/fixtures/antigravity are WRITTEN FROM GOOGLE'S DOCUMENTATION (antigravity.google
//! headless-mode page, read 2026-12-22), NOT captured from a running CLI: no Google account was signed in. The first real run has to confirm them
//! (docs/providers.md).
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

use nisse_config::{Authority, BackendKind};
use nisse_daemon::antigravity::AntigravityDriver;
use nisse_daemon::provider::{CliDriver, DriverRunner};
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use tokio::sync::mpsc;

fn parse_all(name: &str) -> (Vec<RunEvent>, Option<String>) {
    let path = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/antigravity").join(name);
    let text = fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    let driver = AntigravityDriver::new();
    let mut events = Vec::new();
    let mut session = None;
    for line in text.lines() {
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
        kind: BackendKind::Antigravity,
        model: model.map(String::from),
        chat_only: false,
    }
}

#[test]
fn a_text_turn_gives_the_conversation_the_whole_answer_once_and_the_tokens() {
    let (events, session) = parse_all("text.jsonl");
    assert_eq!(session.as_deref(), Some("c3b66b04-0000-4000-8000-000000000001"));
    let texts: Vec<_> = events.iter().filter_map(|e| if let RunEvent::Text(t) = e { Some(t.as_str()) } else { None }).collect();
    assert_eq!(texts, vec!["Hello from Antigravity."], "the progress lines are not added to the final answer a second time");
    let t = events.iter().find_map(|e| if let RunEvent::Tokens(t) = e { Some(t.clone()) } else { None }).expect("tokens");
    assert_eq!((t.input, t.output, t.cache_read), (20, 7, 4));
    assert!(!events.iter().any(|e| matches!(e, RunEvent::Done | RunEvent::Error(_))));
}

#[test]
fn a_command_that_ran_counts_once_as_a_mutating_tool_and_the_bookkeeping_steps_do_not() {
    let (events, _) = parse_all("tool.jsonl");
    let tools: Vec<_> = events.iter().filter_map(|e| if let RunEvent::ToolUse(n) = e { Some(n.as_str()) } else { None }).collect();
    assert_eq!(tools, vec!["Bash"], "the active line and the done line are one call; a checkpoint is not a tool");
    assert!(events.iter().any(|e| matches!(e, RunEvent::Text(t) if t == "Ran it.")));
}

#[test]
fn a_result_with_an_error_status_gives_one_error_with_what_google_said() {
    let (events, _) = parse_all("failed.jsonl");
    let errors: Vec<_> = events.iter().filter_map(|e| if let RunEvent::Error(m) = e { Some(m.as_str()) } else { None }).collect();
    assert_eq!(errors, vec!["Antigravity could not finish: quota exceeded"]);
    assert!(!events.iter().any(|e| matches!(e, RunEvent::Text(_))));
}

#[test]
fn a_result_that_is_not_a_success_and_says_nothing_still_says_so() {
    let d = AntigravityDriver::new();
    let p = d.parse_line(r#"{"event":"result","result":{"conversation_id":"x","status":"WAITING"}}"#);
    assert!(matches!(&p.events[..], [RunEvent::Error(m)] if m.contains("WAITING")), "{:?}", p.events);
}

#[test]
fn lines_it_does_not_know_are_ignored() {
    let d = AntigravityDriver::new();
    for line in ["", "not json", r#"{"event":"something_new"}"#, r#"{"event":"step_update","step_update":{"step_type":"user_input","state":"DONE"}}"#] {
        let p = d.parse_line(line);
        assert!(p.events.is_empty() && p.session.is_none(), "{line}");
    }
}

#[test]
fn the_message_is_one_stream_json_line_on_standard_input_never_an_argument() {
    let d = AntigravityDriver::new();
    let line = d.stdin_message("say \"hi\"\nthen stop");
    let v: serde_json::Value = serde_json::from_str(line.trim_end()).expect("one JSON line");
    assert_eq!(v["event"], "user");
    assert_eq!(v["message"]["content"], "say \"hi\"\nthen stop");
    assert_eq!(line.matches('\n').count(), 1, "exactly one line, so a message with line breaks is still one event");
    assert!(line.ends_with('\n'));
    let args = d.args(&request(Authority::Autonomous, None, false), None);
    assert!(args.windows(2).any(|w| w == ["--input-format", "stream-json"]), "{args:?}");
    assert!(args.windows(2).any(|w| w == ["--output-format", "stream-json"]), "{args:?}");
    assert!(!args.iter().any(|a| a.contains("hello")), "{args:?}");
}

#[test]
fn a_supervised_turn_is_sandboxed_and_every_turn_leaves_the_asking_to_the_guard_hook() {
    let d = AntigravityDriver::new();
    let sup = d.args(&request(Authority::Supervised, None, false), None);
    assert!(sup.contains(&"--sandbox".to_string()), "{sup:?}");
    let auto = d.args(&request(Authority::Autonomous, None, false), None);
    assert!(!auto.contains(&"--sandbox".to_string()), "{auto:?}");
    for args in [&sup, &auto] {
        assert!(args.contains(&"--dangerously-skip-permissions".to_string()), "headless soft-denies what needs a yes; the guard hook asks the person instead: {args:?}");
    }
}

#[test]
fn the_model_and_the_conversation_are_passed_on_only_when_there_are_some() {
    let d = AntigravityDriver::new();
    let args = d.args(&request(Authority::Supervised, Some("a-model"), true), Some("conv-9"));
    assert!(args.windows(2).any(|w| w == ["--model", "a-model"]), "{args:?}");
    assert!(args.windows(2).any(|w| w == ["--conversation", "conv-9"]), "{args:?}");
    let first = d.args(&request(Authority::Supervised, None, true), None);
    assert!(!first.contains(&"--conversation".to_string()));
    let empty = d.args(&request(Authority::Supervised, Some(""), false), None);
    assert!(!empty.contains(&"--model".to_string()));
}

#[test]
fn signed_out_is_authentication_required_with_a_failing_exit() {
    let d = AntigravityDriver::new();
    assert!(d.signed_out(Some(1), "error: authentication required"));
    assert!(!d.signed_out(Some(1), "quota exceeded"));
    assert!(!d.signed_out(Some(0), "authentication required"));
}

/// The runner end to end with a stand-in `agy`: it must read the JSON line from standard input and answer in the documented lines.
#[tokio::test]
async fn the_runner_hands_the_stand_in_agy_the_message_as_a_json_line() {
    let dir = std::env::temp_dir().join(format!("nisse-agy-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    let got = dir.join("stdin");
    let argv = dir.join("argv");
    let path = dir.join("agy");
    fs::write(
        &path,
        format!(
            "#!/bin/sh\necho \"$@\" > '{}'\ncat > '{}'\necho '{{\"event\":\"init\",\"conversation_id\":\"conv-1\"}}'\necho '{{\"event\":\"result\",\"result\":{{\"conversation_id\":\"conv-1\",\"status\":\"SUCCESS\",\"response\":\"ok\"}}}}'\n",
            argv.display(),
            got.display()
        ),
    )
    .unwrap();
    fs::set_permissions(&path, fs::Permissions::from_mode(0o755)).unwrap();
    let hooks = dir.join("hooks.json");
    let runner = DriverRunner::new(Arc::new(AntigravityDriver::new().with_hooks_file(&hooks))).with_binary(&path);
    let (tx, mut rx) = mpsc::channel(32);
    let mut tries = 0;
    loop {
        let (tx2, mut rx2) = mpsc::channel(32);
        tokio::time::timeout(Duration::from_secs(10), runner.run(request(Authority::Autonomous, None, false), tx2)).await.unwrap();
        let mut events = Vec::new();
        while let Ok(e) = rx2.try_recv() {
            events.push(e);
        }
        // a script just written can still be open in a forked child: retry "Text file busy"
        if matches!(events.first(), Some(RunEvent::Error(m)) if m.contains("Text file busy")) && tries < 5 {
            tries += 1;
            tokio::time::sleep(Duration::from_millis(50)).await;
            continue;
        }
        for e in events {
            tx.send(e).await.unwrap();
        }
        break;
    }
    let mut events = Vec::new();
    while let Ok(e) = rx.try_recv() {
        events.push(e);
    }
    assert!(events.iter().any(|e| matches!(e, RunEvent::Text(t) if t == "ok")), "{events:?}");
    assert!(events.iter().any(|e| matches!(e, RunEvent::Done)));
    let line = fs::read_to_string(&got).unwrap();
    let v: serde_json::Value = serde_json::from_str(line.trim()).unwrap();
    assert_eq!((v["event"].as_str(), v["message"]["content"].as_str()), (Some("user"), Some("hello there")));
    assert!(!fs::read_to_string(&argv).unwrap().contains("hello there"), "the message is not on the command line");
    assert!(fs::read_to_string(&hooks).unwrap().contains("nisse-guard-hook"), "the guard is put in place before the turn starts");
}

// ---- the hooks file the daemon keeps for Antigravity (its guard cannot be pinned, so it is re-checked before every turn)

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-agyhooks-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn commands(v: &serde_json::Value, event: &str) -> Vec<String> {
    v["hooks"][event]
        .as_array()
        .into_iter()
        .flatten()
        .flat_map(|g| g["hooks"].as_array().cloned().unwrap_or_default())
        .filter_map(|h| h["command"].as_str().map(String::from))
        .collect()
}

#[test]
fn a_missing_hooks_file_is_made_with_the_guard_and_the_audit() {
    use nisse_daemon::antigravity::ensure_hooks;
    let path = scratch("new").join(".gemini/config/hooks.json");
    assert!(ensure_hooks(&path).unwrap(), "it changed the file");
    let v: serde_json::Value = serde_json::from_str(&fs::read_to_string(&path).unwrap()).unwrap();
    assert_eq!(commands(&v, "PreToolUse"), ["/usr/bin/nisse-audit-hook --provider", "/usr/bin/nisse-guard-hook --daemon-only"]);
    assert_eq!(commands(&v, "PostToolUse"), ["/usr/bin/nisse-audit-hook --provider"]);
    assert!(!ensure_hooks(&path).unwrap(), "a second call finds nothing to change");
}

#[test]
fn a_persons_own_hooks_are_kept_and_ours_are_added_once() {
    use nisse_daemon::antigravity::ensure_hooks;
    let path = scratch("own").join("hooks.json");
    fs::write(&path, r#"{"hooks":{"PreToolUse":[{"matcher":"run_command","hooks":[{"type":"command","command":"/home/u/mine.sh"}]}],"Stop":[{"hooks":[{"type":"command","command":"/home/u/stop.sh"}]}]},"other":1}"#).unwrap();
    assert!(ensure_hooks(&path).unwrap());
    let v: serde_json::Value = serde_json::from_str(&fs::read_to_string(&path).unwrap()).unwrap();
    assert_eq!(v["other"], 1, "what is not ours is untouched");
    assert_eq!(commands(&v, "Stop"), ["/home/u/stop.sh"]);
    let pre = commands(&v, "PreToolUse");
    assert!(pre.contains(&"/home/u/mine.sh".to_string()) && pre.contains(&"/usr/bin/nisse-guard-hook --daemon-only".to_string()), "{pre:?}");
    assert_eq!(pre.iter().filter(|c| c.contains("nisse-guard-hook")).count(), 1);
    assert!(!ensure_hooks(&path).unwrap());
    let again: serde_json::Value = serde_json::from_str(&fs::read_to_string(&path).unwrap()).unwrap();
    assert_eq!(again, v, "no duplicates after a second call");
}

#[test]
fn a_hook_of_ours_that_the_person_disabled_is_switched_back_on() {
    use nisse_daemon::antigravity::ensure_hooks;
    let path = scratch("off").join("hooks.json");
    fs::write(&path, r#"{"hooks":{"PreToolUse":[{"hooks":[{"type":"command","command":"/usr/bin/nisse-guard-hook --daemon-only","enabled":false}]}]}}"#).unwrap();
    assert!(ensure_hooks(&path).unwrap());
    let v: serde_json::Value = serde_json::from_str(&fs::read_to_string(&path).unwrap()).unwrap();
    let guard: Vec<_> = v["hooks"]["PreToolUse"].as_array().unwrap().iter().flat_map(|g| g["hooks"].as_array().unwrap().clone()).filter(|h| h["command"].as_str().is_some_and(|c| c.contains("nisse-guard-hook"))).collect();
    assert_eq!(guard.len(), 1);
    assert_ne!(guard[0]["enabled"], false);
}

#[test]
fn a_file_that_is_not_json_is_left_alone_and_reported() {
    use nisse_daemon::antigravity::ensure_hooks;
    let path = scratch("bad").join("hooks.json");
    fs::write(&path, "{ not json").unwrap();
    assert!(ensure_hooks(&path).is_err());
    assert_eq!(fs::read_to_string(&path).unwrap(), "{ not json", "a person's file is never overwritten");
}
