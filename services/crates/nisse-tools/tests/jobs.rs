// SPDX-License-Identifier: GPL-2.0-or-later
//! N-701: the job tools make, list, start and remove a job, recording the session that made it.

use nisse_mcp_core::FakeRunner;
use serde_json::json;

fn call(name: &str, input: serde_json::Value, run: &mut FakeRunner) -> Result<serde_json::Value, String> {
    let registry = nisse_tools::registry();
    let tool = registry.find(name).unwrap_or_else(|| panic!("no tool {name}"));
    tool.call(&input, run)
}

// one test, since the jobs folder and the session come from the environment
#[test]
fn a_job_is_made_listed_started_and_removed() {
    let root = std::env::temp_dir().join(format!("nisse-tools-jobs-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    std::env::set_var("NISSE_JOBS_ROOT", &root);
    std::env::set_var("NISSE_SESSION", "session-7");
    let mut fake = FakeRunner::default();
    fake.answer("systemd-analyze calendar", 0, "", "");
    fake.answer("systemctl --user", 0, "", "");

    let made = call(
        "create_job",
        json!({"name": "du-report", "purpose": "Note how full Downloads is.", "schedule": "weekly", "command": "du -sh ~/Downloads"}),
        &mut fake,
    )
    .unwrap();
    assert_eq!(made["created"], "du-report");

    let listed = call("list_jobs", json!({}), &mut fake).unwrap();
    assert_eq!(listed["jobs"][0]["name"], "du-report");
    assert_eq!(listed["jobs"][0]["session"], "session-7");
    assert_eq!(listed["jobs"][0]["schedule"], "weekly");

    call("run_job", json!({"name": "du-report"}), &mut fake).unwrap();
    call("remove_job", json!({"name": "du-report"}), &mut fake).unwrap();
    assert_eq!(call("list_jobs", json!({}), &mut fake).unwrap()["jobs"], json!([]));
    assert!(fake.ran().contains(&"systemctl --user start --no-block nisse-job-du-report.service".to_string()));
    assert!(call("remove_job", json!({"name": "du-report"}), &mut fake).is_err());
    assert!(call("create_job", json!({"name": "x", "purpose": "p", "schedule": "daily"}), &mut fake).is_err());
}

#[test]
fn the_create_tool_is_named_for_the_guard() {
    assert_eq!(nisse_tools::jobs::CREATE, "create_job");
}
