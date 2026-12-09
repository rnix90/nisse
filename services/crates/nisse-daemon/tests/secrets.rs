// SPDX-License-Identifier: GPL-2.0-or-later
//! N-706: the daemon's side of the secrets ledger. An ask from the AI's tool waits for the panel's answer (the panel stores the
//! value in the wallet itself; the daemon never sees it); the ledger and the removal of nisse's own secrets for Settings.
use std::fs;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::Duration;

use async_trait::async_trait;
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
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

async fn start(name: &str, fake: FakeRunner) -> (Connection, Proxy<'static>, PathBuf) {
    let dir = std::env::temp_dir().join(format!("nisse-daemon-secrets-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    let daemon = Daemon::new(Arc::new(HangRunner), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_secrets(Box::new(fake), dir.clone());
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

fn audit(dir: &std::path::Path, kind: &str) -> Vec<serde_json::Value> {
    fs::read_to_string(dir.join("audit.jsonl"))
        .unwrap_or_default()
        .lines()
        .filter_map(|l| serde_json::from_str::<serde_json::Value>(l).ok())
        .filter(|r| r["kind"] == kind)
        .collect()
}

#[tokio::test]
async fn an_ask_waits_for_the_panel_and_hears_only_the_answer() {
    let (_server, proxy, dir) = start("ask", FakeRunner::default()).await;
    let id: String = proxy.call("RequestSecret", &("github-token", "To push to your repository.", "s1")).await.unwrap();
    let pending: Vec<String> = proxy.call("PendingSecrets", &()).await.unwrap();
    assert_eq!(pending.len(), 1);
    let ask: serde_json::Value = serde_json::from_str(&pending[0]).unwrap();
    assert_eq!(ask["id"], id.as_str());
    assert_eq!(ask["name"], "github-token");
    assert_eq!(ask["why"], "To push to your repository.");
    let now: String = proxy.call("WaitSecret", &(id.as_str(), 1u32)).await.unwrap();
    assert_eq!(now, "pending");

    // the answer comes while the tool is waiting
    let answering = proxy.clone();
    let answer_id = id.clone();
    let (waited, answered) = tokio::join!(
        async { proxy.call::<_, _, String>("WaitSecret", &(id.as_str(), 10u32)).await.unwrap() },
        async move {
            tokio::time::sleep(Duration::from_millis(300)).await;
            answering.call::<_, _, ()>("AnswerSecret", &(answer_id.as_str(), "stored")).await
        }
    );
    answered.unwrap();
    assert_eq!(waited, "stored");
    let pending: Vec<String> = proxy.call("PendingSecrets", &()).await.unwrap();
    assert!(pending.is_empty());
    assert_eq!(audit(&dir, "secret-asked")[0]["detail"]["name"], "github-token");
    assert_eq!(audit(&dir, "secret-answered")[0]["detail"]["answer"], "stored");

    // answered once only; an unknown id, a made-up answer and a bad name are refused
    assert!(proxy.call::<_, _, ()>("AnswerSecret", &(id.as_str(), "declined")).await.is_err());
    assert!(proxy.call::<_, _, ()>("AnswerSecret", &("no-such-ask", "stored")).await.is_err());
    let other: String = proxy.call("RequestSecret", &("wifi-home", "To join Home.", "s1")).await.unwrap();
    assert!(proxy.call::<_, _, ()>("AnswerSecret", &(other.as_str(), "maybe")).await.is_err());
    proxy.call::<_, _, ()>("AnswerSecret", &(other.as_str(), "declined")).await.unwrap();
    let w: String = proxy.call("WaitSecret", &(other.as_str(), 1u32)).await.unwrap();
    assert_eq!(w, "declined");
    assert!(proxy.call::<_, _, String>("RequestSecret", &("Bad Name", "x", "s1")).await.is_err());
    assert!(proxy.call::<_, _, String>("WaitSecret", &("no-such-ask", 1u32)).await.is_err());
}

#[tokio::test]
async fn settings_gets_the_ledger_and_removes_nisse_own() {
    let mut fake = FakeRunner::default();
    fake.answer("busctl", 1, "", "no wallet in this test");
    fake.answer("nmcli", 0, "", "");
    fake.answer("gpg", 0, "", "");
    fake.answer("secret-tool lookup nisse-secret old-token", 0, "x", "");
    fake.answer("secret-tool clear nisse-secret old-token", 0, "", "");
    let (_server, proxy, dir) = start("ledger", fake).await;
    let ledger: String = proxy.call("ListSecrets", &()).await.unwrap();
    let ledger: serde_json::Value = serde_json::from_str(&ledger).unwrap();
    assert!(ledger["errors"]["wallet"].as_str().unwrap().contains("no wallet"));
    assert!(ledger["keys"]["ssh"].is_array());
    proxy.call::<_, _, ()>("RemoveSecret", &("old-token",)).await.unwrap();
    assert_eq!(audit(&dir, "secret-removed")[0]["detail"]["name"], "old-token");
    assert_eq!(audit(&dir, "secret-removed")[0]["actor"], "person");
    assert!(proxy.call::<_, _, ()>("RemoveSecret", &("nobody",)).await.is_err());
}
