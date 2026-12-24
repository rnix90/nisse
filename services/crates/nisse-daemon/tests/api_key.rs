// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921f: Other API Key. A turn for an `api` backend gets its key from the wallet at the moment it runs, goes to Claude Code
//! with the company's address, and the key is nowhere else: not in the config, the audit log, or the session state.
use std::fs;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use nisse_mcp_core::FakeRunner;
use tokio::sync::mpsc::Sender;
use zbus::Proxy;

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";
const KEY: &str = "sk-live-0123456789abcdef";

const CONFIG: &str = r#"
main = "deepseek"

[[backends]]
name = "deepseek"
kind = "api"
base_url = "https://api.deepseek.com/anthropic"
model = "deepseek-chat"
"#;

type EnvLog = Arc<Mutex<Vec<Vec<(String, String)>>>>;

struct EnvSpy(EnvLog);

#[async_trait]
impl AgentRunner for EnvSpy {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        self.0.lock().unwrap().push(req.env.clone());
        let _ = tx.send(RunEvent::Text("answer".into())).await;
        let _ = tx.send(RunEvent::Done).await;
    }
}

struct Rig {
    _server: zbus::Connection,
    proxy: Proxy<'static>,
    dir: PathBuf,
    seen: EnvLog,
}

/// A daemon whose wallet answers `secret-tool lookup` with `key` (or has no such secret when `key` is None).
async fn rig(name: &str, key: Option<&str>) -> Rig {
    rig_with(name, key, CONFIG).await
}

async fn rig_with(name: &str, key: Option<&str>, config: &str) -> Rig {
    let dir = std::env::temp_dir().join(format!("nisse-api-key-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("backends.toml"), config).unwrap();
    let mut fake = FakeRunner::default();
    match key {
        Some(key) => fake.answer("secret-tool lookup nisse-secret api-key-deepseek", 0, key, ""),
        None => fake.answer("secret-tool lookup nisse-secret api-key-deepseek", 1, "", ""),
    }
    let seen: EnvLog = Arc::new(Mutex::new(Vec::new()));
    let daemon = Daemon::new(Arc::new(EnvSpy(Arc::clone(&seen))), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_state_file(dir.join("sessions.json"))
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
    Rig {
        _server: server,
        proxy,
        dir,
        seen,
    }
}

async fn next(stream: &mut zbus::proxy::SignalStream<'_>) -> zbus::Message {
    tokio::time::timeout(Duration::from_secs(5), futures_util::StreamExt::next(stream))
        .await
        .expect("no signal")
        .expect("stream ended")
}

fn env_value(env: &[(String, String)], key: &str) -> Option<String> {
    env.iter().find(|(k, _)| k == key).map(|(_, v)| v.clone())
}

#[tokio::test]
async fn a_turn_for_an_api_backend_carries_the_wallets_key_and_the_companys_address() {
    let r = rig("turn", Some(KEY)).await;
    let mut done = r.proxy.receive_signal("SessionDone").await.unwrap();
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    let _: () = r.proxy.call("SendMessage", &(id.as_str(), "hello")).await.unwrap();
    next(&mut done).await;
    let env = r.seen.lock().unwrap()[0].clone();
    assert_eq!(env_value(&env, "ANTHROPIC_AUTH_TOKEN").as_deref(), Some(KEY));
    assert_eq!(env_value(&env, "ANTHROPIC_BASE_URL").as_deref(), Some("https://api.deepseek.com/anthropic"));
    assert_eq!(env_value(&env, "ANTHROPIC_MODEL").as_deref(), Some("deepseek-chat"));
    assert_eq!(env_value(&env, "ANTHROPIC_API_KEY").as_deref(), Some(""));
}

#[tokio::test]
async fn the_key_is_in_no_file_the_daemon_writes() {
    let r = rig("nowhere", Some(KEY)).await;
    let mut done = r.proxy.receive_signal("SessionDone").await.unwrap();
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    let _: () = r.proxy.call("SendMessage", &(id.as_str(), "hello")).await.unwrap();
    next(&mut done).await;
    for entry in fs::read_dir(&r.dir).unwrap() {
        let path = entry.unwrap().path();
        if path.is_file() {
            let text = fs::read_to_string(&path).unwrap_or_default();
            assert!(!text.contains(KEY), "{} holds the key", path.display());
        }
    }
    // and not in what the panel is told about the backends
    let lines: Vec<String> = r.proxy.call("ListBackends", &()).await.unwrap();
    assert!(!lines.join("").contains(KEY));
    let config: String = r.proxy.call("GetConfig", &()).await.unwrap();
    assert!(!config.contains(KEY));
}

#[tokio::test]
async fn a_missing_key_says_where_to_add_it_and_runs_nothing() {
    let r = rig("missing", None).await;
    let mut errors = r.proxy.receive_signal("SessionError").await.unwrap();
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    let _: () = r.proxy.call("SendMessage", &(id.as_str(), "hello")).await.unwrap();
    let (_, message): (String, String) = next(&mut errors).await.body().deserialize().unwrap();
    assert!(message.contains("deepseek"), "{message}");
    assert!(message.contains("key") && message.contains("Settings"), "{message}");
    assert!(r.seen.lock().unwrap().is_empty(), "no turn may start without the key");
}

#[test]
fn a_request_never_prints_its_environment() {
    // the key rides in the request's environment; a stray debug print must not carry it into a log
    let req = RunRequest {
        session_id: "s".into(),
        prompt: "private words".into(),
        env: vec![("ANTHROPIC_AUTH_TOKEN".into(), KEY.into())],
        resume: false,
        authority: nisse_config::Authority::Autonomous,
        approvals: None,
        kind: nisse_config::BackendKind::Api,
        model: None,
        chat_only: false,
    };
    let text = format!("{req:?}");
    assert!(!text.contains(KEY), "{text}");
    assert!(!text.contains("private words"), "the message is private too: {text}");
}

// N-921j: a provider with only an OpenAI-style API. Claude Code is sent to a port of nisse's own that lives as long as the turn; the key never leaves the daemon.
#[tokio::test]
async fn an_openai_style_provider_is_reached_through_the_gateway_and_the_turn_never_has_the_key() {
    let config = CONFIG.replace("https://api.deepseek.com/anthropic", "https://api.example.com/v1") + "style = \"openai\"\n";
    let r = rig_with("gateway", Some(KEY), &config).await;
    let mut done = r.proxy.receive_signal("SessionDone").await.unwrap();
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    for _ in 0..2 {
        let _: () = r.proxy.call("SendMessage", &(id.as_str(), "hello")).await.unwrap();
        next(&mut done).await;
    }
    let seen = r.seen.lock().unwrap().clone();
    assert!(seen.iter().flatten().all(|(_, v)| !v.contains(KEY)), "the key is in the turn's environment");
    let url = env_value(&seen[0], "ANTHROPIC_BASE_URL").unwrap();
    assert!(url.starts_with("http://127.0.0.1:"), "{url}");
    let passwords: Vec<String> = seen.iter().map(|e| env_value(e, "ANTHROPIC_AUTH_TOKEN").unwrap()).collect();
    assert!(passwords[0].len() == 64 && passwords[0] != passwords[1], "a password for each turn");
    let addr = url.strip_prefix("http://").unwrap().to_string();
    tokio::time::sleep(Duration::from_millis(200)).await;
    assert!(tokio::net::TcpStream::connect(addr).await.is_err(), "the port closed with the turn");
}
