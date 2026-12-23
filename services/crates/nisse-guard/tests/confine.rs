// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 11: while a "Change This" request is open, its session may read, and may write only inside the staged folder. Everything else is denied outright
//! (not held for an approval: nobody is meant to approve a widget edit that reaches outside its folder).
use std::time::Duration;

use nisse_guard::hook::{run_confined, Approver, Outcome};
use nisse_guard::Context;
use serde_json::{json, Value};

const STAGED: &str = "/home/u/.local/share/nisse/shell/sections/.staged/widgets";

fn exists(_: &str) -> bool {
    false
}

fn cx() -> Context<'static> {
    Context { cwd: STAGED, home: "/home/u", exists: &exists }
}

/// An approver that must never be asked: a confined denial is final.
struct Never;
impl Approver for Never {
    fn request(&self, _: &str, _: &str, _: &str, _: &str, _: &Value) -> Result<String, String> {
        panic!("a confined session's denial must not become an approval");
    }
    fn wait(&self, _: &str, _: Duration) -> Result<Outcome, String> {
        panic!("never asked");
    }
}

fn call(tool: &str, input: Value) -> String {
    json!({ "tool_name": tool, "tool_input": input, "session_id": "s1", "cwd": STAGED }).to_string()
}

fn verdict(tool: &str, input: Value) -> Option<String> {
    run_confined(&call(tool, input), &Never, &cx(), Duration::from_secs(1), Some(STAGED))
}

fn denied(line: &Option<String>) -> bool {
    line.as_deref().is_some_and(|l| l.contains("\"deny\""))
}

#[test]
fn guard_denies_writes_outside_the_staged_folder() {
    assert!(denied(&verdict("Write", json!({"file_path": "/home/u/.bashrc", "content": "x"}))));
    assert!(denied(&verdict("Edit", json!({"file_path": "/etc/passwd", "old_string": "a", "new_string": "b"}))));
    assert!(denied(&verdict("Write", json!({"file_path": "/home/u/.local/share/nisse/shell/sections/widgets/Live.qml", "content": "x"}))), "the live folder is not the staged one");
}

#[test]
fn writes_inside_the_staged_folder_pass() {
    assert_eq!(verdict("Write", json!({"file_path": format!("{STAGED}/clock/Widget.qml"), "content": "x"})), None);
    assert_eq!(verdict("Edit", json!({"file_path": format!("{STAGED}/new-messages/Widget.qml"), "old_string": "a", "new_string": "b"})), None);
    assert_eq!(verdict("Write", json!({"file_path": "clock/manifest.json", "content": "{}"})), None, "a relative path is inside the working folder");
}

#[test]
fn a_dot_dot_path_cannot_leave_the_staged_folder() {
    assert!(denied(&verdict("Write", json!({"file_path": format!("{STAGED}/../../widgets/Widget.qml"), "content": "x"}))));
    assert!(denied(&verdict("Write", json!({"file_path": "../../../../../../../../tmp/x", "content": "x"}))));
}

#[test]
fn a_folder_with_the_same_start_is_not_inside() {
    assert!(denied(&verdict("Write", json!({"file_path": format!("{STAGED}-evil/Widget.qml"), "content": "x"}))));
}

#[test]
fn shell_and_other_tools_are_denied_while_reading_stays_allowed() {
    assert!(denied(&verdict("Bash", json!({"command": "echo hi > ~/x"}))));
    assert!(denied(&verdict("Bash", json!({"command": "ls"}))), "even a harmless command: the shell cannot be confined");
    assert!(denied(&verdict("WebFetch", json!({"url": "https://example.com"}))));
    assert!(denied(&verdict("mcp__nisse__anything", json!({}))));
    assert_eq!(verdict("Read", json!({"file_path": format!("{STAGED}/clock/Widget.qml")})), None);
    assert_eq!(verdict("Grep", json!({"pattern": "x", "path": STAGED})), None);
    assert_eq!(verdict("Glob", json!({"pattern": "*.qml"})), None);
}

#[test]
fn a_secret_is_still_unreadable() {
    // Reading is allowed in general but the secret rule still holds: it files an approval (the Never approver panics), so use the classifier directly
    let verdict = nisse_guard::classify("Read", &json!({"file_path": "/home/u/.ssh/id_ed25519"}), &cx());
    assert!(matches!(verdict, nisse_guard::Verdict::Guarded { .. }));
}

#[test]
fn without_a_confinement_nothing_changes() {
    let payload = call("Read", json!({"file_path": "/home/u/project/a.txt"}));
    assert_eq!(nisse_guard::hook::run(&payload, &Never, &cx(), Duration::from_secs(1)), None);
    assert_eq!(run_confined(&payload, &Never, &cx(), Duration::from_secs(1), None), None);
    let bash = call("Bash", json!({"command": "ls"}));
    assert_eq!(run_confined(&bash, &Never, &cx(), Duration::from_secs(1), None), None, "no confinement, no denial");
}
