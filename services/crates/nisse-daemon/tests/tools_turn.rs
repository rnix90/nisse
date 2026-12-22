// SPDX-License-Identifier: GPL-2.0-or-later
//! N-923k: a whole turn through the daemon on an Ollama backend. The model's size decides whether the turn may use tools: under seven billion
//! parameters (the packed-in model) it is chat only even with the internet there; seven or more gets tools unless the person switched them off.
use std::fs;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use nisse_config::{Backend, BackendKind};
use nisse_daemon::backend::{Prober, Sizer};
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use tokio::sync::mpsc::Sender;
use zbus::Proxy;

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

struct Spy(Arc<Mutex<Vec<(BackendKind, bool)>>>);

#[async_trait]
impl AgentRunner for Spy {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        self.0.lock().unwrap().push((req.kind, req.chat_only));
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

struct Size(Option<f64>);
#[async_trait]
impl Sizer for Size {
    async fn billions(&self, _: &Backend) -> Option<f64> {
        self.0
    }
}

async fn turn(name: &str, config: &str, size: Option<f64>) -> Vec<(BackendKind, bool)> {
    turns(name, config, size, 1).await.0
}

/// `count` turns in one session; what ran, and the text the chat was sent.
async fn turns(name: &str, config: &str, size: Option<f64>, count: usize) -> (Vec<(BackendKind, bool)>, String) {
    let dir = std::env::temp_dir().join(format!("nisse-tools-turn-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(dir.join("backends.toml"), config).unwrap();
    let seen = Arc::new(Mutex::new(Vec::new()));
    let daemon = Daemon::new(Arc::new(Spy(Arc::clone(&seen))), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_state_file(dir.join("sessions.json"))
        .with_prober(Arc::new(AllUp))
        .with_sizer(Arc::new(Size(size)));
    let (s, c) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(s).server(zbus::Guid::generate()).unwrap().p2p().serve_at(PATH, daemon).unwrap().build();
    let client = zbus::connection::Builder::unix_stream(c).p2p().build();
    let (_server, client) = tokio::try_join!(server, client).unwrap();
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    let mut done = proxy.receive_signal("SessionDone").await.unwrap();
    let chunks = Arc::new(Mutex::new(String::new()));
    let mut stream = proxy.receive_signal("MessageChunk").await.unwrap();
    let sink = Arc::clone(&chunks);
    tokio::spawn(async move {
        while let Some(msg) = futures_util::StreamExt::next(&mut stream).await {
            if let Ok((_, text)) = msg.body().deserialize::<(String, String)>() {
                sink.lock().unwrap().push_str(&text);
            }
        }
    });
    let id: String = proxy.call("NewSession", &()).await.unwrap();
    for _ in 0..count {
        let _: () = proxy.call("SendMessage", &(id.as_str(), "hello")).await.unwrap();
        tokio::time::timeout(Duration::from_secs(5), futures_util::StreamExt::next(&mut done)).await.expect("no SessionDone").expect("stream ended");
    }
    tokio::time::sleep(Duration::from_millis(50)).await;
    let seen = seen.lock().unwrap().clone();
    let said = chunks.lock().unwrap().clone();
    (seen, said)
}

fn config(main_kind_extra: &str) -> String {
    format!(
        "main = \"local\"\n\n[[backends]]\nname = \"local\"\nkind = \"ollama\"\nbase_url = \"http://127.0.0.1:11436\"\nmodel = \"some-model\"\n{main_kind_extra}\n"
    )
}

#[tokio::test]
async fn the_small_packed_in_model_is_chat_only_even_with_the_internet_there() {
    assert_eq!(turn("small", &config(""), Some(2.3)).await, vec![(BackendKind::Ollama, true)]);
}

#[tokio::test]
async fn a_model_of_seven_billion_or_more_gets_tools() {
    assert_eq!(turn("big", &config(""), Some(8.0)).await, vec![(BackendKind::Ollama, false)]);
}

#[tokio::test]
async fn a_big_model_with_the_switch_off_is_chat_only() {
    assert_eq!(turn("off", &config("tools = false"), Some(8.0)).await, vec![(BackendKind::Ollama, true)]);
}

#[tokio::test]
async fn a_size_that_cannot_be_found_is_chat_only() {
    assert_eq!(turn("unknown", &config(""), None).await, vec![(BackendKind::Ollama, true)]);
}

#[tokio::test]
async fn the_max_account_is_never_limited_by_a_size() {
    let cfg = "main = \"max\"\n\n[[backends]]\nname = \"max\"\nkind = \"max\"\n";
    assert_eq!(turn("max", cfg, None).await, vec![(BackendKind::Max, false)]);
}

#[tokio::test]
async fn a_chat_only_turn_says_why_once_per_session_in_plain_words() {
    let (ran, said) = turns("note-small", &config(""), Some(2.3), 2).await;
    assert_eq!(ran.len(), 2);
    let note = "This model is too small to change this computer. It can answer questions and look at pictures.";
    assert_eq!(said.matches(note).count(), 1, "{said:?}");
    let (_, said) = turns("note-off", &config("tools = false"), Some(8.0), 2).await;
    let note = "Tools are switched off for this model. It can answer questions and look at pictures.";
    assert_eq!(said.matches(note).count(), 1, "{said:?}");
}

#[tokio::test]
async fn a_turn_with_tools_says_nothing_about_them() {
    let (_, said) = turns("note-big", &config(""), Some(8.0), 2).await;
    assert!(!said.contains("answer questions"), "{said:?}");
}

#[tokio::test]
async fn a_size_that_could_not_be_found_says_that_and_not_that_the_model_is_small() {
    let (_, said) = turns("note-unknown", &config(""), None, 1).await;
    assert!(said.contains("could not find out how big this model is"), "{said:?}");
    assert!(!said.contains("too small"), "{said:?}");
}

/// `GetConfig` also tells the panel each Ollama model's size and whether it has tools, so the settings page can grey the switch out.
#[tokio::test]
async fn get_config_says_each_ollama_models_size_and_tools_state() {
    let dir = std::env::temp_dir().join(format!("nisse-tools-turn-{}-getconfig", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    fs::write(
        dir.join("backends.toml"),
        "main = \"max\"\n[[backends]]\nname = \"max\"\nkind = \"max\"\n[[backends]]\nname = \"local\"\nkind = \"ollama\"\nbase_url = \"http://127.0.0.1:11436\"\nmodel = \"tiny\"\n",
    )
    .unwrap();
    let seen = Arc::new(Mutex::new(Vec::new()));
    let daemon = Daemon::new(Arc::new(Spy(seen)), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_approvals_file(dir.join("approvals.json"))
        .with_state_file(dir.join("sessions.json"))
        .with_prober(Arc::new(AllUp))
        .with_sizer(Arc::new(Size(Some(2.3))));
    let (s, c) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(s).server(zbus::Guid::generate()).unwrap().p2p().serve_at(PATH, daemon).unwrap().build();
    let client = zbus::connection::Builder::unix_stream(c).p2p().build();
    let (_server, client) = tokio::try_join!(server, client).unwrap();
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    let text: String = proxy.call("GetConfig", &()).await.unwrap();
    let v: serde_json::Value = serde_json::from_str(&text).unwrap();
    assert_eq!(v["models"]["local"]["billions"], 2.3);
    assert_eq!(v["models"]["local"]["tools"], "too-small");
    assert!(v["models"]["max"].is_null(), "only an Ollama model has a size to show: {v}");
}
