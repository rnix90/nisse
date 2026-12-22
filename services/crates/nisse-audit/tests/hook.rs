// SPDX-License-Identifier: GPL-2.0-or-later
//! The `nisse-audit-hook` binary as Claude Code runs it: payload on stdin, never a decision, always exit 0.
//! Without arguments it is the daemon's own hook (`--settings`); with `--managed` it is the machine-wide hook from
//! the managed settings file (N-226) and records terminal sessions only.

use std::io::Write;
use std::path::PathBuf;
use std::process::{Command, Output, Stdio};

const PAYLOAD: &str =
    r#"{"session_id":"s-1","hook_event_name":"PreToolUse","tool_name":"Bash","tool_input":{"command":"ls"}}"#;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-hook-{}-{name}", std::process::id()));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(&dir).unwrap();
    dir.join("audit.jsonl")
}

fn run(args: &[&str], nisse_session: Option<&str>, log: &std::path::Path, stdin: &str) -> Output {
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_nisse-audit-hook"));
    cmd.args(args)
        .env("NISSE_AUDIT_LOG", log)
        .env_remove("NISSE_SESSION")
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    if let Some(id) = nisse_session {
        cmd.env("NISSE_SESSION", id);
    }
    let mut child = cmd.spawn().unwrap();
    // The hook that stands aside for a daemon session exits without reading, so the pipe may already be closed here.
    if let Err(error) = child.stdin.take().unwrap().write_all(stdin.as_bytes()) {
        assert_eq!(
            error.kind(),
            std::io::ErrorKind::BrokenPipe,
            "writing to the hook: {error}"
        );
    }
    child.wait_with_output().unwrap()
}

fn records(log: &std::path::Path) -> Vec<serde_json::Value> {
    std::fs::read_to_string(log)
        .unwrap_or_default()
        .lines()
        .map(|l| serde_json::from_str(l).unwrap())
        .collect()
}

#[test]
fn the_daemons_own_hook_records_the_call_as_daemon() {
    let log = scratch("daemon");
    let out = run(&[], Some("s-1"), &log, PAYLOAD);
    assert!(out.status.success());
    let r = records(&log);
    assert_eq!(r.len(), 1);
    assert_eq!(r[0]["source"], "daemon");
    assert_eq!(r[0]["detail"]["tool_name"], "Bash");
}

#[test]
fn the_managed_hook_records_a_terminal_call_as_terminal() {
    let log = scratch("terminal");
    let out = run(&["--managed"], None, &log, PAYLOAD);
    assert!(out.status.success());
    let r = records(&log);
    assert_eq!(r.len(), 1);
    assert_eq!(r[0]["source"], "terminal");
    assert_eq!(r[0]["session"], "s-1");
    assert_eq!(r[0]["kind"], "tool");
}

// N-812c: NISSE_SESSION is inherited by everything the daemon's CLI starts, so a `claude -p` the AI runs inside it has the
// variable but another session id in its payloads. Only the daemon's own session stands aside; this one is recorded.
#[test]
fn the_managed_hook_records_a_nested_session_that_inherited_the_daemons_variable() {
    let log = scratch("nested");
    let out = run(&["--managed"], Some("s-daemon"), &log, PAYLOAD);
    assert!(out.status.success());
    let r = records(&log);
    assert_eq!(r.len(), 1, "{r:?}");
    assert_eq!(r[0]["source"], "terminal");
    assert_eq!(r[0]["session"], "s-1");
}

#[test]
fn the_managed_hook_skips_daemon_sessions_so_they_are_not_recorded_twice() {
    let log = scratch("skip");
    let out = run(&["--managed"], Some("s-1"), &log, PAYLOAD);
    assert!(out.status.success());
    assert!(
        records(&log).is_empty(),
        "a daemon session must be recorded by its own hook only"
    );
    // An empty value counts as not set: the daemon never sets it empty, and a stray export must not hide a terminal.
    let out = run(&["--managed"], Some(""), &log, PAYLOAD);
    assert!(out.status.success());
    assert_eq!(records(&log).len(), 1);
}

#[test]
fn neither_hook_ever_prints_a_decision_or_fails() {
    for args in [&[][..], &["--managed"][..]] {
        let log = scratch("quiet");
        let out = run(args, None, &log, PAYLOAD);
        assert!(out.status.success(), "{args:?}");
        assert!(
            out.stdout.is_empty(),
            "{args:?} printed {:?}",
            String::from_utf8_lossy(&out.stdout)
        );
        assert!(out.stderr.is_empty(), "{args:?} wrote to stderr");
        // Garbage in, still silent and successful.
        let out = run(args, None, &log, "not json at all");
        assert!(out.status.success() && out.stdout.is_empty() && out.stderr.is_empty());
    }
}

#[test]
fn an_unwritable_log_is_silent_and_still_exits_zero() {
    // The log path is a directory: opening it for append fails.
    let dir = scratch("unwritable").parent().unwrap().to_path_buf();
    for args in [&[][..], &["--managed"][..]] {
        let out = run(args, None, &dir, PAYLOAD);
        assert!(out.status.success(), "{args:?}");
        assert!(out.stdout.is_empty() && out.stderr.is_empty(), "{args:?}");
    }
}

#[test]
fn an_unknown_argument_is_ignored_not_fatal() {
    let log = scratch("unknown-arg");
    let out = run(&["--something-new"], None, &log, PAYLOAD);
    assert!(out.status.success() && out.stdout.is_empty());
    assert_eq!(records(&log)[0]["source"], "daemon");
}

/// N-219c, through the real binary: a tool call that prints a key leaves a record with the key replaced and a flag saying so,
/// for the daemon's hook and for the machine-wide hook alike. The key is built from pieces so this file holds no token-shaped text.
#[test]
fn a_key_in_a_tool_call_never_reaches_the_log_for_either_hook() {
    let key = format!("{}{}", "sk-ant-api03-", "Zq3x".repeat(20));
    let payload = serde_json::json!({
        "session_id": "s-9",
        "hook_event_name": "PostToolUse",
        "tool_name": "Bash",
        "tool_input": { "command": "printenv" },
        "tool_response": { "stdout": format!("HOME=/home/u\nSHELL=/bin/bash\nMY_KEY={key}\n"), "huge": "x".repeat(1_000_000) },
    })
    .to_string();
    for (args, nisse_session) in [(&[][..], Some("s-9")), (&["--managed"][..], None)] {
        let log = scratch("redact");
        let out = run(args, nisse_session, &log, &payload);
        assert!(out.status.success());
        let text = std::fs::read_to_string(&log).unwrap();
        assert!(!text.contains(&key), "the key is in the log: {args:?}");
        assert!(text.len() < 20_000, "the record is {} bytes: {args:?}", text.len());
        let r = records(&log);
        assert_eq!(r.len(), 1);
        assert_eq!(
            r[0]["detail"]["tool_response"]["stdout"],
            "HOME=/home/u\nSHELL=/bin/bash\nMY_KEY=[redacted: api-key]\n"
        );
        assert_eq!(r[0]["changed"]["redacted"][0]["field"], "detail.tool_response.stdout");
        assert_eq!(r[0]["changed"]["cut"][0]["field"], "detail.tool_response.huge");
    }
}

// N-921c: Codex runs the machine-wide hooks too. Its payloads (captured from the real CLI) name Codex's own thread, not nisse's session, so the
// provider mode records a daemon session under nisse's id with source daemon, and anything else as a terminal session.
const CODEX_PRE: &str = include_str!("../../nisse-daemon/tests/fixtures/codex/hook-pre.json");
const CODEX_POST: &str = include_str!("../../nisse-daemon/tests/fixtures/codex/hook-post.json");

#[test]
fn a_codex_call_in_a_daemon_session_is_recorded_as_daemon_under_the_nisse_session() {
    let log = scratch("codex-daemon");
    for payload in [CODEX_PRE, CODEX_POST] {
        let out = run(&["--provider"], Some("nisse-sess-7"), &log, payload);
        assert!(out.status.success());
        assert!(out.stdout.is_empty(), "the audit hook never decides");
    }
    let r = records(&log);
    assert_eq!(r.len(), 2, "{r:?}");
    for rec in &r {
        assert_eq!(rec["source"], "daemon");
        assert_eq!(rec["session"], "nisse-sess-7", "not Codex's thread id");
        assert_eq!(rec["detail"]["tool_name"], "Bash");
    }
}

#[test]
fn a_codex_call_in_a_terminal_is_recorded_as_terminal_under_codexs_own_thread() {
    let log = scratch("codex-terminal");
    let out = run(&["--provider"], None, &log, CODEX_PRE);
    assert!(out.status.success());
    let r = records(&log);
    assert_eq!(r.len(), 1);
    assert_eq!(r[0]["source"], "terminal");
    assert_eq!(r[0]["session"], "01a29e72-061e-73f1-86d8-8446cb58c776");
}
