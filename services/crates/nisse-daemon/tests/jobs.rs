// SPDX-License-Identifier: GPL-2.0-or-later
//! N-701: the panel's view of the quiet jobs: `ListJobs` and `RemoveJob` (the person's Stop button), audited.
use std::fs;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

use async_trait::async_trait;
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use nisse_jobs::{create, Job, Paths};
use nisse_mcp_core::FakeRunner;
use tokio::sync::mpsc::Sender;
use zbus::{Connection, Proxy};

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

struct HangRunner;

#[async_trait]
impl AgentRunner for HangRunner {
    async fn run(&self, _req: RunRequest, tx: Sender<RunEvent>) {
        let _ = tx.send(RunEvent::Started).await;
        tokio::time::sleep(Duration::from_secs(3600)).await;
    }
}

fn systemd() -> FakeRunner {
    let mut fake = FakeRunner::default();
    fake.answer("systemd-analyze calendar", 0, "", "");
    fake.answer("systemctl --user", 0, "", "");
    fake
}

async fn start(name: &str, with_jobs: bool) -> (Connection, Proxy<'static>, PathBuf) {
    let dir = std::env::temp_dir().join(format!("nisse-daemon-jobs-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    let mut daemon = Daemon::new(Arc::new(HangRunner), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"));
    if with_jobs {
        daemon = daemon.with_jobs(Paths::under(&dir.join("jobs")), Box::new(systemd()));
    }
    let (s, c) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(s)
        .server(zbus::Guid::generate())
        .unwrap()
        .p2p()
        .serve_at(PATH, daemon)
        .unwrap()
        .build();
    let client = zbus::connection::Builder::unix_stream(c).p2p().build();
    let (server, client) = tokio::try_join!(server, client).unwrap();
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    (server, proxy, dir)
}

fn make(dir: &std::path::Path, name: &str) {
    let job = Job {
        name: name.into(),
        purpose: "Note how full Downloads is.".into(),
        schedule: "weekly".into(),
        command: "du -sh ~/Downloads".into(),
        session: Some("s9".into()),
        created: "2026-12-09T10:00:00Z".into(),
    };
    create(&Paths::under(&dir.join("jobs")), &job, &mut systemd()).unwrap();
}

#[tokio::test]
async fn the_panel_lists_the_jobs_and_stops_one() {
    let (_server, proxy, dir) = start("list", true).await;
    make(&dir, "du-report");
    make(&dir, "tidy");
    let lines: Vec<String> = proxy.call("ListJobs", &()).await.unwrap();
    let jobs: Vec<serde_json::Value> = lines.iter().map(|l| serde_json::from_str(l).unwrap()).collect();
    assert_eq!(jobs.len(), 2);
    assert_eq!(jobs[0]["name"], "du-report");
    assert_eq!(jobs[0]["purpose"], "Note how full Downloads is.");
    assert!(jobs[0]["last"].is_null());

    let _: () = proxy.call("RemoveJob", &("du-report",)).await.unwrap();
    let lines: Vec<String> = proxy.call("ListJobs", &()).await.unwrap();
    assert_eq!(lines.len(), 1);
    let audit = fs::read_to_string(dir.join("audit.jsonl")).unwrap();
    let stopped = audit
        .lines()
        .filter_map(|l| serde_json::from_str::<serde_json::Value>(l).ok())
        .find(|r| r["kind"] == "job-removed")
        .expect("the stop is in the audit log");
    assert_eq!(stopped["actor"], "person");
    assert_eq!(stopped["detail"]["job"], "du-report");

    let err = proxy.call::<_, _, ()>("RemoveJob", &("nobody",)).await.unwrap_err();
    assert!(err.to_string().contains("nobody"), "{err}");
}

#[tokio::test]
async fn without_jobs_the_list_is_empty() {
    let (_server, proxy, _dir) = start("none", false).await;
    let lines: Vec<String> = proxy.call("ListJobs", &()).await.unwrap();
    assert!(lines.is_empty());
}
