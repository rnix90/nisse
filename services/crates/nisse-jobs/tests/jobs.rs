// SPDX-License-Identifier: GPL-2.0-or-later
//! N-701: quiet jobs: made, listed, run and removed; the systemd calls go through a fake runner, the job's own command runs.

use std::fs;
use std::path::PathBuf;

use nisse_jobs::{create, list, remove, run, Job, Paths};
use nisse_mcp_core::{FakeRunner, Runner};

fn place(test: &str) -> Paths {
    let root = std::env::temp_dir().join(format!("nisse-jobs-test-{test}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&root);
    Paths::under(&root)
}

fn job(name: &str, command: &str) -> Job {
    Job {
        name: name.into(),
        purpose: "Back up the notes folder.".into(),
        schedule: "daily".into(),
        command: command.into(),
        session: Some("s1".into()),
        created: "2026-12-09T10:00:00Z".into(),
    }
}

fn systemd() -> FakeRunner {
    let mut fake = FakeRunner::default();
    fake.answer("systemd-analyze calendar", 0, "", "");
    fake.answer("systemctl --user", 0, "", "");
    fake
}

fn unit(paths: &Paths, file: &str) -> String {
    fs::read_to_string(paths.units.join(file)).unwrap_or_default()
}

#[test]
fn a_job_is_registered_its_units_written_and_its_timer_started() {
    let paths = place("create");
    let mut fake = systemd();
    create(&paths, &job("backup-notes", "rsync -a ~/Notes /run/media/x/"), &mut fake).unwrap();
    let saved: serde_json::Value =
        serde_json::from_str(&fs::read_to_string(paths.registry.join("backup-notes.json")).unwrap()).unwrap();
    assert_eq!(saved["purpose"], "Back up the notes folder.");
    assert_eq!(saved["session"], "s1");
    assert!(unit(&paths, "nisse-job-backup-notes.service").contains("ExecStart=/usr/bin/nisse-jobs run backup-notes"));
    let timer = unit(&paths, "nisse-job-backup-notes.timer");
    assert!(timer.contains("OnCalendar=daily") && timer.contains("Persistent=true"), "{timer}");
    assert_eq!(
        fake.ran(),
        [
            // review N-812d (S20): "--" first, so a schedule such as -h is judged as a schedule, not taken as an option
            "systemd-analyze calendar -- daily",
            "systemctl --user daemon-reload",
            "systemctl --user enable --now nisse-job-backup-notes.timer"
        ]
    );
}

#[test]
fn a_bad_name_or_schedule_is_refused_before_anything_is_written() {
    let paths = place("refuse");
    for name in ["../x", "", "Has Space", "UPPER", &"a".repeat(41)] {
        assert!(create(&paths, &job(name, "true"), &mut systemd()).is_err(), "{name:?} was taken");
    }
    let mut fake = FakeRunner::default();
    fake.answer("systemd-analyze calendar", 1, "", "Failed to parse calendar specification");
    let mut bad = job("ok-name", "true");
    bad.schedule = "every tuesday-ish".into();
    let err = create(&paths, &bad, &mut fake).unwrap_err();
    assert!(err.contains("every tuesday-ish"), "{err}");
    assert!(!paths.registry.join("ok-name.json").exists());
    assert!(!fake.ran().iter().any(|l| l.starts_with("systemctl")));
    let mut empty = job("no-command", "  ");
    empty.command = "  ".into();
    assert!(create(&paths, &empty, &mut systemd()).is_err());
}

#[test]
fn a_job_of_the_same_name_is_not_overwritten() {
    let paths = place("twice");
    create(&paths, &job("tidy", "true"), &mut systemd()).unwrap();
    let err = create(&paths, &job("tidy", "false"), &mut systemd()).unwrap_err();
    assert!(err.contains("already"), "{err}");
}

#[test]
fn a_newline_in_the_purpose_cannot_add_lines_to_a_unit() {
    let paths = place("newline");
    let mut j = job("tidy", "true");
    j.purpose = "Tidy.\nExecStartPre=/bin/evil".into();
    create(&paths, &j, &mut systemd()).unwrap();
    let service = unit(&paths, "nisse-job-tidy.service");
    assert!(!service.lines().any(|l| l.starts_with("ExecStartPre")), "{service}");
}

#[test]
fn a_run_that_works_is_recorded_quietly() {
    let paths = place("ok");
    create(&paths, &job("hello", "echo hello-from-job"), &mut systemd()).unwrap();
    assert_eq!(run(&paths, "hello", "2026-12-09T11:00:00Z").unwrap(), 0);
    let last: serde_json::Value =
        serde_json::from_str(&fs::read_to_string(paths.state.join("hello.last.json")).unwrap()).unwrap();
    assert_eq!(last["result"], "ok");
    assert_eq!(last["exit"], 0);
    assert!(fs::read_to_string(paths.state.join("hello.log")).unwrap().contains("hello-from-job"));
    let audit = fs::read_to_string(&paths.audit).unwrap();
    let rec: serde_json::Value = serde_json::from_str(audit.lines().last().unwrap()).unwrap();
    assert_eq!(rec["actor"], "job");
    assert_eq!(rec["detail"]["job"], "hello");
    assert_eq!(rec["detail"]["result"], "ok");
    assert_eq!(rec["session"], "s1");
}

#[test]
fn a_run_that_fails_keeps_its_exit_and_last_words() {
    let paths = place("fail");
    create(&paths, &job("broken", "echo it-broke >&2; exit 3"), &mut systemd()).unwrap();
    assert_eq!(run(&paths, "broken", "2026-12-09T11:00:00Z").unwrap(), 3);
    let last: serde_json::Value =
        serde_json::from_str(&fs::read_to_string(paths.state.join("broken.last.json")).unwrap()).unwrap();
    assert_eq!(last["result"], "failed");
    assert_eq!(last["exit"], 3);
    assert!(last["tail"].as_str().unwrap().contains("it-broke"));
    assert!(run(&paths, "nobody", "2026-12-09T11:00:00Z").is_err());
}

#[test]
fn the_log_stays_bounded() {
    let paths = place("bounded");
    create(&paths, &job("chatty", "head -c 200000 /dev/zero | tr '\\000' a; echo"), &mut systemd()).unwrap();
    for _ in 0..3 {
        run(&paths, "chatty", "2026-12-09T11:00:00Z").unwrap();
    }
    let size = fs::metadata(paths.state.join("chatty.log")).unwrap().len();
    assert!(size <= 256 * 1024, "the log is {size} bytes");
}

#[test]
fn the_list_shows_each_job_with_its_last_result() {
    let paths = place("list");
    create(&paths, &job("a-job", "true"), &mut systemd()).unwrap();
    create(&paths, &job("b-job", "false"), &mut systemd()).unwrap();
    run(&paths, "b-job", "2026-12-09T11:00:00Z").unwrap();
    let jobs = list(&paths);
    assert_eq!(jobs.len(), 2);
    assert_eq!(jobs[0]["name"], "a-job");
    assert!(jobs[0]["last"].is_null());
    assert_eq!(jobs[1]["last"]["result"], "failed");
}

#[test]
fn removing_a_job_stops_its_timer_and_deletes_it() {
    let paths = place("remove");
    create(&paths, &job("gone", "true"), &mut systemd()).unwrap();
    let mut fake = systemd();
    remove(&paths, "gone", &mut fake).unwrap();
    assert_eq!(
        fake.ran(),
        ["systemctl --user disable --now nisse-job-gone.timer", "systemctl --user daemon-reload"]
    );
    assert!(!paths.registry.join("gone.json").exists());
    assert!(!paths.units.join("nisse-job-gone.timer").exists());
    assert!(!paths.units.join("nisse-job-gone.service").exists());
    assert!(list(&paths).is_empty());
    assert!(remove(&paths, "gone", &mut systemd()).is_err());
}

#[allow(dead_code)]
fn _paths_are_plain(p: &Paths) -> [&PathBuf; 4] {
    [&p.registry, &p.units, &p.state, &p.audit]
}

#[allow(dead_code)]
fn _runner_is_object_safe(r: &mut dyn Runner) -> &mut dyn Runner {
    r
}

// Review of Milestone 2 (finding 6): the kill switch stops all AI activity, the AI's quiet jobs too. With it on, a run
// records "stopped" and runs nothing; the next run after it is off runs as usual.
#[test]
fn a_run_while_the_kill_switch_is_on_runs_nothing() {
    let paths = place("stopped");
    let marker = paths.state.with_file_name("ran-marker");
    create(&paths, &job("touchy", &format!("touch {}", marker.display())), &mut systemd()).unwrap();
    fs::create_dir_all(paths.killswitch.parent().unwrap()).unwrap();
    fs::write(&paths.killswitch, r#"{"engaged":true,"by":"desktop","reason":null,"since":1}"#).unwrap();
    assert_eq!(run(&paths, "touchy", "2026-12-09T11:00:00Z").unwrap(), 0);
    assert!(!marker.exists(), "the job ran while the kill switch was on");
    let last: serde_json::Value =
        serde_json::from_str(&fs::read_to_string(paths.state.join("touchy.last.json")).unwrap()).unwrap();
    assert_eq!(last["result"], "stopped");
    fs::write(&paths.killswitch, r#"{"engaged":false,"by":null,"reason":null,"since":null}"#).unwrap();
    run(&paths, "touchy", "2026-12-09T12:00:00Z").unwrap();
    assert!(marker.exists(), "the job did not run after the kill switch was off");
}
