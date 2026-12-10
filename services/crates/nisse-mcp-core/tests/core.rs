// SPDX-License-Identifier: GPL-2.0-or-later
//! N-601: the tool framework with dummy tools: listing, a call, a tool that panics (the server answers with an error and keeps
//! serving), the guardrail class each tool declares, and the command runner's fake.

use nisse_mcp_core::{FakeRunner, Guard, Registry, Runner, Server, Tool};
use serde_json::{json, Value};

struct Echo;
impl Tool for Echo {
    fn name(&self) -> &'static str {
        "echo_text"
    }
    fn description(&self) -> &'static str {
        "Says the text back."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"text": {"type": "string"}}, "required": ["text"]})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it changes nothing."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let out = run.run(&["echo".into(), input["text"].as_str().unwrap_or("").into()], None)?;
        Ok(json!({ "said": out.stdout.trim() }))
    }
}

struct Wipe;
impl Tool for Wipe {
    fn name(&self) -> &'static str {
        "wipe_folder"
    }
    fn description(&self) -> &'static str {
        "Deletes a folder."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"path": {"type": "string"}}, "required": ["path"]})
    }
    fn undo(&self) -> &'static str {
        "Only a snapshot brings it back."
    }
    fn guard(&self, input: &Value) -> Guard {
        let path = input["path"].as_str().unwrap_or("");
        if path.starts_with("/tmp/") {
            Guard::Free
        } else {
            Guard::Held { class: "delete", reason: format!("deletes {path}") }
        }
    }
    fn call(&self, _input: &Value, _run: &mut dyn Runner) -> Result<Value, String> {
        Ok(json!({ "deleted": true }))
    }
}

struct Boom;
impl Tool for Boom {
    fn name(&self) -> &'static str {
        "boom_now"
    }
    fn description(&self) -> &'static str {
        "Panics."
    }
    fn schema(&self) -> Value {
        json!({"type": "object"})
    }
    fn undo(&self) -> &'static str {
        "-"
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, _run: &mut dyn Runner) -> Result<Value, String> {
        panic!("a bug in a tool")
    }
}

fn registry() -> Registry {
    Registry::new(vec![Box::new(Echo), Box::new(Wipe), Box::new(Boom)])
}

fn ask(server: &mut Server, id: u64, method: &str, params: Value) -> Value {
    let line = json!({"jsonrpc": "2.0", "id": id, "method": method, "params": params}).to_string();
    serde_json::from_str(&server.handle(&line).expect("an answer")).unwrap()
}

fn server(fake: FakeRunner) -> Server {
    Server::new("nisse-test", registry(), Box::new(fake))
}

#[test]
fn initialize_names_the_server_and_offers_tools() {
    let mut s = server(FakeRunner::default());
    let r = ask(&mut s, 1, "initialize", json!({"protocolVersion": "2025-06-18"}));
    assert_eq!(r["result"]["serverInfo"]["name"], "nisse-test");
    assert_eq!(r["result"]["protocolVersion"], "2025-06-18");
    assert!(r["result"]["capabilities"]["tools"].is_object());
}

#[test]
fn a_notification_gets_no_answer() {
    let mut s = server(FakeRunner::default());
    assert!(s.handle(r#"{"jsonrpc":"2.0","method":"notifications/initialized"}"#).is_none());
}

#[test]
fn the_list_has_every_tool_with_its_schema() {
    let mut s = server(FakeRunner::default());
    let r = ask(&mut s, 2, "tools/list", json!({}));
    let names: Vec<&str> = r["result"]["tools"].as_array().unwrap().iter().map(|t| t["name"].as_str().unwrap()).collect();
    assert_eq!(names, ["echo_text", "wipe_folder", "boom_now"]);
    assert_eq!(r["result"]["tools"][0]["inputSchema"]["required"][0], "text");
}

#[test]
fn a_call_runs_through_the_runner_and_answers_json() {
    let mut fake = FakeRunner::default();
    fake.answer("echo", 0, "hello\n", "");
    let mut s = server(fake);
    let r = ask(&mut s, 3, "tools/call", json!({"name": "echo_text", "arguments": {"text": "hello"}}));
    assert_eq!(r["result"]["isError"], false);
    let body: Value = serde_json::from_str(r["result"]["content"][0]["text"].as_str().unwrap()).unwrap();
    assert_eq!(body["said"], "hello");
}

#[test]
fn a_tool_that_panics_is_an_error_and_the_server_keeps_serving() {
    let mut fake = FakeRunner::default();
    fake.answer("echo", 0, "still here\n", "");
    let mut s = server(fake);
    let r = ask(&mut s, 4, "tools/call", json!({"name": "boom_now", "arguments": {}}));
    assert_eq!(r["result"]["isError"], true);
    assert!(r["result"]["content"][0]["text"].as_str().unwrap().contains("a bug in a tool"));
    let r = ask(&mut s, 5, "tools/call", json!({"name": "echo_text", "arguments": {"text": "x"}}));
    assert_eq!(r["result"]["isError"], false, "{r}");
}

#[test]
fn an_unknown_tool_is_an_error() {
    let mut s = server(FakeRunner::default());
    let r = ask(&mut s, 6, "tools/call", json!({"name": "nope", "arguments": {}}));
    assert_eq!(r["result"]["isError"], true);
}

#[test]
fn each_tool_declares_its_guardrail_class_for_the_input() {
    let reg = registry();
    assert_eq!(reg.guard("echo_text", &json!({"text": "x"})), Some(Guard::Free));
    assert_eq!(reg.guard("wipe_folder", &json!({"path": "/tmp/a"})), Some(Guard::Free));
    assert_eq!(
        reg.guard("wipe_folder", &json!({"path": "/home/p/Photos"})),
        Some(Guard::Held { class: "delete", reason: "deletes /home/p/Photos".into() })
    );
    assert_eq!(reg.guard("nope", &json!({})), None);
}

#[test]
fn the_catalogue_view_has_name_guard_and_undo_for_every_tool() {
    let rows = registry().catalogue();
    assert_eq!(rows.len(), 3);
    assert_eq!(rows[1].name, "wipe_folder");
    assert_eq!(rows[1].undo, "Only a snapshot brings it back.");
}

#[test]
fn the_fake_runner_records_what_was_run_and_refuses_what_it_does_not_know() {
    let mut fake = FakeRunner::default();
    fake.answer("dnf", 0, "", "");
    assert!(fake.run(&["dnf".into(), "install".into(), "x".into()], None).is_ok());
    assert!(fake.run(&["rm".into()], None).is_err());
    assert_eq!(fake.ran(), vec!["dnf install x".to_string(), "rm".to_string()]);
}

// found by tools_check on a real machine: gtk-launch hands its output pipes to the app it starts, so a runner that waits for the
// output waits for the app to close; a launched program is spawned, not waited for
#[cfg(unix)]
#[test]
fn a_spawned_program_is_not_waited_for() {
    let start = std::time::Instant::now();
    nisse_mcp_core::SystemRunner.spawn(&["sh".into(), "-c".into(), "sleep 30 &".into()]).unwrap();
    nisse_mcp_core::SystemRunner.spawn(&["sleep".into(), "30".into()]).unwrap();
    assert!(start.elapsed().as_secs() < 5, "spawn waited {:?}", start.elapsed());
}

#[test]
fn the_fake_runner_records_a_spawn() {
    let mut fake = FakeRunner::default();
    fake.answer("gtk-launch", 0, "", "");
    fake.spawn(&["gtk-launch".into(), "org.kde.kate".into()]).unwrap();
    assert_eq!(fake.ran(), ["gtk-launch org.kde.kate"]);
}

// Review N-812d (S4, S18): stdin is written while the output is read, so a command that echoes a large input (sudo tee) cannot fill
// both pipes and hang; a command that never reads its stdin is not a failure; and nothing is left as a zombie.
#[test]
fn a_large_input_echoed_back_does_not_hang_and_an_unread_one_is_not_a_failure() {
    use nisse_mcp_core::{Runner, SystemRunner};
    let (tx, rx) = std::sync::mpsc::channel();
    std::thread::spawn(move || {
        let big = vec![b'a'; 400_000];
        let echoed = SystemRunner.run(&["cat".to_string()], Some(&big)).map(|o| o.stdout.len());
        let unread = SystemRunner.run(&["true".to_string()], Some(&big)).map(|o| o.status);
        let _ = tx.send((echoed, unread));
    });
    let (echoed, unread) = rx.recv_timeout(std::time::Duration::from_secs(20)).expect("the runner hung on a large input");
    assert_eq!(echoed, Ok(400_000));
    assert_eq!(unread, Ok(0));
}
