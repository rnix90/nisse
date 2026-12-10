// SPDX-License-Identifier: GPL-2.0-or-later
//! Services (N-604): list them, and start, stop, restart, enable, disable, mask or unmask one, system-wide (through sudo) or the
//! person's own (systemctl --user). Ruling on the protected list: stopping, restarting, disabling or masking a unit that nisse
//! or the session depends on is held for approval; starting, enabling and unmasking are not, except a target that shuts the
//! computer down or leaves the session. Every change in the person's own scope is held (review N-812d).

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{ok, plain, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(List), Box::new(Change)]
}

const ACTIONS: &[&str] = &["start", "stop", "restart", "enable", "disable", "mask", "unmask"];
/// Actions that take something away.
const TAKING: &[&str] = &["stop", "restart", "disable", "mask"];
/// What nisse or the session depends on (prefixes match a family: snapper-timeline.timer, snapper-cleanup.timer).
const PROTECTED: &[&str] = &[
    "nisse-",
    "snapper",
    "NetworkManager",
    "systemd-logind",
    "plasmalogin",
    "dbus",
    "polkit",
    "systemd-journald",
    "plasma-",
    // the session itself (second review of Milestone 2, M6)
    "display-manager",
    "sddm",
    "user@",
    "user-runtime-dir@",
    "systemd-user-sessions",
    "systemd-logind",
];

fn protected(unit: &str) -> bool {
    PROTECTED.iter().any(|p| unit.starts_with(p))
}

/// Targets that, started, shut the computer down or leave the session (review N-812d).
const LEAVING: &[&str] = &[
    "poweroff.target",
    "reboot.target",
    "halt.target",
    "kexec.target",
    "soft-reboot.target",
    "shutdown.target",
    "exit.target",
    "rescue.target",
    "emergency.target",
    "ctrl-alt-del.target",
    "runlevel0.target",
    "runlevel1.target",
    "runlevel6.target",
];
/// Targets that, stopped, take every service that needs them with them, nisse's and the session's included (review N-812d).
const FOUNDATIONS: &[&str] = &[
    "sysinit.target",
    "basic.target",
    "local-fs.target",
    "sockets.target",
    "timers.target",
    "paths.target",
    "multi-user.target",
    "graphical.target",
    "default.target",
    "network.target",
];

struct List;
impl Tool for List {
    fn name(&self) -> &'static str {
        "list_services"
    }
    fn description(&self) -> &'static str {
        "Lists the system's services with their state (or the person's own with scope user)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"scope": {"type": "string", "enum": ["system", "user"]}}})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let mut argv = strings(&["systemctl"]);
        if input["scope"].as_str() == Some("user") {
            argv.push("--user".into());
        }
        let base = argv.clone();
        argv.extend(strings(&["list-units", "--type=service", "--all", "--no-pager", "--output=json"]));
        let out = ok("systemctl list-units", run.run(&argv, None)?)?;
        let services: Value = serde_json::from_str(out.stdout.trim()).map_err(|e| format!("systemctl's list was not JSON: {e}"))?;
        // a service never started is not loaded, so whether it starts at boot comes from the unit files
        let mut files = base;
        files.extend(strings(&["list-unit-files", "--type=service", "--no-pager", "--output=json"]));
        let out = ok("systemctl list-unit-files", run.run(&files, None)?)?;
        let unit_files: Value = serde_json::from_str(out.stdout.trim()).map_err(|e| format!("systemctl's list was not JSON: {e}"))?;
        Ok(json!({ "services": services, "unit_files": unit_files }))
    }
}

struct Change;
impl Tool for Change {
    fn name(&self) -> &'static str {
        "change_service"
    }
    fn description(&self) -> &'static str {
        "Starts, stops, restarts, enables, disables, masks or unmasks one service. Stopping something nisse or the session \
         depends on, starting a shutdown, and any change to the person's own services ask the person first."
    }
    fn schema(&self) -> Value {
        json!({
            "type": "object",
            "properties": {
                "unit": {"type": "string", "description": "The unit, for example sshd.service."},
                "action": {"type": "string", "enum": ACTIONS},
                "scope": {"type": "string", "enum": ["system", "user"]}
            },
            "required": ["unit", "action"]
        })
    }
    fn undo(&self) -> &'static str {
        "The opposite action (start for stop, enable for disable, unmask for mask); the turn's snapshot covers the unit files."
    }
    fn guard(&self, input: &Value) -> Guard {
        let unit = input["unit"].as_str().unwrap_or("");
        let action = input["action"].as_str().unwrap_or("");
        if input["scope"].as_str() == Some("user") && ACTIONS.contains(&action) {
            // review N-812d: a unit of the person's own can run any command outside the AI's watch (written with write_file, then
            // started), out of reach of the kill switch; the shell holds every changing `systemctl --user` for the same reason
            return Guard::Held {
                class: "protected",
                reason: format!("would {action} the person's own {unit}, which runs outside nisse's watch"),
            };
        }
        if (TAKING.contains(&action) && (protected(unit) || FOUNDATIONS.contains(&unit)))
            || (["start", "restart", "enable"].contains(&action) && LEAVING.contains(&unit))
        {
            Guard::Held { class: "protected", reason: format!("would {action} {unit}, which nisse or the session depends on") }
        } else {
            Guard::Free
        }
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let unit = text(input, "unit")?;
        let action = text(input, "action")?;
        if !ACTIONS.contains(&action) {
            return Err(format!("{action:?} is not one of: {}.", ACTIONS.join(", ")));
        }
        if !plain(unit) {
            return Err(format!("{unit:?} is not a unit name."));
        }
        let mut argv = if input["scope"].as_str() == Some("user") {
            strings(&["systemctl", "--user"])
        } else {
            strings(&["sudo", "systemctl"])
        };
        argv.extend([action.to_string(), "--".into(), unit.to_string()]);
        ok(&format!("systemctl {action}"), run.run(&argv, None)?)?;
        Ok(json!({ "unit": unit, "done": action }))
    }
}
