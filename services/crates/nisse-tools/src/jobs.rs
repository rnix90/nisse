// SPDX-License-Identifier: GPL-2.0-or-later
//! Quiet jobs (N-701): the AI makes its own scheduled work as systemd user timers (crate nisse-jobs), lists it, runs a job now
//! and removes one. A job's command runs later with nobody asked, so the guard judges create_job by its command, once, when
//! the job is made (nisse-guard reads [`CREATE`]); the others change nothing outside the jobs themselves.

use nisse_jobs::{Job, Paths};
use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::text;

/// The name of the tool that makes a job; the guard classifies its command.
pub const CREATE: &str = "create_job";

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Create), Box::new(List), Box::new(RunNow), Box::new(Remove)]
}

fn name_only() -> Value {
    json!({"type": "object", "properties": {"name": {"type": "string"}}, "required": ["name"]})
}

struct Create;
impl Tool for Create {
    fn name(&self) -> &'static str {
        CREATE
    }
    fn description(&self) -> &'static str {
        "Makes a quiet job: a shell command that runs on a schedule as the person (a systemd calendar spec such as daily, \
         weekly or Mon *-*-* 09:00). It says nothing when it works; a failure is shown in the panel. Name: up to 40 lowercase \
         letters, digits and dashes. Purpose: one sentence the person reads in the panel's job list."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "name": {"type": "string"}, "purpose": {"type": "string"}, "schedule": {"type": "string"}, "command": {"type": "string"}
        }, "required": ["name", "purpose", "schedule", "command"]})
    }
    fn undo(&self) -> &'static str {
        "remove_job stops and deletes it (or the person's Stop button in the panel)."
    }
    fn guard(&self, _input: &Value) -> Guard {
        // the guard judges the command itself (see the module note); declared free here
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let job = Job {
            name: text(input, "name")?.to_string(),
            purpose: text(input, "purpose")?.to_string(),
            schedule: text(input, "schedule")?.to_string(),
            command: text(input, "command")?.to_string(),
            session: std::env::var("NISSE_SESSION").ok().filter(|s| !s.is_empty()),
            created: nisse_audit::now_rfc3339(),
        };
        nisse_jobs::create(&Paths::from_env(), &job, run)?;
        Ok(json!({ "created": job.name }))
    }
}

struct List;
impl Tool for List {
    fn name(&self) -> &'static str {
        "list_jobs"
    }
    fn description(&self) -> &'static str {
        "Lists the quiet jobs: each one's name, purpose, schedule, command, the session that made it and its last result."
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
    fn call(&self, _input: &Value, _run: &mut dyn Runner) -> Result<Value, String> {
        Ok(json!({ "jobs": nisse_jobs::list(&Paths::from_env()) }))
    }
}

struct RunNow;
impl Tool for RunNow {
    fn name(&self) -> &'static str {
        "run_job"
    }
    fn description(&self) -> &'static str {
        "Runs a quiet job once now, in the background, the way its timer would; list_jobs shows the result when it is done."
    }
    fn schema(&self) -> Value {
        name_only()
    }
    fn undo(&self) -> &'static str {
        "What the job's command did is undone the way that command's work is (the job was judged when it was made)."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let name = text(input, "name")?;
        nisse_jobs::start(&Paths::from_env(), name, run)?;
        Ok(json!({ "started": name }))
    }
}

struct Remove;
impl Tool for Remove {
    fn name(&self) -> &'static str {
        "remove_job"
    }
    fn description(&self) -> &'static str {
        "Stops a quiet job's timer and deletes the job, its log and its last result."
    }
    fn schema(&self) -> Value {
        name_only()
    }
    fn undo(&self) -> &'static str {
        "create_job makes it again."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let name = text(input, "name")?;
        nisse_jobs::remove(&Paths::from_env(), name, run)?;
        Ok(json!({ "removed": name }))
    }
}
