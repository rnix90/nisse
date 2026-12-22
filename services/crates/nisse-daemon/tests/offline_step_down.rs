// SPDX-License-Identifier: GPL-2.0-or-later
//! N-923d: with the internet away, a turn for a backend that needs it steps down to the offline backend named in the config (the
//! local model), says so in plain words, and never steps anywhere the config does not name.

use std::collections::HashMap;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};

use async_trait::async_trait;
use nisse_config::{Backend, Config};
use nisse_daemon::backend::{connectivity_is_online, Connectivity, HealthOptions, Prober, Resolver};

const CONFIG: &str = r#"
main = "max"
OFFLINE_LINE

[[backends]]
name = "max"
kind = "max"

[[backends]]
name = "codex"
kind = "codex"

[[backends]]
name = "antigravity"
kind = "antigravity"

[[backends]]
name = "grok"
kind = "grok"

[[backends]]
name = "deepseek"
kind = "api"
base_url = "https://api.deepseek.com/anthropic"
model = "m"

[[backends]]
name = "gateway"
kind = "api"
base_url = "http://192.168.1.5:4000"
model = "m"

[[backends]]
name = "desk"
kind = "ollama"
base_url = "http://192.0.2.10:11434"
model = "qwen3-vl:8b"

[[backends]]
name = "local"
kind = "ollama"
base_url = "http://127.0.0.1:11436"
model = "qwen3-vl:2b-instruct"
"#;

fn config(offline: bool) -> Config {
    static NEXT: std::sync::atomic::AtomicUsize = std::sync::atomic::AtomicUsize::new(0);
    let n = NEXT.fetch_add(1, Ordering::SeqCst);
    let dir = std::env::temp_dir().join(format!("nisse-offline-{}-{n}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let path = dir.join("backends.toml");
    let line = if offline { "offline = \"local\"" } else { "" };
    std::fs::write(&path, CONFIG.replace("OFFLINE_LINE", line)).unwrap();
    nisse_config::load(&path).unwrap()
}

fn backend(cfg: &Config, name: &str) -> Backend {
    cfg.backends.iter().find(|b| b.name == name).unwrap().clone()
}

struct Net(Arc<AtomicBool>);
#[async_trait]
impl Connectivity for Net {
    async fn online(&self) -> bool {
        self.0.load(Ordering::SeqCst)
    }
}

#[derive(Default)]
struct Up {
    up: Mutex<HashMap<String, bool>>,
    asked: Mutex<Vec<String>>,
}
#[async_trait]
impl Prober for Up {
    async fn reachable(&self, backend: &Backend) -> bool {
        self.asked.lock().unwrap().push(backend.name.clone());
        *self.up.lock().unwrap().get(&backend.name).unwrap_or(&false)
    }
}

fn setup(online: bool, local_up: bool) -> (Resolver, Arc<AtomicBool>, Arc<Up>) {
    let flag = Arc::new(AtomicBool::new(online));
    let prober = Arc::new(Up::default());
    prober.up.lock().unwrap().insert("local".into(), local_up);
    let resolver = Resolver::new(prober.clone(), HealthOptions::default()).with_connectivity(Arc::new(Net(flag.clone())));
    (resolver, flag, prober)
}

#[tokio::test]
async fn while_online_a_cloud_backend_is_used_as_asked() {
    let cfg = config(true);
    let (resolver, _, prober) = setup(true, true);
    let r = resolver.resolve(&cfg, &backend(&cfg, "max")).await.unwrap();
    assert_eq!(r.backend.name, "max");
    assert!(!r.offline && !r.fell_back && r.note.is_none());
    assert!(prober.asked.lock().unwrap().is_empty(), "the local model is not even woken while online");
}

#[tokio::test]
async fn offline_every_internet_kind_steps_down_to_the_named_local_backend() {
    let cfg = config(true);
    for name in ["max", "codex", "antigravity", "grok", "deepseek"] {
        let (resolver, _, _) = setup(false, true);
        let r = resolver.resolve(&cfg, &backend(&cfg, name)).await.unwrap();
        assert_eq!(r.backend.name, "local", "{name} should step down");
        assert!(r.offline && r.fell_back, "{name}");
        assert_eq!(r.requested, name);
        assert_eq!(r.note.as_deref(), Some("Working offline with the local model. It can answer questions and look at pictures, but it cannot change this computer."), "{name}");
    }
}

#[tokio::test]
async fn offline_with_no_offline_backend_named_nothing_changes() {
    let cfg = config(false);
    let (resolver, _, _) = setup(false, true);
    let r = resolver.resolve(&cfg, &backend(&cfg, "max")).await.unwrap();
    assert_eq!(r.backend.name, "max", "no offline backend is named, so the turn goes where it was asked");
    assert!(!r.offline && r.note.is_none());
}

#[tokio::test]
async fn offline_an_ollama_backend_is_left_to_its_own_probe() {
    let cfg = config(true);
    let (resolver, _, prober) = setup(false, true);
    // "desk" is a computer on the home network: no internet is needed to reach it, and it is probed as before (it is down here)
    let err = resolver.resolve(&cfg, &backend(&cfg, "desk")).await.unwrap_err();
    assert_eq!(err.tried, vec!["desk".to_string()]);
    assert!(prober.asked.lock().unwrap().contains(&"desk".to_string()));
}

#[tokio::test]
async fn offline_with_the_local_model_not_answering_says_so_and_goes_nowhere() {
    let cfg = config(true);
    let (resolver, _, _) = setup(false, false);
    let err = resolver.resolve(&cfg, &backend(&cfg, "max")).await.unwrap_err();
    assert_eq!(err.tried, vec!["local".to_string()], "the Max account is not tried offline, and nothing else is named");
}

#[tokio::test]
async fn coming_back_online_ends_the_step_down() {
    let cfg = config(true);
    let (resolver, net, _) = setup(false, true);
    assert!(resolver.resolve(&cfg, &backend(&cfg, "max")).await.unwrap().offline);
    net.store(true, Ordering::SeqCst);
    let r = resolver.resolve(&cfg, &backend(&cfg, "max")).await.unwrap();
    assert_eq!(r.backend.name, "max");
    assert!(!r.offline);
}

#[test]
fn network_manager_states_map_to_online_or_not() {
    // NetworkManager's Connectivity: 0 unknown, 1 none, 2 captive portal, 3 limited, 4 full
    assert!(connectivity_is_online(4));
    assert!(connectivity_is_online(0), "unknown is believed: a machine with no NetworkManager must not be cut off");
    assert!(!connectivity_is_online(1));
    assert!(!connectivity_is_online(2));
    assert!(!connectivity_is_online(3));
}

#[tokio::test]
async fn offline_an_api_backend_on_the_home_network_is_left_alone() {
    // a gateway at home needs no internet: it is used as asked, and the local model is not woken
    let cfg = config(true);
    let (resolver, _, prober) = setup(false, true);
    let r = resolver.resolve(&cfg, &backend(&cfg, "gateway")).await.unwrap();
    assert_eq!(r.backend.name, "gateway");
    assert!(!r.offline);
    assert!(prober.asked.lock().unwrap().is_empty());
}
