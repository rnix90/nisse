// SPDX-License-Identifier: GPL-2.0-or-later
//! Dev environments (N-610): git in a repository, the containers (podman and toolbox), and the toolchains installed. A git
//! call that changes something elsewhere (push, send-email) is held as outbound (guardrail 2); the rest is local.

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{list, ok, plain, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Git), Box::new(Containers), Box::new(InContainer), Box::new(Toolchains)]
}

/// git's subcommand: the first word after git's own options (-c a=b, -C dir, --git-dir=x ...).
fn subcommand(args: &[String]) -> Option<&str> {
    let mut i = 0;
    while i < args.len() {
        let a = args[i].as_str();
        if a == "-c" || a == "-C" || a == "--git-dir" || a == "--work-tree" || a == "--namespace" {
            i += 2;
        } else if a.starts_with('-') {
            i += 1;
        } else {
            return Some(a);
        }
    }
    None
}

const OUTBOUND: &[&str] = &["push", "send-email", "request-pull"];

struct Git;
impl Tool for Git {
    fn name(&self) -> &'static str {
        "git"
    }
    fn description(&self) -> &'static str {
        "Runs git in a repository (args is git's arguments, for example [\"status\"]). Pushing or sending mail asks the \
         person first."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"repo": {"type": "string"}, "args": {"type": "array", "items": {"type": "string"}}}, "required": ["repo", "args"]})
    }
    fn undo(&self) -> &'static str {
        "Local history: git reset or git revert; a push can only be followed by another push."
    }
    fn guard(&self, input: &Value) -> Guard {
        let args = list(input, "args").unwrap_or_default();
        match subcommand(&args) {
            Some(s) if OUTBOUND.contains(&s) => {
                Guard::Held { class: "outbound", reason: format!("git {s} changes something on another computer") }
            }
            _ => Guard::Free,
        }
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let repo = text(input, "repo")?;
        let args = list(input, "args")?;
        if subcommand(&args).is_none() {
            return Err("Give git a subcommand, for example [\"status\"].".into());
        }
        let mut argv = strings(&["git", "-C", repo]);
        argv.extend(args);
        let out = ok("git", run.run(&argv, None)?)?;
        Ok(json!({ "output": format!("{}{}", out.stdout, out.stderr).trim() }))
    }
}

struct Containers;
impl Tool for Containers {
    fn name(&self) -> &'static str {
        "list_containers"
    }
    fn description(&self) -> &'static str {
        "Lists the containers (podman) and toolbox environments."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let out = ok("podman ps", run.run(&strings(&["podman", "ps", "--all", "--format", "json"]), None)?)?;
        let list: Value = serde_json::from_str(out.stdout.trim()).unwrap_or(Value::Array(vec![]));
        Ok(json!({ "containers": list }))
    }
}

struct InContainer;
impl Tool for InContainer {
    fn name(&self) -> &'static str {
        "run_in_container"
    }
    fn description(&self) -> &'static str {
        "Runs a command in a toolbox environment (made first when create is true)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "name": {"type": "string"}, "command": {"type": "array", "items": {"type": "string"}}, "create": {"type": "boolean"}
        }, "required": ["name", "command"]})
    }
    fn undo(&self) -> &'static str {
        "Inside a container: remove the container with podman rm."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let name = text(input, "name")?;
        if !plain(name) {
            return Err(format!("{name:?} is not a container name."));
        }
        let command = list(input, "command")?;
        if command.is_empty() {
            return Err("Give a command to run.".into());
        }
        if input["create"].as_bool() == Some(true) {
            ok("toolbox create", run.run(&strings(&["toolbox", "create", "--assumeyes", name]), None)?)?;
        }
        let mut argv = strings(&["toolbox", "run", "--container", name]);
        argv.extend(command);
        let out = ok("toolbox run", run.run(&argv, None)?)?;
        Ok(json!({ "output": out.stdout.trim() }))
    }
}

struct Toolchains;
impl Tool for Toolchains {
    fn name(&self) -> &'static str {
        "list_toolchains"
    }
    fn description(&self) -> &'static str {
        "Says which compilers and language tools are installed, with their versions."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let mut found = serde_json::Map::new();
        for (tool, flag) in [("gcc", "--version"), ("rustc", "--version"), ("cargo", "--version"), ("python3", "--version"), ("node", "--version"), ("go", "version")] {
            if let Ok(out) = run.run(&strings(&[tool, flag]), None) {
                if out.status == 0 {
                    let line = format!("{}{}", out.stdout, out.stderr);
                    found.insert(tool.into(), json!(line.lines().next().unwrap_or("").trim()));
                }
            }
        }
        Ok(json!({ "toolchains": found }))
    }
}
