// SPDX-License-Identifier: GPL-2.0-or-later
//! Quiet jobs (N-701): the AI's own scheduled work, as systemd user timers. A job is a registry file (name, purpose, schedule,
//! command, owning session), a timer and a service; the service runs `nisse-jobs run NAME`, which runs the command, keeps a
//! bounded log and the last result, and writes an audit record. Nothing is said on success (N-702 raises the failures).

use std::fs;
use std::io::Write as _;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use nisse_mcp_core::Runner;
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

/// Where jobs live. [`Paths::from_env`] for a real machine, [`Paths::under`] for tests.
pub struct Paths {
    /// One JSON file a job.
    pub registry: PathBuf,
    /// The systemd user units.
    pub units: PathBuf,
    /// The last results and the logs.
    pub state: PathBuf,
    /// The audit log the run records go to.
    pub audit: PathBuf,
    /// The daemon's kill switch state (killswitch.json): while it is on, no job runs (review of Milestone 2, finding 6).
    pub killswitch: PathBuf,
}

impl Paths {
    pub fn under(root: &Path) -> Paths {
        Paths {
            registry: root.join("registry"),
            units: root.join("units"),
            state: root.join("state"),
            audit: root.join("audit.jsonl"),
            killswitch: root.join("killswitch.json"),
        }
    }

    /// `$XDG_CONFIG_HOME/nisse/jobs`, `$XDG_CONFIG_HOME/systemd/user`, `$XDG_STATE_HOME/nisse/jobs` and the audit log.
    /// `NISSE_JOBS_ROOT` (tests only) puts all four under one folder.
    pub fn from_env() -> Paths {
        if let Some(root) = std::env::var_os("NISSE_JOBS_ROOT") {
            return Paths::under(Path::new(&root));
        }
        let home = PathBuf::from(std::env::var("HOME").unwrap_or_default());
        let config = std::env::var("XDG_CONFIG_HOME").map(PathBuf::from).unwrap_or_else(|_| home.join(".config"));
        let state = std::env::var("XDG_STATE_HOME").map(PathBuf::from).unwrap_or_else(|_| home.join(".local/state"));
        Paths {
            registry: config.join("nisse/jobs"),
            units: config.join("systemd/user"),
            state: state.join("nisse/jobs"),
            audit: nisse_audit::default_log_path(),
            // beside the daemon's sessions file (nisse-daemon's state_path_from)
            killswitch: match std::env::var("NISSE_STATE").ok().filter(|s| !s.is_empty()) {
                Some(sessions) => PathBuf::from(sessions).with_file_name("killswitch.json"),
                None => state.join("nisse/killswitch.json"),
            },
        }
    }
}

#[derive(Debug, Clone, Serialize, Deserialize)]
pub struct Job {
    pub name: String,
    /// One line on what it is for, shown in the panel.
    pub purpose: String,
    /// A systemd calendar spec ("daily", "Mon *-*-* 09:00").
    pub schedule: String,
    /// A shell command, run with `sh -c` as the person.
    pub command: String,
    /// The Claude session that made it.
    pub session: Option<String>,
    pub created: String,
}

/// The log is cut to its newest half when it grows past this.
pub const LOG_LIMIT: u64 = 256 * 1024;
/// How much of a run's output the last result keeps.
const TAIL: usize = 2000;
/// What a unit's ExecStart runs.
const EXE: &str = "/usr/bin/nisse-jobs";

/// A job name: 1 to 40 of a-z, 0-9 and '-', not starting with '-'. It is part of a unit name and a file name.
pub fn valid_name(name: &str) -> Result<(), String> {
    let ok = !name.is_empty()
        && name.len() <= 40
        && !name.starts_with('-')
        && name.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-');
    if ok {
        Ok(())
    } else {
        Err(format!("{name:?} is not a job name: use up to 40 lowercase letters, digits and dashes."))
    }
}

fn unit_name(name: &str) -> String {
    format!("nisse-job-{name}")
}

/// One line, no control characters: what goes into a unit's Description.
fn one_line(text: &str) -> String {
    text.chars().map(|c| if c.is_control() { ' ' } else { c }).collect()
}

fn service_unit(job: &Job) -> String {
    format!(
        "# Made by nisse for the AI's job {name:?}; remove it with nisse-jobs remove {name}.\n[Unit]\nDescription=nisse job: {purpose}\n\n\
         [Service]\nType=oneshot\nExecStart={EXE} run {name}\n",
        name = job.name,
        purpose = one_line(&job.purpose),
    )
}

fn timer_unit(job: &Job) -> String {
    format!(
        "[Unit]\nDescription=nisse job timer: {purpose}\n\n[Timer]\nOnCalendar={schedule}\nPersistent=true\n\n[Install]\nWantedBy=timers.target\n",
        purpose = one_line(&job.purpose),
        schedule = one_line(&job.schedule),
    )
}

fn ctl(run: &mut dyn Runner, args: &[&str]) -> Result<(), String> {
    let mut argv = vec!["systemctl".to_string(), "--user".to_string()];
    argv.extend(args.iter().map(|a| a.to_string()));
    let out = run.run(&argv, None)?;
    if out.status == 0 {
        Ok(())
    } else {
        Err(format!("systemctl --user {} failed: {}", args.join(" "), out.stderr.trim()))
    }
}

fn registry_file(paths: &Paths, name: &str) -> PathBuf {
    paths.registry.join(format!("{name}.json"))
}

fn read_job(paths: &Paths, name: &str) -> Result<Job, String> {
    valid_name(name)?;
    let text = fs::read_to_string(registry_file(paths, name)).map_err(|_| format!("There is no job called {name}."))?;
    serde_json::from_str(&text).map_err(|e| format!("The job {name} is damaged ({e})."))
}

/// Registers `job`, writes its units and starts its timer. Everything is checked before anything is written.
pub fn create(paths: &Paths, job: &Job, run: &mut dyn Runner) -> Result<(), String> {
    valid_name(&job.name)?;
    if job.command.trim().is_empty() {
        return Err("A job needs a command.".into());
    }
    if job.schedule.trim().is_empty() || job.schedule.contains('\n') {
        return Err("A job needs a schedule (a systemd calendar spec such as daily).".into());
    }
    if registry_file(paths, &job.name).exists() {
        return Err(format!("There is already a job called {}.", job.name));
    }
    // "--" first, so a schedule such as -h is judged as a schedule and not taken as an option (review N-812d)
    let check = run.run(&["systemd-analyze".into(), "calendar".into(), "--".into(), job.schedule.clone()], None)?;
    if check.status != 0 {
        return Err(format!("{:?} is not a schedule systemd understands: {}", job.schedule, check.stderr.trim()));
    }
    let write = |dir: &Path, file: String, text: String| -> Result<(), String> {
        fs::create_dir_all(dir).map_err(|e| format!("could not make {}: {e}", dir.display()))?;
        fs::write(dir.join(&file), text).map_err(|e| format!("could not write {file}: {e}"))
    };
    let unit = unit_name(&job.name);
    write(&paths.units, format!("{unit}.service"), service_unit(job))?;
    write(&paths.units, format!("{unit}.timer"), timer_unit(job))?;
    write(&paths.registry, format!("{}.json", job.name), serde_json::to_string_pretty(job).map_err(|e| e.to_string())?)?;
    ctl(run, &["daemon-reload"])?;
    ctl(run, &["enable", "--now", &format!("{unit}.timer")])
}

/// Every job, sorted by name, each with its last result (`last`, null before the first run).
pub fn list(paths: &Paths) -> Vec<Value> {
    let mut names: Vec<String> = fs::read_dir(&paths.registry)
        .map(|dir| {
            dir.filter_map(Result::ok)
                .filter_map(|e| e.file_name().to_str()?.strip_suffix(".json").map(String::from))
                .collect()
        })
        .unwrap_or_default();
    names.sort();
    names
        .iter()
        .filter_map(|name| {
            let job = read_job(paths, name).ok()?;
            let last = fs::read_to_string(paths.state.join(format!("{name}.last.json")))
                .ok()
                .and_then(|t| serde_json::from_str::<Value>(&t).ok())
                .unwrap_or(Value::Null);
            let mut v = serde_json::to_value(job).ok()?;
            v["last"] = last;
            Some(v)
        })
        .collect()
}

/// Stops the job's timer and deletes the job (its log and last result too).
pub fn remove(paths: &Paths, name: &str, run: &mut dyn Runner) -> Result<(), String> {
    read_job(paths, name)?;
    let unit = unit_name(name);
    ctl(run, &["disable", "--now", &format!("{unit}.timer")])?;
    for file in [
        paths.units.join(format!("{unit}.timer")),
        paths.units.join(format!("{unit}.service")),
        paths.state.join(format!("{name}.last.json")),
        paths.state.join(format!("{name}.log")),
        registry_file(paths, name),
    ] {
        let _ = fs::remove_file(file);
    }
    ctl(run, &["daemon-reload"])
}

/// Runs the job once, now, in the background through its service (so it runs as the timer would run it).
pub fn start(paths: &Paths, name: &str, run: &mut dyn Runner) -> Result<(), String> {
    read_job(paths, name)?;
    ctl(run, &["start", "--no-block", &format!("{}.service", unit_name(name))])
}

/// Runs the job's command (what the service does). Keeps the output in the bounded log, writes the last result and an audit
/// record, and returns the command's exit status.
/// Whether the kill switch is on (its file says engaged). A file that cannot be read counts as on, as the daemon does.
fn stopped(paths: &Paths) -> bool {
    match fs::read_to_string(&paths.killswitch) {
        Ok(text) => serde_json::from_str::<Value>(&text).map(|v| v["engaged"] != json!(false)).unwrap_or(true),
        Err(e) => e.kind() != std::io::ErrorKind::NotFound,
    }
}

pub fn run(paths: &Paths, name: &str, now: &str) -> Result<i32, String> {
    let job = read_job(paths, name)?;
    if stopped(paths) {
        // the kill switch stops all AI activity: recorded, not run
        fs::create_dir_all(&paths.state).map_err(|e| format!("could not make {}: {e}", paths.state.display()))?;
        let last = json!({ "result": "stopped", "exit": 0, "finished": now, "tail": "The kill switch is on, so the job did not run." });
        fs::write(paths.state.join(format!("{name}.last.json")), last.to_string())
            .map_err(|e| format!("could not write the job's last result: {e}"))?;
        return Ok(0);
    }
    let out = Command::new("sh")
        .arg("-c")
        .arg(&job.command)
        .stdin(Stdio::null())
        .output()
        .map_err(|e| format!("could not start the job {name}: {e}"))?;
    let exit = out.status.code().unwrap_or(-1);
    let mut text = String::from_utf8_lossy(&out.stdout).into_owned();
    text.push_str(&String::from_utf8_lossy(&out.stderr));
    let result = if exit == 0 { "ok" } else { "failed" };

    fs::create_dir_all(&paths.state).map_err(|e| format!("could not make {}: {e}", paths.state.display()))?;
    let log = paths.state.join(format!("{name}.log"));
    append_bounded(&log, &format!("--- {now} exit {exit}\n{text}"))?;
    let start = text.len().saturating_sub(TAIL);
    let start = (start..=text.len()).find(|&i| text.is_char_boundary(i)).unwrap_or(text.len());
    let last = json!({ "result": result, "exit": exit, "finished": now, "tail": &text[start..] });
    fs::write(paths.state.join(format!("{name}.last.json")), last.to_string())
        .map_err(|e| format!("could not write the job's last result: {e}"))?;

    let record = nisse_audit::AuditRecord {
        changed: None,
        ts: now.to_string(),
        session: job.session.clone(),
        actor: "job".into(),
        kind: "job".into(),
        source: None,
        detail: json!({ "job": name, "command": job.command, "result": result, "exit": exit }),
    };
    if let Ok(audit) = nisse_audit::AuditLog::open(&paths.audit) {
        let _ = audit.append(&record);
    }
    Ok(exit)
}

/// Appends `text` to the log; past [`LOG_LIMIT`] the log keeps only its newest half (from a line start).
fn append_bounded(log: &Path, text: &str) -> Result<(), String> {
    let mut file = fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(log)
        .map_err(|e| format!("could not open the job's log: {e}"))?;
    file.write_all(text.as_bytes()).map_err(|e| format!("could not write the job's log: {e}"))?;
    drop(file);
    let size = fs::metadata(log).map(|m| m.len()).unwrap_or(0);
    if size > LOG_LIMIT {
        let all = fs::read(log).map_err(|e| e.to_string())?;
        let keep_from = all.len() - (LOG_LIMIT / 2) as usize;
        let start = all[keep_from..].iter().position(|&b| b == b'\n').map(|i| keep_from + i + 1).unwrap_or(keep_from);
        fs::write(log, &all[start..]).map_err(|e| e.to_string())?;
    }
    Ok(())
}
