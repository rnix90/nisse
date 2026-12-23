// SPDX-License-Identifier: GPL-2.0-or-later
//! The logic of the PreToolUse guardrail hook: classify the call; for a guarded one file an approval with the daemon,
//! wait for the answer and print allow or deny for Claude Code. The talking to the daemon is behind [`Approver`] so
//! it can be tested; the binary supplies the D-Bus one.

use std::time::Duration;

use serde_json::{json, Value};

use crate::{classify, Context, Verdict};

/// What happened to an approval.
#[derive(Debug, Clone, PartialEq)]
pub enum Outcome {
    Approved {
        by: String,
    },
    Denied {
        by: String,
        reason: String,
    },
    /// Nobody answered in time (or the daemon stopped the turn).
    Expired,
}

/// The daemon's approvals queue, seen from the hook.
pub trait Approver {
    /// Files an approval and returns its id.
    fn request(
        &self,
        session: &str,
        asked_by: &str,
        tool: &str,
        summary: &str,
        detail: &Value,
    ) -> Result<String, String>;
    /// Waits for the decision, for at most `max`.
    fn wait(&self, id: &str, max: Duration) -> Result<Outcome, String>;
}

/// Who the approvals filed by this hook say asked.
pub const ASKED_BY: &str = "guardrail";

/// Runs the hook for one payload (the JSON Claude Code writes on the hook's stdin). Returns the line to print, or
/// None to print nothing (the call is free, or the payload is not one this hook understands).
pub fn run(payload: &str, approver: &dyn Approver, cx: &Context, max_wait: Duration) -> Option<String> {
    run_confined(payload, approver, cx, max_wait, None)
}

/// `run`, for a session that may write only inside `confine` (a "Change This" request, N-940): reading tools pass to the usual rules, writing tools must name a path
/// inside the folder, and every other tool is denied outright. A denial is final; it is never filed as an approval.
pub fn run_confined(payload: &str, approver: &dyn Approver, cx: &Context, max_wait: Duration, confine: Option<&str>) -> Option<String> {
    let call = read(payload)?;
    let (tool, input, session, style) = (call.tool.as_str(), call.input, call.session.as_str(), call.style);
    if let Some(folder) = confine {
        if let Some(why) = crate::confined(tool, &input, cx, folder) {
            return Some(deny(style, &why));
        }
    }

    let Verdict::Guarded { category, reason } = classify(tool, &input, cx) else {
        return None;
    };
    let summary = summary(tool, &reason, &input);
    let detail = json!({
        "category": category.as_str(),
        "reason": reason,
        "tool_input": input,
        "cwd": call.cwd,
    });

    let id = match approver.request(session, ASKED_BY, tool, &summary, &detail) {
        Ok(id) => id,
        Err(e) => {
            return Some(deny(style, &format!(
                "nisse could not reach the approvals service, so this action was blocked ({e})."
            )))
        }
    };
    Some(match approver.wait(&id, max_wait) {
        Ok(Outcome::Approved { by }) => allow(style, &format!("approved by {by}")),
        Ok(Outcome::Denied { by, reason }) => deny(style, &format!("denied by {by}: {reason}")),
        Ok(Outcome::Expired) => deny(style, "no one answered in time, so nisse did not allow it"),
        Err(e) => deny(style, &format!(
            "nisse could not reach the approvals service, so this action was blocked ({e})."
        )),
    })
}

/// The payload with its `session_id` replaced by nisse's own session id. A provider CLI writes ITS thread id there (Codex's), and the approval the
/// person sees has to belong to the nisse session it was asked in.
pub fn in_session(payload: &str, session: &str) -> String {
    match serde_json::from_str::<Value>(payload) {
        Ok(Value::Object(mut map)) => {
            // Grok Build calls it `sessionId`, Antigravity `conversationId`; the others `session_id`
            let key = if map.contains_key("toolCall") {
                "conversationId"
            } else if map.contains_key("toolName") {
                "sessionId"
            } else {
                "session_id"
            };
            map.insert(key.to_string(), Value::String(session.to_string()));
            Value::Object(map).to_string()
        }
        _ => payload.to_string(),
    }
}

/// "Bash: git push origin main (git push sends commits ...)", cut to 200 characters.
fn summary(tool: &str, reason: &str, input: &Value) -> String {
    let main = ["command", "file_path", "url"]
        .iter()
        .find_map(|k| input.get(k).and_then(Value::as_str))
        .map(|s| s.split_whitespace().collect::<Vec<_>>().join(" "))
        .unwrap_or_default();
    let text = if main.is_empty() {
        format!("{tool}: {reason}")
    } else {
        format!("{tool}: {main} ({reason})")
    };
    ascii_line(&text, 200)
}

/// One line, ASCII only, at most `max` characters.
fn ascii_line(text: &str, max: usize) -> String {
    text.chars()
        .map(|c| if c.is_ascii() && !c.is_control() { c } else { ' ' })
        .take(max)
        .collect()
}

/// Which CLI wrote the payload, and so which words it reads an answer in.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum Style {
    /// Claude Code and Codex: `hookSpecificOutput.permissionDecision`.
    Claude,
    /// Grok Build (N-921e). Its documentation says it reads the Claude Code form as its canonical one.
    Grok,
    /// Antigravity (N-921d): `{"decision": ..., "reason": ...}`, printed with exit code 0.
    Antigravity,
}

/// One tool call, whichever CLI made it, in the words nisse's classifier knows.
pub struct Call {
    pub tool: String,
    pub input: Value,
    pub session: String,
    pub cwd: Value,
    pub style: Style,
}

/// The first of `keys` that `args` holds as text.
fn first_text<'a>(args: &'a Value, keys: &[&str]) -> Option<&'a str> {
    keys.iter().find_map(|k| args.get(k).and_then(Value::as_str))
}

/// Reads a hook payload from Claude Code, Codex, Grok Build or Antigravity. Grok's and Antigravity's shapes are from their documentation and have never
/// been seen from a running CLI (docs/providers.md): the tool names below are the ones the documentation shows, and a name not known here passes through
/// as it is, which the classifier treats as a free call.
pub fn read(payload: &str) -> Option<Call> {
    let v: Value = serde_json::from_str(payload).ok()?;
    let text = |k: &str| v.get(k).and_then(Value::as_str).unwrap_or("").to_string();
    if let Some(call) = v.get("toolCall").filter(|c| c.is_object()) {
        let name = call.get("name")?.as_str()?;
        let args = call.get("args").cloned().unwrap_or(Value::Null);
        let (tool, input) = match name {
            "run_command" => ("Bash", json!({ "command": first_text(&args, &["CommandLine", "command"]).unwrap_or_default() })),
            "write_to_file" => {
                let path = first_text(&args, &["TargetFile", "AbsolutePath", "FilePath", "file_path", "path"]).unwrap_or_default();
                ("Write", json!({ "file_path": path }))
            }
            "view_file" | "read_file" => {
                let path = first_text(&args, &["AbsolutePath", "TargetFile", "FilePath", "file_path", "path"]).unwrap_or_default();
                ("Read", json!({ "file_path": path }))
            }
            other => (other, args),
        };
        return Some(Call { tool: tool.to_string(), input, session: text("conversationId"), cwd: v.get("cwd").cloned().unwrap_or(Value::Null), style: Style::Antigravity });
    }
    if let Some(name) = v.get("toolName").and_then(Value::as_str) {
        let input = v.get("toolInput").cloned().unwrap_or(Value::Null);
        let tool = match name {
            "run_terminal_command" | "run_terminal_cmd" => "Bash",
            other => other,
        };
        return Some(Call { tool: tool.to_string(), input, session: text("sessionId"), cwd: v.get("cwd").cloned().unwrap_or(Value::Null), style: Style::Grok });
    }
    let tool = v.get("tool_name")?.as_str()?.to_string();
    Some(Call {
        tool,
        input: v.get("tool_input").cloned().unwrap_or(Value::Null),
        session: text("session_id"),
        cwd: v.get("cwd").cloned().unwrap_or(Value::Null),
        style: Style::Claude,
    })
}

fn decision(style: Style, what: &str, reason: &str) -> String {
    match style {
        Style::Claude | Style::Grok => json!({
            "hookSpecificOutput": {
                "hookEventName": "PreToolUse",
                "permissionDecision": what,
                "permissionDecisionReason": ascii_line(reason, 400),
            }
        })
        .to_string(),
        Style::Antigravity => json!({ "decision": what, "reason": ascii_line(reason, 400) }).to_string(),
    }
}

fn allow(style: Style, reason: &str) -> String {
    decision(style, "allow", reason)
}

fn deny(style: Style, reason: &str) -> String {
    decision(style, "deny", reason)
}
