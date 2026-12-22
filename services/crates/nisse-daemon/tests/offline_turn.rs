// SPDX-License-Identifier: GPL-2.0-or-later
//! N-923d: a whole turn through the daemon while the internet comes and goes. Offline, a turn for the Max account runs on the local model
//! as chat only, and the chat is told once per spell offline; online again, turns go back to the Max account untouched.
use std::fs;
use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use nisse_config::{Backend, BackendKind};
use nisse_daemon::backend::{Connectivity, Prober};
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use tokio::sync::mpsc::Sender;
use zbus::Proxy;

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

const CONFIG: &str = r#"
main = "max"
offline = "local"

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "local"
kind = "ollama"
base_url = "http://127.0.0.1:11434"
model = "qwen3-vl:2b-instruct"
"#;

#[derive(Debug, Clone, PartialEq)]
struct Seen {
    kind: BackendKind,
    chat_only: bool,
    model_env: Option<String>,
}

struct Spy(Arc<Mutex<Vec<Seen>>>);

#[async_trait]
impl AgentRunner for Spy {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        self.0.lock().unwrap().push(Seen {
            kind: req.kind,
            chat_only: req.chat_only,
            model_env: req.env.iter().find(|(k, _)| k == "ANTHROPIC_MODEL").map(|(_, v)| v.clone()),
        });
        let _ = tx.send(RunEvent::Text("answer".into())).await;
        let _ = tx.send(RunEvent::Done).await;
    }
}

struct AllUp;
#[async_trait]
impl Prober for AllUp {
    async fn reachable(&self, _: &Backend) -> bool {
        true
    }
}

struct Net(Arc<AtomicBool>);
#[async_trait]
impl Connectivity for Net {
    async fn online(&self) -> bool {
        self.0.load(Ordering::SeqCst)
    }
}

struct Rig {
    _server: zbus::Connection,
    proxy: Proxy<'static>,
    net: Arc<AtomicBool>,
    seen: Arc<Mutex<Vec<Seen>>>,
    chunks: Arc<Mutex<Vec<String>>>,
    _dir: PathBuf,
}

async fn rig(name: &str) -> Rig {
    let dir = std::env::temp_dir().join(format!("nisse-offline-turn-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("backends.toml"), CONFIG).unwrap();
    let seen = Arc::new(Mutex::new(Vec::new()));
    let net = Arc::new(AtomicBool::new(true));
    let daemon = Daemon::new(Arc::new(Spy(Arc::clone(&seen))), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_state_file(dir.join("sessions.json"))
        .with_prober(Arc::new(AllUp))
        .with_connectivity(Arc::new(Net(Arc::clone(&net))));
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
    let chunks = Arc::new(Mutex::new(Vec::new()));
    let mut stream = proxy.receive_signal("MessageChunk").await.unwrap();
    let sink = Arc::clone(&chunks);
    tokio::spawn(async move {
        while let Some(msg) = futures_util::StreamExt::next(&mut stream).await {
            if let Ok((_, text)) = msg.body().deserialize::<(String, String)>() {
                sink.lock().unwrap().push(text);
            }
        }
    });
    Rig { _server: server, proxy, net, seen, chunks, _dir: dir }
}

async fn say(r: &Rig, id: &str, text: &str) {
    let mut done = r.proxy.receive_signal("SessionDone").await.unwrap();
    let _: () = r.proxy.call("SendMessage", &(id, text)).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), futures_util::StreamExt::next(&mut done))
        .await
        .expect("no SessionDone")
        .expect("stream ended");
    tokio::time::sleep(Duration::from_millis(50)).await; // the collector task catches up
}

fn notes(r: &Rig) -> usize {
    r.chunks.lock().unwrap().iter().filter(|c| c.contains("Working offline with the local model.")).count()
}

#[tokio::test]
async fn online_a_turn_goes_to_the_max_account_with_all_its_tools_and_no_note() {
    let r = rig("online").await;
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    say(&r, &id, "hello").await;
    assert_eq!(r.seen.lock().unwrap()[0], Seen { kind: BackendKind::Max, chat_only: false, model_env: None });
    assert_eq!(notes(&r), 0);
}

#[tokio::test]
async fn offline_a_turn_runs_on_the_local_model_as_chat_only_and_says_so_once() {
    let r = rig("offline").await;
    r.net.store(false, Ordering::SeqCst);
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    say(&r, &id, "first").await;
    say(&r, &id, "second").await;
    let seen = r.seen.lock().unwrap().clone();
    assert_eq!(seen.len(), 2);
    for s in &seen {
        assert_eq!(s.kind, BackendKind::Ollama);
        assert!(s.chat_only, "no tools offline");
        assert_eq!(s.model_env.as_deref(), Some("qwen3-vl:2b-instruct"));
    }
    assert_eq!(notes(&r), 1, "the line is said once per spell offline: {:?}", r.chunks.lock().unwrap());
}

#[tokio::test]
async fn the_line_is_said_again_for_a_new_spell_offline() {
    let r = rig("spells").await;
    let id: String = r.proxy.call("NewSession", &()).await.unwrap();
    r.net.store(false, Ordering::SeqCst);
    say(&r, &id, "one").await;
    r.net.store(true, Ordering::SeqCst);
    say(&r, &id, "two").await;
    r.net.store(false, Ordering::SeqCst);
    say(&r, &id, "three").await;
    let seen = r.seen.lock().unwrap().clone();
    assert_eq!(seen.iter().map(|s| (s.kind, s.chat_only)).collect::<Vec<_>>(), vec![
        (BackendKind::Ollama, true),
        (BackendKind::Max, false),
        (BackendKind::Ollama, true),
    ]);
    assert_eq!(notes(&r), 2);
}

#[tokio::test]
async fn a_person_with_no_backends_file_gets_the_system_default_and_steps_down_offline() {
    // no backends.toml of the person's own: the system's file (the one the local model's package ships) is the config
    let dir = std::env::temp_dir().join(format!("nisse-offline-turn-{}-system", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("system.toml"), CONFIG).unwrap();
    let seen = Arc::new(Mutex::new(Vec::new()));
    let net = Arc::new(AtomicBool::new(false));
    let daemon = Daemon::new(Arc::new(Spy(Arc::clone(&seen))), dir.join("none.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_state_file(dir.join("sessions.json"))
        .with_system_config(dir.join("system.toml"))
        .with_prober(Arc::new(AllUp))
        .with_connectivity(Arc::new(Net(Arc::clone(&net))));
    let (s, c) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(s).server(zbus::Guid::generate()).unwrap().p2p().serve_at(PATH, daemon).unwrap().build();
    let client = zbus::connection::Builder::unix_stream(c).p2p().build();
    let (_server, client) = tokio::try_join!(server, client).unwrap();
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    let mut done = proxy.receive_signal("SessionDone").await.unwrap();
    let id: String = proxy.call("NewSession", &()).await.unwrap();
    let _: () = proxy.call("SendMessage", &(id.as_str(), "hello")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), futures_util::StreamExt::next(&mut done)).await.expect("no SessionDone");
    let seen = seen.lock().unwrap().clone();
    assert_eq!(seen.len(), 1);
    assert_eq!((seen[0].kind, seen[0].chat_only), (BackendKind::Ollama, true));
}
