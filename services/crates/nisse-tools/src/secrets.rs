// SPDX-License-Identifier: GPL-2.0-or-later
//! Secrets (N-706): the model is never handed a value. It lists the ledger (names, no values), asks the person for a new
//! secret through the panel (the person types it into a password box and the panel stores it in the wallet; the tool hears
//! only whether it was stored), and runs a command with a secret by name, in an environment variable or on stdin, never on
//! a command line; every exact copy of the value in the output comes back masked. A command that prints the value in another
//! form (encoded, split, reversed) is not masked (review of Milestone 2, finding 11): the guard judges run_with_secret by
//! its command ([`RUN`]), as it does a job's, and that judgment is advisory.

use std::path::PathBuf;

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::text;

/// The tool that runs a command with a secret; the guard classifies its command.
pub const RUN: &str = "run_with_secret";

/// How long ask_secret waits for the person, in seconds.
const ASK_WAIT: u32 = 900;

/// Reads all of stdin into the variable named by $1, then runs $2 with stdin closed: the value never touches a command line.
/// The value is read whole, trailing newlines too (`$(cat)` alone would drop them).
pub const WITH_ENV: &str = r#"v=$(cat; printf x); v=${v%x}; export "$1=$v"; exec sh -c "$2" </dev/null"#;

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(List), Box::new(Ask), Box::new(RunWith)]
}

fn home() -> PathBuf {
    PathBuf::from(std::env::var("HOME").unwrap_or_default())
}

/// Calls the daemon with busctl (each argument a plain string of the given signature) and returns its one string answer.
fn daemon(run: &mut dyn Runner, call: &[&str]) -> Result<String, String> {
    let mut argv: Vec<String> = ["busctl", "--user", "--json=short", "--timeout=90", "call", "org.nisse.Daemon1", "/org/nisse/Daemon1",
                                 "org.nisse.Daemon1"]
        .iter()
        .map(|s| s.to_string())
        .collect();
    argv.extend(call.iter().map(|s| s.to_string()));
    let out = run.run(&argv, None)?;
    if out.status != 0 {
        return Err(format!("The nisse daemon could not be asked ({}).", out.stderr.trim()));
    }
    let reply: Value = serde_json::from_str(out.stdout.trim()).map_err(|e| format!("The daemon's answer was not JSON ({e})."))?;
    reply["data"][0].as_str().map(String::from).ok_or_else(|| "The daemon gave no answer.".into())
}

/// An environment variable name: a capital or '_' first, then capitals, digits and '_', at most 64.
fn valid_variable(name: &str) -> bool {
    let mut bytes = name.bytes();
    matches!(bytes.next(), Some(b) if b.is_ascii_uppercase() || b == b'_')
        && name.len() <= 64
        && bytes.all(|b| b.is_ascii_uppercase() || b.is_ascii_digit() || b == b'_')
}

struct List;
impl Tool for List {
    fn name(&self) -> &'static str {
        "list_secrets"
    }
    fn description(&self) -> &'static str {
        "Lists every secret this computer keeps, by area, without a value: nisse's own (which run_with_secret can use), other \
         programs' wallet logins, Wi-Fi networks and where each keeps its password, SSH and GPG keys, and how many browser \
         logins there are."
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
        Ok(nisse_secrets::ledger(run, &home()))
    }
}

struct Ask;
impl Tool for Ask {
    fn name(&self) -> &'static str {
        "ask_secret"
    }
    fn description(&self) -> &'static str {
        "Asks the person for a secret (a password, a token, a key) in the nisse panel: they type it into a password box and it \
         is saved in their wallet under the name. You never see it; use it with run_with_secret. Say in why, in one sentence, \
         what it is for. Answers stored, declined or timed out (after 15 minutes)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"name": {"type": "string"}, "why": {"type": "string"}}, "required": ["name", "why"]})
    }
    fn undo(&self) -> &'static str {
        "The person can remove the secret in Settings, under Passwords and Keys."
    }
    fn guard(&self, _input: &Value) -> Guard {
        // the person answers it themselves in the panel
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let name = text(input, "name")?;
        nisse_secrets::valid_name(name)?;
        let why = text(input, "why")?;
        let session = std::env::var("NISSE_SESSION").unwrap_or_default();
        let id = daemon(run, &["RequestSecret", "sss", name, why, &session])?;
        // a minute at a time: one call that blocks for the whole wait can be cut off by the bus (as for approvals)
        for _ in 0..(ASK_WAIT / 60 + 1) {
            let answer = daemon(run, &["WaitSecret", "su", &id, "60"])?;
            if answer != "pending" {
                return Ok(json!({ "name": name, "answer": answer }));
            }
        }
        Ok(json!({ "name": name, "answer": "timed out" }))
    }
}

struct RunWith;
impl Tool for RunWith {
    fn name(&self) -> &'static str {
        RUN
    }
    fn description(&self) -> &'static str {
        "Runs a shell command with one of nisse's secrets, by name: in the environment variable env when given (GH_TOKEN, say), \
         else on the command's standard input. Every exact copy of the value in the output is masked; never print it in any \
         other form."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "name": {"type": "string"}, "command": {"type": "string"}, "env": {"type": "string"}
        }, "required": ["name", "command"]})
    }
    fn undo(&self) -> &'static str {
        "As the command's own work is undone."
    }
    fn guard(&self, _input: &Value) -> Guard {
        // the guard judges the command itself (see the module note); declared free here
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let name = text(input, "name")?;
        let command = text(input, "command")?;
        if command.trim().is_empty() {
            return Err("There is no command to run.".into());
        }
        let env = input.get("env").and_then(Value::as_str);
        if let Some(var) = env {
            if !valid_variable(var) {
                return Err(format!("{var:?} is not an environment variable name (like GH_TOKEN)."));
            }
        }
        let value = nisse_secrets::lookup(run, name)?;
        let argv: Vec<String> = match env {
            Some(var) => ["sh", "-c", WITH_ENV, "sh", var, command].iter().map(|s| s.to_string()).collect(),
            None => ["sh", "-c", command].iter().map(|s| s.to_string()).collect(),
        };
        let out = run.run(&argv, Some(&value))?;
        Ok(json!({
            "exit": out.status,
            "stdout": nisse_secrets::mask(&out.stdout, &value),
            "stderr": nisse_secrets::mask(&out.stderr, &value),
        }))
    }
}
