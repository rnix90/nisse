// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 7: the items of the AI Native shell's Actions column over D-Bus: list them, archive or move them, undo, and the signal that says something changed.
use std::fs;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};
use std::time::Duration;

use futures_util::StreamExt;
use nisse_daemon::dbus::{forward_inbox_signals, Daemon};
use nisse_daemon::runner::FakeRunner;
use nisse_inbox::{item_id, Item, Kind, State, Store};
use nisse_proto::{InboxItem, InboxState};
use zbus::Proxy;

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-inbox-dbus-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn item(text: &str, at_ms: u64) -> Item {
    Item { id: item_id("Teams", "Dana", at_ms, text), source: "Teams".into(), sender: "Dana".into(), summary: text.into(), at_ms, state: State::New, kind: Kind::Message, decided_ms: 0, label: None }
}

async fn rig(name: &str, with_inbox: bool) -> (Proxy<'static>, Arc<Mutex<Store>>, tokio::sync::mpsc::UnboundedSender<()>, String) {
    let dir = scratch(name);
    let store = Arc::new(Mutex::new(Store::open(&dir.join("inbox")).unwrap()));
    let first = item("Standup in 10 minutes", 1000);
    store.lock().unwrap().add(first.clone());
    let mut daemon = Daemon::new(Arc::new(FakeRunner), dir.join("backends.toml"), dir.join("audit.jsonl"));
    if with_inbox {
        daemon = daemon.with_inbox(Arc::clone(&store));
    }
    let (a, b) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(a).server(zbus::Guid::generate()).unwrap().p2p().serve_at(PATH, daemon).unwrap().build();
    let client = zbus::connection::Builder::unix_stream(b).p2p().build();
    let (server, client) = tokio::try_join!(server, client).unwrap();
    let (tx, rx) = tokio::sync::mpsc::unbounded_channel();
    forward_inbox_signals(&server, rx).await.unwrap();
    // keep the server connection alive for the length of the test
    Box::leak(Box::new(server));
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    Box::leak(Box::new(client));
    (proxy, store, tx, first.id)
}

async fn list(proxy: &Proxy<'_>, states: &str) -> Vec<InboxItem> {
    let json: String = proxy.call("ListItems", &(states,)).await.unwrap();
    serde_json::from_str(&json).unwrap()
}

#[tokio::test]
async fn list_items_returns_the_contract_json_for_the_states_asked() {
    let (proxy, _store, _tx, id) = rig("list", true).await;
    let new = list(&proxy, "[\"new\"]").await;
    assert_eq!(new.len(), 1);
    assert_eq!((new[0].id.as_str(), new[0].sender.as_str(), new[0].state), (id.as_str(), "Dana", InboxState::New));
    assert!(list(&proxy, "[\"archived\"]").await.is_empty());
    assert_eq!(list(&proxy, "").await.len(), 1, "no states given means the new ones");
    assert_eq!(list(&proxy, "not json").await.len(), 1, "an unreadable list means the new ones too");
}

#[tokio::test]
async fn archiving_signals_hides_the_item_and_undo_brings_it_back() {
    let (proxy, _store, _tx, id) = rig("archive", true).await;
    let mut changed = proxy.receive_signal("ItemsChanged").await.unwrap();
    let ok: bool = proxy.call("SetItemState", &(id.as_str(), "archived")).await.unwrap();
    assert!(ok);
    tokio::time::timeout(Duration::from_secs(5), changed.next()).await.expect("no ItemsChanged").unwrap();
    assert!(list(&proxy, "[\"new\"]").await.is_empty());
    assert_eq!(list(&proxy, "[\"archived\"]").await.len(), 1);
    let undone: String = proxy.call("UndoLastItemChange", &()).await.unwrap();
    assert_eq!(undone, id);
    tokio::time::timeout(Duration::from_secs(5), changed.next()).await.expect("no ItemsChanged after undo").unwrap();
    assert_eq!(list(&proxy, "[\"new\"]").await.len(), 1);
    let nothing: String = proxy.call("UndoLastItemChange", &()).await.unwrap();
    assert_eq!(nothing, "", "nothing left to undo");
}

#[tokio::test]
async fn an_unknown_item_or_state_is_refused_not_fatal() {
    let (proxy, _store, _tx, id) = rig("refuse", true).await;
    let ok: bool = proxy.call("SetItemState", &("nope", "archived")).await.unwrap();
    assert!(!ok);
    let ok: bool = proxy.call("SetItemState", &(id.as_str(), "deleted")).await.unwrap();
    assert!(!ok);
    assert_eq!(list(&proxy, "[\"new\"]").await.len(), 1);
}

#[tokio::test]
async fn the_monitor_channel_becomes_the_signal() {
    let (proxy, store, tx, _id) = rig("monitor", true).await;
    let mut changed = proxy.receive_signal("ItemsChanged").await.unwrap();
    store.lock().unwrap().add(item("Lunch?", 2000));
    tx.send(()).unwrap();
    tokio::time::timeout(Duration::from_secs(5), changed.next()).await.expect("no ItemsChanged from the monitor's message").unwrap();
    assert_eq!(list(&proxy, "[\"new\"]").await.len(), 2);
}

#[tokio::test]
async fn a_daemon_without_an_inbox_answers_with_nothing() {
    let (proxy, _store, _tx, id) = rig("none", false).await;
    assert!(list(&proxy, "[\"new\"]").await.is_empty());
    let ok: bool = proxy.call("SetItemState", &(id.as_str(), "archived")).await.unwrap();
    assert!(!ok);
}
