// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921c: `nisse-guard-hook --daemon-only` is the guard as Codex's machine-wide managed hook runs it. Codex also runs in a terminal, where there is no
//! daemon to ask, so the hook stands aside there; inside a daemon session (NISSE_SESSION is set) it holds a guarded call exactly as for Claude Code, and
//! a daemon it cannot reach counts as deny.
use std::io::Write;
use std::process::{Command, Stdio};

const CODEX_PRE: &str = include_str!("../../nisse-daemon/tests/fixtures/codex/hook-pre.json");

fn guarded() -> String {
    let mut v: serde_json::Value = serde_json::from_str(CODEX_PRE).unwrap();
    v["tool_input"]["command"] = serde_json::json!("git push origin main");
    v.to_string()
}

fn run(args: &[&str], session: Option<&str>, stdin: &str) -> (bool, String) {
    let mut cmd = Command::new(env!("CARGO_BIN_EXE_nisse-guard-hook"));
    cmd.args(args)
        .env_remove("NISSE_SESSION")
        // no session bus to reach: a held call can only be refused
        .env("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent/nisse-test-bus")
        .env("NISSE_GUARD_MAX_WAIT_SECS", "2")
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped());
    if let Some(s) = session {
        cmd.env("NISSE_SESSION", s);
    }
    let mut child = cmd.spawn().unwrap();
    let _ = child.stdin.take().unwrap().write_all(stdin.as_bytes());
    let out = child.wait_with_output().unwrap();
    (out.status.success(), String::from_utf8_lossy(&out.stdout).to_string())
}

#[test]
fn outside_a_daemon_session_the_codex_hook_stands_aside() {
    let (ok, out) = run(&["--daemon-only"], None, &guarded());
    assert!(ok);
    assert!(out.trim().is_empty(), "a terminal Codex has no daemon to ask: {out:?}");
    // an empty value counts as not set, as for the audit hook
    let (_, out) = run(&["--daemon-only"], Some(""), &guarded());
    assert!(out.trim().is_empty());
}

#[test]
fn inside_a_daemon_session_a_guarded_call_with_no_daemon_is_denied() {
    let (ok, out) = run(&["--daemon-only"], Some("nisse-sess-7"), &guarded());
    assert!(ok, "the hook always exits 0");
    let v: serde_json::Value = serde_json::from_str(out.trim()).expect(&out);
    assert_eq!(v["hookSpecificOutput"]["permissionDecision"], "deny", "{out}");
}

#[test]
fn without_the_flag_the_hook_acts_as_before() {
    // the daemon's own Claude Code hook has no flag and no NISSE_SESSION requirement
    let (ok, out) = run(&[], None, &guarded());
    assert!(ok);
    assert!(out.contains("deny"), "{out}");
}
