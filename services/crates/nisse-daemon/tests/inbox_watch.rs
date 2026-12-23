// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 10: the watch list over D-Bus. The person's button and the AI (asked by the person) use the same two calls; both are recorded in the audit log.
use std::fs;
use std::path::PathBuf;
use std::sync::{Arc, Mutex};

use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::FakeRunner;
use nisse_inbox::watchlist::WatchList;
use zbus::Proxy;

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-watch-dbus-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

async fn rig(name: &str, with_list: bool) -> (Proxy<'static>, PathBuf) {
    let dir = scratch(name);
    let mut daemon = Daemon::new(Arc::new(FakeRunner), dir.join("backends.toml"), dir.join("audit.jsonl"));
    if with_list {
        daemon = daemon.with_watchlist(Arc::new(Mutex::new(WatchList::open(&dir.join("inbox")).unwrap()))).with_watch_choice(dir.join("inbox").join("cloud-watching"));
    }
    let (a, b) = tokio::net::UnixStream::pair().unwrap();
    let server = zbus::connection::Builder::unix_stream(a).server(zbus::Guid::generate()).unwrap().p2p().serve_at(PATH, daemon).unwrap().build();
    let client = zbus::connection::Builder::unix_stream(b).p2p().build();
    let (server, client) = tokio::try_join!(server, client).unwrap();
    Box::leak(Box::new(server));
    let proxy = Proxy::new(&client, NAME, PATH, NAME).await.unwrap();
    Box::leak(Box::new(client));
    (proxy, dir)
}

async fn watched(proxy: &Proxy<'_>) -> Vec<String> {
    let json: String = proxy.call("ListWatched", &()).await.unwrap();
    serde_json::from_str(&json).unwrap()
}

#[tokio::test]
async fn the_ai_route_adds_an_app_and_the_person_can_remove_it() {
    let (proxy, dir) = rig("add", true).await;
    assert!(watched(&proxy).await.is_empty());
    assert!(proxy.call::<_, _, bool>("WatchApp", &("org.kde.kmail2",)).await.unwrap());
    assert!(proxy.call::<_, _, bool>("WatchApp", &("com.microsoft.teams",)).await.unwrap());
    assert_eq!(watched(&proxy).await, vec!["com.microsoft.teams".to_string(), "org.kde.kmail2".to_string()]);
    assert!(proxy.call::<_, _, bool>("UnwatchApp", &("com.microsoft.teams",)).await.unwrap());
    assert_eq!(watched(&proxy).await, vec!["org.kde.kmail2".to_string()]);
    assert_eq!(WatchList::open(&dir.join("inbox")).unwrap().list(), vec!["org.kde.kmail2".to_string()], "kept on disk");
    let audit = fs::read_to_string(dir.join("audit.jsonl")).unwrap();
    assert_eq!(audit.matches("\"kind\":\"watch-app\"").count(), 2, "both adds are recorded");
    assert_eq!(audit.matches("\"kind\":\"unwatch-app\"").count(), 1);
}

#[tokio::test]
async fn a_bad_app_id_is_refused_and_nothing_is_recorded() {
    let (proxy, dir) = rig("bad", true).await;
    assert!(!proxy.call::<_, _, bool>("WatchApp", &("has space",)).await.unwrap());
    assert!(!proxy.call::<_, _, bool>("WatchApp", &("",)).await.unwrap());
    assert!(watched(&proxy).await.is_empty());
    assert!(!fs::read_to_string(dir.join("audit.jsonl")).unwrap_or_default().contains("watch-app"));
}

#[tokio::test]
async fn without_a_list_nothing_is_watched() {
    let (proxy, _dir) = rig("none", false).await;
    assert!(!proxy.call::<_, _, bool>("WatchApp", &("org.kde.kmail2",)).await.unwrap());
    assert!(watched(&proxy).await.is_empty());
}

#[tokio::test]
async fn a_small_computer_asks_once_and_the_answer_decides_who_reads() {
    // no local model in this rig, so the computer counts as small
    let (proxy, dir) = rig("mode", true).await;
    assert_eq!(proxy.call::<_, _, String>("GetWatchMode", &()).await.unwrap(), "ask", "nothing is read until the person has been asked");
    assert!(proxy.call::<_, _, bool>("SetCloudWatching", &(true,)).await.unwrap());
    assert_eq!(proxy.call::<_, _, String>("GetWatchMode", &()).await.unwrap(), "cloud");
    assert!(proxy.call::<_, _, bool>("SetCloudWatching", &(false,)).await.unwrap());
    assert_eq!(proxy.call::<_, _, String>("GetWatchMode", &()).await.unwrap(), "off", "a no and no local model: notifications only");
    assert_eq!(fs::read_to_string(dir.join("inbox/cloud-watching")).unwrap(), "no", "kept, so it is not asked again");
    let audit = fs::read_to_string(dir.join("audit.jsonl")).unwrap();
    assert_eq!(audit.matches("\"kind\":\"cloud-watching\"").count(), 2, "both answers are recorded");
}
