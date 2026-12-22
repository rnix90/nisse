// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921e: the Grok Build driver. The event streams in tests/fixtures/grok are WRITTEN FROM xAI's DOCUMENTATION (docs.x.ai headless scripting and the
//! grok-build repository's headless-mode chapter, read 2026-12-22), NOT captured from a running CLI: Grok signed out prints only an error, and
//! with a key set it still said "Not signed in" in headless mode. The first real run has to confirm them (docs/providers.md).
use std::fs;
use std::path::PathBuf;

use nisse_config::{Authority, BackendKind};
use nisse_daemon::grok::GrokDriver;
use nisse_daemon::provider::CliDriver;
use nisse_daemon::runner::{RunEvent, RunRequest};

fn parse_all(name: &str) -> (Vec<RunEvent>, Option<String>) {
    let path = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("tests/fixtures/grok").join(name);
    let text = fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
    let driver = GrokDriver::new();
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
        kind: BackendKind::Grok,
        model: model.map(String::from),
        chat_only: false,
    }
}

#[test]
fn a_text_turn_gives_the_session_the_answer_in_chunks_and_the_tokens() {
    let (events, session) = parse_all("text.jsonl");
    assert_eq!(session.as_deref(), Some("0e1f7c52-4f55-4a0e-9c41-0f4c9a0a1b11"));
    let said: String = events.iter().filter_map(|e| if let RunEvent::Text(t) = e { Some(t.as_str()) } else { None }).collect();
    assert_eq!(said, "Hello from Grok.", "the thought is not part of the answer");
    let t = events.iter().find_map(|e| if let RunEvent::Tokens(t) = e { Some(t.clone()) } else { None }).expect("tokens");
    assert_eq!((t.input, t.output, t.cache_read, t.cache_creation), (12, 6, 3, 0));
    assert!(!events.iter().any(|e| matches!(e, RunEvent::Done | RunEvent::Error(_))), "Done comes from the process ending");
}

#[test]
fn a_shell_command_counts_as_a_mutating_tool_once_and_a_read_does_not_hide_it() {
    let (events, _) = parse_all("tool.jsonl");
    let tools: Vec<_> = events.iter().filter_map(|e| if let RunEvent::ToolUse(n) = e { Some(n.as_str()) } else { None }).collect();
    assert_eq!(tools, vec!["Bash", "Read"], "started once each; the update line is not a second call");
    assert!(events.iter().any(|e| matches!(e, RunEvent::Text(t) if t == "Done.")));
}

#[test]
fn an_error_line_gives_one_error() {
    let (events, session) = parse_all("failed.jsonl");
    assert_eq!(session, None);
    let errors: Vec<_> = events.iter().filter_map(|e| if let RunEvent::Error(m) = e { Some(m.as_str()) } else { None }).collect();
    assert_eq!(errors.len(), 1);
    assert!(errors[0].starts_with("Grok Build could not finish: ") && errors[0].contains("invalid API key"), "{}", errors[0]);
}

#[test]
fn lines_it_does_not_know_are_ignored() {
    let d = GrokDriver::new();
    for line in ["", "not json", r#"{"type":"plan","entries":[]}"#, r#"{"type":"max_turns_reached"}"#, r#"{"type":"auto_compact_start"}"#] {
        let p = d.parse_line(line);
        assert!(p.events.is_empty() && p.session.is_none(), "{line}");
    }
}

#[test]
fn the_arguments_stream_json_read_the_message_from_standard_input_and_never_hold_it() {
    let d = GrokDriver::new();
    let args = d.args(&request(Authority::Supervised, None, false), None);
    assert!(args.windows(2).any(|w| w == ["--output-format", "streaming-json"]), "{args:?}");
    assert!(args.windows(2).any(|w| w == ["--prompt-file", "/dev/stdin"]), "{args:?}");
    assert!(!args.iter().any(|a| a.contains("hello there")), "the message is never on the command line");
    assert!(args.contains(&"--no-auto-update".to_string()), "{args:?}");
    assert!(args.contains(&"--always-approve".to_string()), "nothing can answer a prompt: the guard hook decides, and a hook's deny still holds");
    assert!(!args.iter().any(|a| a == "--resume" || a == "-r"));
}

#[test]
fn a_supervised_turn_is_sandboxed_to_the_workspace_and_an_autonomous_one_is_not() {
    let d = GrokDriver::new();
    let sup = d.args(&request(Authority::Supervised, None, false), None);
    assert!(sup.windows(2).any(|w| w == ["--sandbox", "workspace"]), "{sup:?}");
    let auto = d.args(&request(Authority::Autonomous, None, false), None);
    assert!(!auto.contains(&"--sandbox".to_string()), "{auto:?}");
}

#[test]
fn the_model_and_the_resume_id_are_passed_on_only_when_there_are_some() {
    let d = GrokDriver::new();
    let args = d.args(&request(Authority::Supervised, Some("grok-code"), true), Some("sess-9"));
    assert!(args.windows(2).any(|w| w == ["--model", "grok-code"]), "{args:?}");
    assert!(args.windows(2).any(|w| w == ["--resume", "sess-9"]), "{args:?}");
    let none = d.args(&request(Authority::Supervised, None, true), None);
    assert!(!none.contains(&"--resume".to_string()), "a first turn has nothing to resume");
    let empty = d.args(&request(Authority::Supervised, Some(""), false), None);
    assert!(!empty.contains(&"--model".to_string()));
}

#[test]
fn signed_out_is_exit_one_with_a_not_signed_in_or_authentication_message() {
    let d = GrokDriver::new();
    assert!(d.signed_out(Some(1), "Error: Not signed in. Run grok login."));
    assert!(d.signed_out(Some(1), "authentication failed"));
    assert!(!d.signed_out(Some(1), "network unreachable"));
    assert!(!d.signed_out(Some(0), "Not signed in"));
}
