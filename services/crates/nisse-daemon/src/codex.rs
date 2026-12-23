// SPDX-License-Identifier: GPL-2.0-or-later
//! The Codex driver (N-921c): OpenAI's Codex CLI, signed in as the person, run as `codex exec --json` (docs/providers.md).
//!
//! The line shapes below are the real CLI's (0.179.0), captured against a stand-in model server and kept in `tests/fixtures/codex`: `thread.started`
//! gives the thread id that `resume` needs, `item.started` / `item.completed` carry the items (`agent_message`, `command_execution`, `file_change`,
//! `mcp_tool_call`, `web_search`, `error` with a severity), `turn.completed` the token counts, `turn.failed` the error.
//!
//! The guardrail and the audit are NOT in this file: Codex runs the machine-wide managed hooks of `/etc/codex/requirements.toml` (shipped with the
//! daemon), which call the same `nisse-guard-hook` and `nisse-audit-hook` as Claude Code's. `NISSE_SESSION` (set by the runner) tells the hooks
//! that this is a daemon session.
use nisse_config::Authority;
use serde_json::Value;

use crate::provider::{CliDriver, Parsed};
use crate::runner::{RunEvent, RunRequest};
use crate::usage::TokenUse;

pub struct CodexDriver;

impl CodexDriver {
    pub fn new() -> CodexDriver {
        CodexDriver
    }
}

impl Default for CodexDriver {
    fn default() -> Self {
        CodexDriver::new()
    }
}

/// The name the daemon knows a Codex item by, so that a turn that ran something counts as one that may have changed the computer (N-306).
fn tool_name(item: &Value) -> Option<String> {
    match item["type"].as_str()? {
        "command_execution" => Some("Bash".to_string()),
        "file_change" => Some("Edit".to_string()),
        "web_search" => Some("WebSearch".to_string()),
        "mcp_tool_call" => {
            let server = item["server"].as_str().unwrap_or("mcp");
            let tool = item["tool"].as_str().unwrap_or("call");
            Some(format!("mcp__{server}__{tool}"))
        }
        // `tool_call` is what a call that was blocked before it ran looks like: nothing changed
        _ => None,
    }
}

/// `text` as a TOML basic string, which is how `-c key=value` reads a value (backslashes, quotes and control characters escaped).
fn toml_string(text: &str) -> String {
    let mut out = String::with_capacity(text.len() + 2);
    out.push('"');
    for c in text.chars() {
        match c {
            '\\' => out.push_str("\\\\"),
            '"' => out.push_str("\\\""),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if (c as u32) < 0x20 || c as u32 == 0x7f => out.push_str(&format!("\\u{:04X}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

impl CliDriver for CodexDriver {
    fn name(&self) -> &'static str {
        "Codex"
    }

    fn binary(&self) -> &'static str {
        "codex"
    }

    fn args(&self, req: &RunRequest, provider_session: Option<&str>) -> Vec<String> {
        self.args_with(req, provider_session, None)
    }

    fn args_with(&self, req: &RunRequest, provider_session: Option<&str>, instructions: Option<&str>) -> Vec<String> {
        let sandbox = match req.authority {
            Authority::Autonomous => "danger-full-access",
            Authority::Supervised => "workspace-write",
        };
        // Nothing can answer a question at a terminal here: a call that needs asking is held by the guard hook (which asks the person through
        // the daemon), so Codex's own prompts are off.
        let mut args: Vec<String> = ["exec", "--json", "--skip-git-repo-check", "-c", "approval_policy=\"never\"", "--sandbox", sandbox]
            .iter()
            .map(|s| s.to_string())
            .collect();
        // Extra instructions are `developer_instructions`: Codex adds them as a developer message of their own and keeps its own (checked with the real CLI
        // 0.179.0; `instructions` would replace Codex's). Before `resume` and the message marker, where Codex reads its options.
        if let Some(line) = instructions {
            args.extend(["-c".to_string(), format!("developer_instructions={}", toml_string(line))]);
        }
        if let Some(model) = req.model.as_deref().filter(|m| !m.is_empty()) {
            args.extend(["-m".to_string(), model.to_string()]);
        }
        if let (true, Some(id)) = (req.resume, provider_session) {
            args.extend(["resume".to_string(), id.to_string()]);
        }
        // the message is read from standard input
        args.push("-".to_string());
        args
    }

    fn parse_line(&self, line: &str) -> Parsed {
        let Ok(v) = serde_json::from_str::<Value>(line) else {
            return Parsed::default();
        };
        match v["type"].as_str() {
            Some("thread.started") => Parsed::session(v["thread_id"].as_str().unwrap_or_default()),
            Some("item.started") => match tool_name(&v["item"]) {
                Some(name) => Parsed::events(vec![RunEvent::ToolUse(name)]),
                None => Parsed::default(),
            },
            Some("item.completed") => {
                let item = &v["item"];
                match item["type"].as_str() {
                    Some("agent_message") => match item["text"].as_str() {
                        Some(text) if !text.is_empty() => Parsed::events(vec![RunEvent::Text(text.to_string())]),
                        _ => Parsed::default(),
                    },
                    // a call that finished without a start line (a file change or an MCP call) still counts as a tool that ran
                    Some("file_change") | Some("mcp_tool_call") | Some("web_search") => {
                        Parsed::events(tool_name(item).map(RunEvent::ToolUse).into_iter().collect())
                    }
                    _ => Parsed::default(),
                }
            }
            Some("turn.completed") => {
                let u = &v["usage"];
                let n = |k: &str| u[k].as_u64().unwrap_or(0);
                Parsed::events(vec![RunEvent::Tokens(TokenUse {
                    model: None,
                    input: n("input_tokens"),
                    output: n("output_tokens"),
                    cache_read: n("cached_input_tokens"),
                    cache_creation: n("cache_write_input_tokens"),
                    cost_usd: 0.0,
                })])
            }
            Some("turn.failed") => {
                let message = v["error"]["message"].as_str().unwrap_or("the turn failed");
                let mut said = String::from("Codex could not finish: ");
                said.push_str(message);
                Parsed::events(vec![RunEvent::Error(said)])
            }
            // warnings and the "Reconnecting..." notices are the CLI talking to itself; the end of a failed turn is `turn.failed`
            _ => Parsed::default(),
        }
    }

    fn signed_out(&self, exit_code: Option<i32>, stderr: &str) -> bool {
        exit_code == Some(1) && stderr.contains("Not logged in.")
    }
}
