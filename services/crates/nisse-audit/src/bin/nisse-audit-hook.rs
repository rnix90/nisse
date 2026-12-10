// SPDX-License-Identifier: GPL-2.0-or-later
//! Claude Code hook: reads the hook payload on stdin and appends it to the audit log. Never prints, never decides,
//! and always exits 0, so a logging problem can never block or slow the agent.
//!
//! Two uses, one binary:
//! - no argument: the daemon's own hook (`--settings` on a daemon session); records `source: daemon`.
//! - `--managed`: the machine-wide hook from `/etc/claude-code/managed-settings.json`; records `source: terminal`
//!   and does nothing for the daemon's own session, the one `NISSE_SESSION` names (the daemon's own hook already
//!   records it). Everything the daemon's CLI starts inherits that variable, so a nested `claude -p` carries it too,
//!   but with a session id of its own: that one is recorded (N-812c). A payload that names no session cannot be told
//!   from the daemon's own, and stands aside as before.

use std::io::Read;

fn main() {
    let managed = std::env::args().skip(1).any(|a| a == "--managed");
    let mut input = String::new();
    let _ = std::io::stdin().read_to_string(&mut input);
    if managed {
        if let Some(daemon) = std::env::var("NISSE_SESSION").ok().filter(|v| !v.is_empty()) {
            let session = serde_json::from_str::<serde_json::Value>(&input)
                .ok()
                .and_then(|payload| payload["session_id"].as_str().map(String::from));
            if session.is_none_or(|s| s == daemon) {
                return;
            }
        }
    }
    let source = if managed { "terminal" } else { "daemon" };
    let record = nisse_audit::record_from_hook_for(&input, &nisse_audit::now_rfc3339(), source);
    if let Ok(log) = nisse_audit::AuditLog::open(nisse_audit::default_log_path()) {
        let _ = log.append(&record);
    }
}
