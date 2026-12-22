// SPDX-License-Identifier: GPL-2.0-or-later
//! The Grok Build driver (N-921e): xAI's CLI, signed in as the person, run headless with `--output-format streaming-json`.
//!
//! EVERYTHING HERE IS FROM xAI'S DOCUMENTATION, NEVER SEEN RUNNING (read 2026-12-22: docs.x.ai headless scripting and the grok-build repository's
//! headless-mode chapter): Grok signed out prints only an error, and with `XAI_API_KEY` set it still said "Not signed in" in headless mode, so no stand-in
//! model server could be pointed at it as was done for Codex. The first real run must confirm the line shapes in `tests/fixtures/grok` and that
//! `--prompt-file /dev/stdin` reads the message (the documentation says headless mode does not read piped standard input, and offers `--prompt-file`).
//!
//! The documented events: `text` (a chunk, field `data`), `thought`, `tool_call` / `tool_call_update` (`toolCallId`, `toolName`, `kind`, `status`),
//! `usage` (token counts), `end` (`sessionId`), `error` (`message`). The list is not exhaustive (`max_turns_reached`, `auto_compact_*` are also named): lines
//! not known here are ignored.
//!
//! The guardrail and the audit are NOT in this file: Grok runs the hooks of `/etc/grok/requirements.toml` (shipped with the daemon), which call the same
//! `nisse-guard-hook` and `nisse-audit-hook` as Claude Code's. Grok's own prompts are off (`--always-approve`: its documentation says deny rules, hooks and
//! admin locks still apply), so a call that needs a person's yes is held by the guard hook.
use nisse_config::Authority;
use serde_json::Value;

use crate::provider::{CliDriver, Parsed};
use crate::runner::{RunEvent, RunRequest};
use crate::usage::TokenUse;

pub struct GrokDriver;

impl GrokDriver {
    pub fn new() -> GrokDriver {
        GrokDriver
    }
}

impl Default for GrokDriver {
    fn default() -> Self {
        GrokDriver::new()
    }
}

/// The name the daemon knows a Grok call by, from the call's ACP `kind` (the tool's own name where the kind says nothing), so that a turn that ran
/// something counts as one that may have changed the computer (N-306).
fn tool_name(call: &Value) -> Option<String> {
    let own = call["toolName"].as_str().or_else(|| call["title"].as_str());
    Some(match call["kind"].as_str() {
        Some("execute") => "Bash".to_string(),
        Some("edit") | Some("delete") | Some("move") => "Edit".to_string(),
        Some("read") | Some("search") => "Read".to_string(),
        Some("fetch") => "WebFetch".to_string(),
        _ => own?.to_string(),
    })
}

impl CliDriver for GrokDriver {
    fn name(&self) -> &'static str {
        "Grok Build"
    }

    fn binary(&self) -> &'static str {
        "grok"
    }

    fn args(&self, req: &RunRequest, provider_session: Option<&str>) -> Vec<String> {
        let mut args: Vec<String> = ["--output-format", "streaming-json", "--no-auto-update", "--always-approve", "--prompt-file", "/dev/stdin"]
            .iter()
            .map(|s| s.to_string())
            .collect();
        if req.authority == Authority::Supervised {
            args.extend(["--sandbox".to_string(), "workspace".to_string()]);
        }
        if let Some(model) = req.model.as_deref().filter(|m| !m.is_empty()) {
            args.extend(["--model".to_string(), model.to_string()]);
        }
        if let (true, Some(id)) = (req.resume, provider_session) {
            args.extend(["--resume".to_string(), id.to_string()]);
        }
        args
    }

    fn parse_line(&self, line: &str) -> Parsed {
        let Ok(v) = serde_json::from_str::<Value>(line) else {
            return Parsed::default();
        };
        match v["type"].as_str() {
            Some("text") => match v["data"].as_str() {
                Some(chunk) if !chunk.is_empty() => Parsed::events(vec![RunEvent::Text(chunk.to_string())]),
                _ => Parsed::default(),
            },
            Some("tool_call") => Parsed::events(tool_name(&v).map(RunEvent::ToolUse).into_iter().collect()),
            Some("usage") => {
                let u = &v["usage"];
                let n = |k: &str| u[k].as_u64().unwrap_or(0);
                Parsed::events(vec![RunEvent::Tokens(TokenUse {
                    model: None,
                    input: n("input_tokens"),
                    output: n("output_tokens"),
                    cache_read: n("cache_read_input_tokens"),
                    cache_creation: n("cache_creation_input_tokens"),
                    cost_usd: 0.0,
                })])
            }
            Some("end") => Parsed::session(v["sessionId"].as_str().unwrap_or_default()),
            Some("error") => {
                let mut said = String::from("Grok Build could not finish: ");
                said.push_str(v["message"].as_str().unwrap_or("the turn failed"));
                Parsed::events(vec![RunEvent::Error(said)])
            }
            _ => Parsed::default(),
        }
    }

    fn signed_out(&self, exit_code: Option<i32>, stderr: &str) -> bool {
        // exit 1 covers authentication, network and runtime failures; the signed-out words are not documented, so the two likely ones are matched
        let said = stderr.to_lowercase();
        exit_code == Some(1) && (said.contains("not signed in") || said.contains("authentication"))
    }
}
