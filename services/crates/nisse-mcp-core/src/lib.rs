// SPDX-License-Identifier: GPL-2.0-or-later
//! The framework of nisse's own AI tools (N-601): a Model Context Protocol server on standard input and output, one JSON
//! message per line, in front of a registry of tools. Each tool declares its guardrail class for a given input (read by
//! `nisse-guard-hook`, which holds a held call for the person's approval) and how its change is undone (the catalogue,
//! N-618). The audit log needs nothing here: `nisse-audit-hook` records every tool call. A tool that panics answers with an
//! error and the server keeps serving. Commands go through a `Runner`, so tests use a fake.

use std::collections::HashMap;
use std::io::{BufRead, Write};
use std::panic::{catch_unwind, AssertUnwindSafe};
use std::process::{Command, Stdio};

use serde_json::{json, Value};

const PROTOCOL: &str = "2025-06-18";

/// What a call needs before it runs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Guard {
    /// Runs without asking.
    Free,
    /// Held for the person's approval. `class` is one of nisse-guard's categories ("delete", "overwrite", "outbound",
    /// "spend", "secret"); `reason` is shown in the approval.
    Held { class: &'static str, reason: String },
}

/// What a command printed and how it ended.
#[derive(Debug, Clone, Default)]
pub struct Output {
    pub status: i32,
    pub stdout: String,
    pub stderr: String,
}

/// Runs commands for the tools.
pub trait Runner {
    /// Runs `argv` (with `stdin`, when given). Err when it could not be started, or (for the fake) is not known.
    fn run(&mut self, argv: &[String], stdin: Option<&[u8]>) -> Result<Output, String>;

    /// Starts `argv` and does not wait for it or its output (an app being launched hands its output pipes on to the app, so
    /// waiting for the output would wait for the app to close). The default runs it, for runners that only record.
    fn spawn(&mut self, argv: &[String]) -> Result<(), String> {
        self.run(argv, None).map(|_| ())
    }
}

/// One tool.
pub trait Tool {
    fn name(&self) -> &'static str;
    fn description(&self) -> &'static str;
    /// The JSON Schema of the arguments.
    fn schema(&self) -> Value;
    /// How a change it makes is undone, in a sentence (the catalogue).
    fn undo(&self) -> &'static str;
    /// The guardrail class of a call with this input.
    fn guard(&self, input: &Value) -> Guard;
    /// Does the work. The Ok value is returned to the model as JSON text; Err is a sentence the model reads.
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String>;
}

/// One row of the catalogue.
#[derive(Debug, Clone)]
pub struct Row {
    pub name: &'static str,
    pub description: &'static str,
    pub undo: &'static str,
}

/// The tools a server offers, in order.
pub struct Registry {
    tools: Vec<Box<dyn Tool>>,
}

impl Registry {
    pub fn new(tools: Vec<Box<dyn Tool>>) -> Registry {
        Registry { tools }
    }

    pub fn find(&self, name: &str) -> Option<&dyn Tool> {
        self.tools.iter().find(|t| t.name() == name).map(|t| t.as_ref())
    }

    /// The guardrail class of a call; None for a tool this registry does not have.
    pub fn guard(&self, name: &str, input: &Value) -> Option<Guard> {
        self.find(name).map(|t| t.guard(input))
    }

    pub fn catalogue(&self) -> Vec<Row> {
        self.tools.iter().map(|t| Row { name: t.name(), description: t.description(), undo: t.undo() }).collect()
    }

    fn list(&self) -> Value {
        Value::Array(
            self.tools
                .iter()
                .map(|t| json!({ "name": t.name(), "description": t.description(), "inputSchema": t.schema() }))
                .collect(),
        )
    }
}

/// The MCP server.
pub struct Server {
    name: &'static str,
    registry: Registry,
    runner: Box<dyn Runner>,
}

impl Server {
    pub fn new(name: &'static str, registry: Registry, runner: Box<dyn Runner>) -> Server {
        Server { name, registry, runner }
    }

    /// One incoming line; None when nothing is to be answered (a notification).
    pub fn handle(&mut self, line: &str) -> Option<String> {
        let Ok(message) = serde_json::from_str::<Value>(line) else {
            return Some(error(Value::Null, -32700, "The line is not JSON."));
        };
        let id = message.get("id")?.clone();
        let params = &message["params"];
        let result = match message["method"].as_str().unwrap_or_default() {
            "initialize" => json!({
                "protocolVersion": params["protocolVersion"].as_str().unwrap_or(PROTOCOL),
                "capabilities": { "tools": {} },
                "serverInfo": { "name": self.name, "version": env!("CARGO_PKG_VERSION") }
            }),
            "ping" => json!({}),
            "tools/list" => json!({ "tools": self.registry.list() }),
            "tools/call" => {
                let (text, is_error) = self.call(params["name"].as_str().unwrap_or(""), &params["arguments"]);
                json!({ "content": [{ "type": "text", "text": text }], "isError": is_error })
            }
            _ => return Some(error(id, -32601, "No such method.")),
        };
        Some(json!({ "jsonrpc": "2.0", "id": id, "result": result }).to_string())
    }

    fn call(&mut self, name: &str, arguments: &Value) -> (String, bool) {
        let Some(tool) = self.registry.find(name) else {
            return (format!("There is no tool called {name}."), true);
        };
        let runner = &mut self.runner;
        match catch_unwind(AssertUnwindSafe(|| tool.call(arguments, runner.as_mut()))) {
            Ok(Ok(value)) => (value.to_string(), false),
            Ok(Err(message)) => (message, true),
            Err(panic) => {
                let what = panic
                    .downcast_ref::<&str>()
                    .map(|s| s.to_string())
                    .or_else(|| panic.downcast_ref::<String>().cloned())
                    .unwrap_or_else(|| "unknown".into());
                (format!("The tool {name} failed inside ({what}); nothing else was affected."), true)
            }
        }
    }

    /// Serves until the input ends.
    pub fn serve(&mut self, input: impl BufRead, mut output: impl Write) -> std::io::Result<()> {
        for line in input.lines() {
            let line = line?;
            if line.trim().is_empty() {
                continue;
            }
            if let Some(answer) = self.handle(&line) {
                writeln!(output, "{answer}")?;
                output.flush()?;
            }
        }
        Ok(())
    }
}

fn error(id: Value, code: i64, message: &str) -> String {
    json!({ "jsonrpc": "2.0", "id": id, "error": { "code": code, "message": message } }).to_string()
}

/// Runs real commands.
pub struct SystemRunner;

impl Runner for SystemRunner {
    fn run(&mut self, argv: &[String], stdin: Option<&[u8]>) -> Result<Output, String> {
        let (program, args) = argv.split_first().ok_or("nothing to run")?;
        let mut child = Command::new(program)
            .args(args)
            .stdin(if stdin.is_some() { Stdio::piped() } else { Stdio::null() })
            .stdout(Stdio::piped())
            .stderr(Stdio::piped())
            .spawn()
            .map_err(|e| format!("could not start {program}: {e}"))?;
        // stdin is written from a thread of its own while the output is read (review N-812d): a command that echoes a large input
        // (sudo tee) otherwise fills both pipes and both sides wait for ever. A command that does not read its stdin closes the
        // pipe early; that is not a failure of the command.
        let writer = match (stdin, child.stdin.take()) {
            (Some(data), Some(mut pipe)) => {
                let data = data.to_vec();
                Some(std::thread::spawn(move || match pipe.write_all(&data) {
                    Err(e) if e.kind() != std::io::ErrorKind::BrokenPipe => Err(e.to_string()),
                    _ => Ok(()),
                }))
            }
            _ => None,
        };
        let out = child.wait_with_output().map_err(|e| format!("{program} failed: {e}"))?;
        if let Some(writer) = writer {
            writer
                .join()
                .unwrap_or_else(|_| Err("the writer stopped".into()))
                .map_err(|e| format!("could not write to {program}: {e}"))?;
        }
        Ok(Output {
            status: out.status.code().unwrap_or(-1),
            stdout: String::from_utf8_lossy(&out.stdout).into_owned(),
            stderr: String::from_utf8_lossy(&out.stderr).into_owned(),
        })
    }

    fn spawn(&mut self, argv: &[String]) -> Result<(), String> {
        let (program, args) = argv.split_first().ok_or("nothing to run")?;
        let mut child = Command::new(program)
            .args(args)
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()
            .map_err(|e| format!("could not start {program}: {e}"))?;
        // reaped when it ends, so a launched app leaves no zombie for the life of the server (review N-812d)
        std::thread::spawn(move || {
            let _ = child.wait();
        });
        Ok(())
    }
}

/// A runner for tests: answers known programs with set output and records every command line.
#[derive(Default)]
pub struct FakeRunner {
    answers: HashMap<String, Output>,
    log: Vec<String>,
    /// What each command got on its standard input, by its line in the log.
    pub stdin: Vec<Option<Vec<u8>>>,
}

impl FakeRunner {
    /// Answers any command whose program (or whose first words) is `key`.
    pub fn answer(&mut self, key: &str, status: i32, stdout: &str, stderr: &str) {
        self.answers.insert(key.into(), Output { status, stdout: stdout.into(), stderr: stderr.into() });
    }

    pub fn ran(&self) -> Vec<String> {
        self.log.clone()
    }
}

impl Runner for FakeRunner {
    fn run(&mut self, argv: &[String], stdin: Option<&[u8]>) -> Result<Output, String> {
        let line = argv.join(" ");
        self.log.push(line.clone());
        self.stdin.push(stdin.map(|s| s.to_vec()));
        // the longest key that starts the command line wins, so "dnf install" can answer differently from "dnf"
        let best = self
            .answers
            .iter()
            .filter(|(k, _)| line == **k || line.starts_with(&format!("{k} ")))
            .max_by_key(|(k, _)| k.len());
        match best {
            Some((_, out)) => Ok(out.clone()),
            None => Err(format!("the fake runner does not know: {line}")),
        }
    }
}
