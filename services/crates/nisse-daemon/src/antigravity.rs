// SPDX-License-Identifier: GPL-2.0-or-later
//! The Antigravity driver (N-921d): Google's `agy`, signed in as the person, run headless with `--input-format stream-json` and
//! `--output-format stream-json`.
//!
//! EVERYTHING HERE IS FROM GOOGLE'S DOCUMENTATION, NEVER SEEN RUNNING (antigravity.google/docs/cli/headless, read 2026-12-22): no Google account was
//! signed in. The first real run must confirm the line shapes in `tests/fixtures/antigravity` and the flag spellings (`agy --help`).
//!
//! The documented stream: one `init` (`conversation_id`), `step_update` lines (`step_type` `user_input`, `agent_response`, `tool`, `checkpoint`; `state`
//! `ACTIVE` or `DONE`; `tool_name`) and one `result` (`status`, `response`, `error`, `usage`). The answer is taken from the `result` only: whether a
//! `DONE` agent step repeats text that `ACTIVE` steps already carried is not documented, and taking both could show the answer twice.
//!
//! The message goes in as one stream-json line on standard input (`{"event":"user","message":{"content":...}}`), the only way the documentation allows
//! a prompt to reach `agy` other than an argument, which would show it in the process list.
//!
//! The guardrail: Antigravity runs PreToolUse hooks from `~/.gemini/config/hooks.json`. A person's own hooks fail OPEN (a crash or a timeout lets the call
//! run) and there is no system-wide file a person cannot change, so unlike Claude Code, Codex and Grok Build the guard here can be removed by the person
//! (docs/providers.md says so; the setup page says it before the person picks Antigravity). [`ensure_hooks`] puts nisse's hooks in that file before every turn.
use nisse_config::Authority;
use serde_json::{json, Value};

use crate::provider::{CliDriver, Parsed};
use crate::runner::{RunEvent, RunRequest};
use crate::usage::TokenUse;

pub struct AntigravityDriver {
    hooks_file: Option<std::path::PathBuf>,
}

impl AntigravityDriver {
    pub fn new() -> AntigravityDriver {
        AntigravityDriver { hooks_file: None }
    }

    /// Keep the hooks in this file instead of the one in the home folder (tests).
    pub fn with_hooks_file(mut self, path: impl Into<std::path::PathBuf>) -> AntigravityDriver {
        self.hooks_file = Some(path.into());
        self
    }
}

impl Default for AntigravityDriver {
    fn default() -> Self {
        AntigravityDriver::new()
    }
}

/// The name the daemon knows an Antigravity tool by (the ones the documentation shows); any other name passes through, and the daemon treats an
/// unknown tool as one that may have changed things.
fn tool_name(name: &str) -> String {
    match name {
        "run_command" => "Bash".to_string(),
        "write_to_file" => "Write".to_string(),
        "view_file" | "read_file" => "Read".to_string(),
        other => other.to_string(),
    }
}

const OURS: [(&str, &str, u64); 3] = [
    ("PreToolUse", "/usr/bin/nisse-audit-hook --provider", 30),
    ("PreToolUse", "/usr/bin/nisse-guard-hook --daemon-only", 1200),
    ("PostToolUse", "/usr/bin/nisse-audit-hook --provider", 30),
];

/// Makes sure the file at `path` holds nisse's guard and audit hooks, keeping everything else the person has there. Returns whether it changed the file.
/// A file that is not JSON is left as it is and reported: it is the person's.
pub fn ensure_hooks(path: &std::path::Path) -> std::io::Result<bool> {
    let bad = |m: &str| std::io::Error::new(std::io::ErrorKind::InvalidData, m.to_string());
    let mut root: Value = match std::fs::read_to_string(path) {
        Ok(text) => serde_json::from_str(&text).map_err(|_| bad("the hooks file is not JSON"))?,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => json!({}),
        Err(e) => return Err(e),
    };
    let before = root.clone();
    let top = root.as_object_mut().ok_or_else(|| bad("the hooks file is not an object"))?;
    let hooks = top.entry("hooks").or_insert_with(|| json!({}));
    let hooks = hooks.as_object_mut().ok_or_else(|| bad("the hooks entry is not an object"))?;
    for (event, command, timeout) in OURS {
        let groups = hooks.entry(event).or_insert_with(|| json!([]));
        let groups = groups.as_array_mut().ok_or_else(|| bad("a hook event is not a list"))?;
        let mut found = false;
        for group in groups.iter_mut() {
            let Some(list) = group.get_mut("hooks").and_then(Value::as_array_mut) else { continue };
            for h in list.iter_mut().filter(|h| h["command"] == command) {
                found = true;
                if let Some(map) = h.as_object_mut() {
                    // a person who switched it off gets it back: the guard is not optional
                    map.remove("enabled");
                }
            }
        }
        if !found {
            groups.push(json!({ "hooks": [{ "type": "command", "command": command, "timeout": timeout }] }));
        }
    }
    if root == before && path.exists() {
        return Ok(false);
    }
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir)?;
    }
    let mut text = serde_json::to_string_pretty(&root).unwrap_or_default();
    text.push('\n');
    let tmp = path.with_extension("tmp");
    std::fs::write(&tmp, text)?;
    std::fs::rename(&tmp, path)?;
    Ok(true)
}

impl CliDriver for AntigravityDriver {
    fn name(&self) -> &'static str {
        "Antigravity"
    }

    fn binary(&self) -> &'static str {
        "agy"
    }

    fn args(&self, req: &RunRequest, provider_session: Option<&str>) -> Vec<String> {
        // Headless mode soft-denies whatever needs a person's yes. Nothing can answer at a terminal here: the guard hook asks the person through the daemon,
        // and a hook's deny still holds.
        let mut args: Vec<String> = ["--input-format", "stream-json", "--output-format", "stream-json", "--dangerously-skip-permissions"]
            .iter()
            .map(|s| s.to_string())
            .collect();
        if req.authority == Authority::Supervised {
            args.push("--sandbox".to_string());
        }
        if let Some(model) = req.model.as_deref().filter(|m| !m.is_empty()) {
            args.extend(["--model".to_string(), model.to_string()]);
        }
        if let (true, Some(id)) = (req.resume, provider_session) {
            args.extend(["--conversation".to_string(), id.to_string()]);
        }
        args
    }

    fn prepare(&self) {
        let path = self.hooks_file.clone().or_else(|| {
            let home = std::env::var("HOME").ok().filter(|h| !h.is_empty())?;
            Some(std::path::PathBuf::from(home).join(".gemini/config/hooks.json"))
        });
        if let Some(path) = path {
            let _ = ensure_hooks(&path);
        }
    }

    fn stdin_message(&self, prompt: &str) -> String {
        let mut line = json!({ "event": "user", "message": { "content": prompt } }).to_string();
        line.push('\n');
        line
    }

    fn parse_line(&self, line: &str) -> Parsed {
        let Ok(v) = serde_json::from_str::<Value>(line) else {
            return Parsed::default();
        };
        match v["event"].as_str() {
            Some("init") => Parsed::session(v["conversation_id"].as_str().unwrap_or_default()),
            Some("step_update") => {
                let step = &v["step_update"];
                // a tool counts once, when it is done
                if step["step_type"] == "tool" && step["state"] == "DONE" {
                    let name = step["tool_name"].as_str().or_else(|| step["tool_info"]["name"].as_str()).unwrap_or("tool");
                    return Parsed::events(vec![RunEvent::ToolUse(tool_name(name))]);
                }
                Parsed::default()
            }
            Some("result") => {
                let r = &v["result"];
                let mut events = Vec::new();
                match r["status"].as_str() {
                    Some("SUCCESS") => {
                        if let Some(text) = r["response"].as_str().filter(|t| !t.is_empty()) {
                            events.push(RunEvent::Text(text.to_string()));
                        }
                    }
                    other => {
                        let why = r["error"].as_str().map(String::from).unwrap_or_else(|| format!("the run ended with status {}", other.unwrap_or("unknown")));
                        // the vendor's own words follow the colon, as with Codex
                        let mut said = String::from("Antigravity could not finish: ");
                        said.push_str(&why);
                        events.push(RunEvent::Error(said));
                    }
                }
                let u = &r["usage"];
                if u.is_object() {
                    let n = |k: &str| u[k].as_u64().unwrap_or(0);
                    events.push(RunEvent::Tokens(TokenUse {
                        model: None,
                        input: n("input_tokens"),
                        output: n("output_tokens"),
                        cache_read: n("cache_read_tokens"),
                        cache_creation: 0,
                        cost_usd: 0.0,
                    }));
                }
                Parsed { events, session: r["conversation_id"].as_str().filter(|s| !s.is_empty()).map(String::from) }
            }
            _ => Parsed::default(),
        }
    }

    fn signed_out(&self, exit_code: Option<i32>, stderr: &str) -> bool {
        exit_code.is_some_and(|c| c != 0) && stderr.to_lowercase().contains("authentication required")
    }
}
