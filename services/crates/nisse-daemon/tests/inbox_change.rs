// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 11: "Change This" over D-Bus: the request starts a session that works only in the staged folder, the finished change is shown live with a countdown, and
//! Keep? Yes or No (or the countdown, or a load failure) settles it.
use std::fs;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use futures_util::StreamExt;
use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::{AgentRunner, RunEvent, RunRequest};
use nisse_inbox::change::ChangeManager;
use tokio::sync::mpsc::Sender;
use zbus::Proxy;

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-change-dbus-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// Stands in for the AI: edits the widget in the folder it was confined to, and tells what it was asked and where it ran.
struct Editor {
    seen: Arc<Mutex<Vec<(String, Option<String>)>>>,
}

#[async_trait]
impl AgentRunner for Editor {
    async fn run(&self, req: RunRequest, tx: Sender<RunEvent>) {
        let dir = req.env.iter().find(|(k, _)| k == "NISSE_CONFINE_DIR").map(|(_, v)| v.clone());
        self.seen.lock().unwrap().push((req.prompt.clone(), dir.clone()));
        if let Some(dir) = dir {
            let _ = fs::write(PathBuf::from(&dir).join("clock/Widget.qml"), "v2");
            let _ = fs::write(PathBuf::from(&dir).join("contents/ui/main.qml"), "Mine {}");
        }
        let _ = tx.send(RunEvent::Done).await;
    }
}

struct Rig {
    proxy: Proxy<'static>,
    root: PathBuf,
    seen: Arc<Mutex<Vec<(String, Option<String>)>>>,
}

/// The desktop of a person whose Plasma is a script: what it was asked goes to `calls`, and its log is the file `journal`.
fn own_shell(dir: &std::path::Path) -> nisse_shellmode::own_shell::OwnShell {
    use std::os::unix::fs::PermissionsExt;
    let shipped = dir.join("usr/org.nisse.columns");
    fs::create_dir_all(shipped.join("contents/ui")).unwrap();
    fs::write(shipped.join("metadata.json"), "{}").unwrap();
    fs::write(shipped.join("contents/ui/main.qml"), "Shipped {}").unwrap();
    let script = |name: &str, body: String| {
        let p = dir.join(name);
        fs::write(&p, format!("#!/bin/sh\n{body}\n")).unwrap();
        fs::set_permissions(&p, fs::Permissions::from_mode(0o755)).unwrap();
        p.display().to_string()
    };
    nisse_shellmode::own_shell::OwnShell {
        shipped,
        section: dir.join("sections/shell"),
        installed: dir.join("plasmoids/org.nisse.columns"),
        systemctl: script("systemctl", format!("echo \"$@\" >> '{}'", dir.join("calls").display())),
        journalctl: script("journalctl", format!("cat '{}' 2>/dev/null", dir.join("journal").display())),
    }
}

async fn rig(name: &str) -> Rig {
    let dir = scratch(name);
    let root = dir.join("sections");
    fs::create_dir_all(root.join("widgets/clock")).unwrap();
    fs::write(root.join("widgets/clock/Widget.qml"), "v1").unwrap();
    let seen = Arc::new(Mutex::new(Vec::new()));
    let changes = Arc::new(Mutex::new(ChangeManager::new(&root)));
    let daemon = Daemon::new(Arc::new(Editor { seen: Arc::clone(&seen) }), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_changes(Arc::clone(&changes))
        .with_own_shell(own_shell(&dir));
    let (a, b) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(a).server(zbus::Guid::generate()).unwrap().p2p().serve_at(PATH, daemon).unwrap().build();
    let client = zbus::connection::Builder::unix_stream(b).p2p().build();
    let (server, client) = tokio::try_join!(server, client).unwrap();
    let server: &'static zbus::Connection = Box::leak(Box::new(server));
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    Box::leak(Box::new(client));
    nisse_daemon::dbus::run_change_countdown(server, changes).await.unwrap();
    Rig { proxy, root, seen }
}

fn live(root: &std::path::Path) -> String {
    fs::read_to_string(root.join("widgets/clock/Widget.qml")).unwrap_or_default()
}

#[tokio::test]
async fn a_request_runs_confined_then_shows_live_and_yes_keeps_it() {
    let r = rig("yes").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let reply: String = r.proxy.call("ChangeSection", &("widgets", "Make the clock bigger")).await.unwrap();
    let v: serde_json::Value = serde_json::from_str(&reply).unwrap();
    assert_eq!(v["ok"], true, "{reply}");
    let signal = tokio::time::timeout(Duration::from_secs(5), ready.next()).await.expect("ChangeReady").unwrap();
    let (section, seconds): (String, u32) = signal.body().deserialize().unwrap();
    assert_eq!((section.as_str(), seconds), ("widgets", 15));
    assert_eq!(live(&r.root), "v2", "the staged version is live while Keep? is open");
    {
        let seen = r.seen.lock().unwrap();
        assert_eq!(seen.len(), 1);
        assert!(seen[0].0.contains("Make the clock bigger"), "the person's words reach the AI");
        assert!(seen[0].0.contains("only"), "with the fixed instruction to stay in its folder");
        assert!(seen[0].1.as_deref().unwrap().ends_with(".staged/widgets"), "confined to the staged folder: {:?}", seen[0].1);
    }
    assert!(r.proxy.call::<_, _, bool>("KeepChange", &(true,)).await.unwrap());
    assert_eq!(live(&r.root), "v2");
}

#[tokio::test]
async fn no_puts_the_old_version_back() {
    let r = rig("no").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("widgets", "x")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), ready.next()).await.unwrap();
    assert_eq!(live(&r.root), "v2");
    assert!(r.proxy.call::<_, _, bool>("KeepChange", &(false,)).await.unwrap());
    assert_eq!(live(&r.root), "v1");
}

#[tokio::test]
async fn a_load_failure_reports_and_reverts_at_once() {
    let r = rig("fail").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let mut reverted = r.proxy.receive_signal("ChangeReverted").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("widgets", "x")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), ready.next()).await.unwrap();
    assert!(r.proxy.call::<_, _, bool>("ChangeLoadFailed", &()).await.unwrap());
    let signal = tokio::time::timeout(Duration::from_secs(5), reverted.next()).await.expect("ChangeReverted").unwrap();
    let (section, why): (String, String) = signal.body().deserialize().unwrap();
    assert_eq!(section, "widgets");
    assert!(why.contains("load"), "{why}");
    assert_eq!(live(&r.root), "v1");
}

#[tokio::test]
async fn a_second_request_while_one_is_open_is_refused_in_words() {
    let r = rig("two").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("widgets", "x")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), ready.next()).await.unwrap();
    let reply: String = r.proxy.call("ChangeSection", &("widgets", "y")).await.unwrap();
    let v: serde_json::Value = serde_json::from_str(&reply).unwrap();
    assert_eq!(v["ok"], false);
    assert!(v["error"].as_str().unwrap().contains("waiting"), "{reply}");
}

#[tokio::test]
async fn a_bad_section_name_is_refused_and_nothing_runs() {
    let r = rig("bad").await;
    for bad in ["../etc", "a/b", ""] {
        let reply: String = r.proxy.call("ChangeSection", &(bad, "x")).await.unwrap();
        let v: serde_json::Value = serde_json::from_str(&reply).unwrap();
        assert_eq!(v["ok"], false, "{bad:?}");
    }
    assert!(r.seen.lock().unwrap().is_empty(), "no session was started");
}

#[tokio::test]
async fn undo_goes_back_one_step_after_a_kept_change() {
    let r = rig("undo").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("widgets", "x")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), ready.next()).await.unwrap();
    assert!(r.proxy.call::<_, _, bool>("KeepChange", &(true,)).await.unwrap());
    assert!(r.proxy.call::<_, _, bool>("UndoChange", &("widgets",)).await.unwrap());
    assert_eq!(live(&r.root), "v1");
    assert!(!r.proxy.call::<_, _, bool>("UndoChange", &("widgets",)).await.unwrap(), "only one step");
}

#[tokio::test]
async fn the_layout_section_gets_the_look_file_instructions() {
    let r = rig("layout").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let reply: String = r.proxy.call("ChangeSection", &("layout", "Put Actions first and make the text bigger")).await.unwrap();
    let v: serde_json::Value = serde_json::from_str(&reply).unwrap();
    assert_eq!(v["ok"], true, "{reply}");
    let signal = tokio::time::timeout(Duration::from_secs(5), ready.next()).await.expect("ChangeReady").unwrap();
    let (section, _): (String, u32) = signal.body().deserialize().unwrap();
    assert_eq!(section, "layout");
    let seen = r.seen.lock().unwrap();
    let prompt = &seen[0].0;
    assert!(prompt.contains("Put Actions first and make the text bigger"));
    for word in ["look.json", "order", "applicationsShare", "actionsShare", "textScale", "spacing", "accent", "only"] {
        assert!(prompt.contains(word), "the instructions name {word}: {prompt}");
    }
    assert!(!prompt.contains("manifest.json"), "a look change is not a widget change");
    assert!(seen[0].1.as_deref().unwrap().ends_with(".staged/layout"), "{:?}", seen[0].1);
}

#[tokio::test]
async fn the_widgets_section_keeps_its_own_instructions() {
    let r = rig("widgetsprompt").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("widgets", "x")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(5), ready.next()).await.unwrap();
    let seen = r.seen.lock().unwrap();
    assert!(seen[0].0.contains("manifest.json"));
    assert!(!seen[0].0.contains("look.json"));
}

#[tokio::test]
async fn a_section_that_is_not_one_of_the_changeable_ones_is_refused() {
    let r = rig("unknown").await;
    let reply: String = r.proxy.call("ChangeSection", &("secrets", "x")).await.unwrap();
    let v: serde_json::Value = serde_json::from_str(&reply).unwrap();
    assert_eq!(v["ok"], false, "{reply}");
    assert!(v["error"].as_str().unwrap().contains("cannot be changed"), "{reply}");
    assert!(r.seen.lock().unwrap().is_empty());
    assert!(!r.root.join(".staged/secrets").exists(), "nothing was staged");
}

// ---- N-940g level 3: the whole desktop

fn plasma_reads(r: &Rig) -> Option<String> {
    fs::read_to_string(r.root.with_file_name("plasmoids").join("org.nisse.columns/contents/ui/main.qml")).ok()
}

fn restarts(r: &Rig) -> usize {
    fs::read_to_string(r.root.with_file_name("calls")).unwrap_or_default().lines().filter(|l| l.contains(" restart ")).count()
}

#[tokio::test]
async fn the_desktop_itself_is_changed_started_again_and_put_back_by_a_no() {
    let r = rig("shell").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let reply: String = r.proxy.call("ChangeSection", &("shell", "Put a clock in the middle")).await.unwrap();
    assert!(reply.contains("true"), "{reply}");
    let signal = tokio::time::timeout(Duration::from_secs(40), ready.next()).await.expect("ChangeReady").unwrap();
    assert_eq!(signal.body().deserialize::<(String, u32)>().unwrap(), ("shell".into(), 30));
    assert_eq!(plasma_reads(&r).as_deref(), Some("Mine {}"));
    assert_eq!(restarts(&r), 1);
    {
        let seen = r.seen.lock().unwrap();
        assert!(seen[0].0.contains("main.qml") && seen[0].0.contains("Put a clock in the middle"));
        assert!(seen[0].1.as_deref().unwrap().ends_with(".staged/shell"));
    }
    assert!(r.proxy.call::<_, _, bool>("KeepChange", &(false,)).await.unwrap());
    assert_eq!(plasma_reads(&r), None, "Plasma finds nisse's own again");
    assert_eq!(restarts(&r), 2);
}

#[tokio::test]
async fn a_kept_desktop_stays_and_undo_takes_it_away() {
    let r = rig("shellkeep").await;
    let mut ready = r.proxy.receive_signal("ChangeReady").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("shell", "x")).await.unwrap();
    tokio::time::timeout(Duration::from_secs(40), ready.next()).await.expect("ChangeReady").unwrap();
    assert!(r.proxy.call::<_, _, bool>("KeepChange", &(true,)).await.unwrap());
    assert_eq!((plasma_reads(&r).as_deref(), restarts(&r)), (Some("Mine {}"), 1), "a yes starts nothing again");
    assert!(r.proxy.call::<_, _, bool>("UndoChange", &("shell",)).await.unwrap());
    assert_eq!((plasma_reads(&r), restarts(&r)), (None, 2));
}

#[tokio::test]
async fn a_desktop_that_does_not_load_is_never_offered() {
    let r = rig("shellbroken").await;
    fs::write(r.root.with_file_name("journal"), format!("file://{}/contents/ui/main.qml:3 Mine is not a type\n", r.root.with_file_name("plasmoids").join("org.nisse.columns").display())).unwrap();
    let mut reverted = r.proxy.receive_signal("ChangeReverted").await.unwrap();
    let _: String = r.proxy.call("ChangeSection", &("shell", "x")).await.unwrap();
    let signal = tokio::time::timeout(Duration::from_secs(20), reverted.next()).await.expect("ChangeReverted").unwrap();
    let (section, why): (String, String) = signal.body().deserialize().unwrap();
    assert_eq!(section, "shell");
    assert!(why.contains("main.qml:3 Mine is not a type"), "{why}");
    assert_eq!((plasma_reads(&r), restarts(&r)), (None, 2));
    assert!(!r.proxy.call::<_, _, bool>("KeepChange", &(true,)).await.unwrap(), "nothing waits for an answer");
}
