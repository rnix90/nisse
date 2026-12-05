// SPDX-License-Identifier: GPL-2.0-or-later
//! What the daemon and the screen service tell each other while the AI works (ledger N-621): a waiting approval, so the
//! AI cannot press Approve on itself, and whether the screen is in use, for the indicator.

use std::fs;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime};

use futures_util::StreamExt;
use nisse_daemon::approvals::{ApprovalQueue, NewApproval};
use nisse_daemon::dbus::{end_screen_approvals, forward_screen_approvals, forward_screen_use, Daemon};
use nisse_daemon::runner::FakeRunner;
use nisse_screen::proto::{decode_line, encode_line, ErrorKind, Op, Request, Response};
use tokio::io::{AsyncBufReadExt, AsyncWriteExt, BufReader};
use zbus::{Connection, Proxy};

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-screenuse-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// Listens like the screen service, records what it is told and answers yes.
fn fake_service(socket: &Path) -> Arc<Mutex<Vec<Op>>> {
    failing_service(socket, 0)
}

/// The same, answering the first `fails` requests with a failure.
fn failing_service(socket: &Path, mut fails: u32) -> Arc<Mutex<Vec<Op>>> {
    let heard = Arc::new(Mutex::new(Vec::new()));
    let listener = tokio::net::UnixListener::bind(socket).unwrap();
    let record = Arc::clone(&heard);
    tokio::spawn(async move {
        while let Ok((stream, _)) = listener.accept().await {
            let (read, mut write) = stream.into_split();
            let mut line = String::new();
            BufReader::new(read).read_line(&mut line).await.unwrap();
            let request: Request = decode_line(&line).unwrap();
            record.lock().unwrap().push(request.op);
            let answer = if fails > 0 {
                fails -= 1;
                Response::err(request.id, ErrorKind::Failed, "not now")
            } else {
                Response::ok_with(request.id, serde_json::json!({}))
            };
            write.write_all(encode_line(&answer).as_bytes()).await.unwrap();
        }
    });
    heard
}

fn waiting(waiting: bool) -> Op {
    Op::Approvals { waiting }
}

async fn heard_becomes(heard: &Arc<Mutex<Vec<Op>>>, expected: &[Op]) {
    for _ in 0..100 {
        if heard.lock().unwrap().len() >= expected.len() {
            break;
        }
        tokio::time::sleep(Duration::from_millis(20)).await;
    }
    // A little longer, so that anything said too much is heard as well.
    tokio::time::sleep(Duration::from_millis(100)).await;
    assert_eq!(*heard.lock().unwrap(), expected);
}

fn ask() -> NewApproval {
    NewApproval {
        session: None,
        asked_by: "desktop".into(),
        tool: "Bash".into(),
        summary: "Bash: git push".into(),
        detail: serde_json::json!({}),
    }
}

#[tokio::test]
async fn the_service_is_told_when_an_approval_waits_and_when_none_does() {
    let dir = scratch("approvals");
    let socket = dir.join("sock");
    let heard = fake_service(&socket);
    let queue = Arc::new(ApprovalQueue::in_memory());
    forward_screen_approvals(Arc::clone(&queue), socket);
    // At start it says how things stand, so a "waiting" left by a daemon that died does not stay.
    heard_becomes(&heard, &[waiting(false)]).await;
    let first = queue.request(ask(), 900).await;
    heard_becomes(&heard, &[waiting(false), waiting(true)]).await;
    let second = queue.request(ask(), 900).await;
    queue.decide(&first.id, true, "desktop", "").await.unwrap();
    heard_becomes(&heard, &[waiting(false), waiting(true)]).await;
    queue.decide(&second.id, false, "desktop", "").await.unwrap();
    heard_becomes(&heard, &[waiting(false), waiting(true), waiting(false)]).await;
}

#[tokio::test]
async fn what_the_service_did_not_take_is_said_again_without_waiting_for_a_change() {
    // Otherwise one hiccup would leave the AI free to click while an approval waits.
    let dir = scratch("again");
    let socket = dir.join("sock");
    let heard = failing_service(&socket, 1);
    let queue = Arc::new(ApprovalQueue::in_memory());
    queue.request(ask(), 900).await;
    forward_screen_approvals(Arc::clone(&queue), socket);
    for _ in 0..200 {
        if heard.lock().unwrap().len() >= 2 {
            break;
        }
        tokio::time::sleep(Duration::from_millis(20)).await;
    }
    assert_eq!(*heard.lock().unwrap(), [waiting(true), waiting(true)]);
}

struct Client {
    server: Connection,
    proxy: Proxy<'static>,
}

async fn serve(daemon: Daemon) -> Client {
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
    Client { server, proxy }
}

fn touched(mark: &Path, ago: Duration) {
    let file = fs::OpenOptions::new()
        .write(true)
        .create(true)
        .truncate(false)
        .open(mark)
        .unwrap();
    file.set_modified(SystemTime::now() - ago).unwrap();
}

/// What the next `ScreenUseChanged` says.
async fn next(changes: &mut zbus::proxy::SignalStream<'_>) -> bool {
    let signal = tokio::time::timeout(Duration::from_secs(5), changes.next())
        .await
        .expect("no signal")
        .unwrap();
    signal.body().deserialize::<bool>().unwrap()
}

#[tokio::test]
async fn the_screen_is_in_use_for_a_few_seconds_after_the_service_marks_it() {
    let dir = scratch("use");
    let mark = dir.join("1000");
    let daemon = Daemon::new(Arc::new(FakeRunner), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_screen_mark(mark.clone());
    let client = serve(daemon).await;
    let in_use = || async { client.proxy.call::<_, _, bool>("GetScreenUse", &()).await.unwrap() };
    assert!(!in_use().await, "no mark yet");
    touched(&mark, Duration::from_secs(60));
    assert!(!in_use().await, "an old mark");

    let mut changes = client.proxy.receive_signal("ScreenUseChanged").await.unwrap();
    forward_screen_use(&client.server, mark.clone()).await.unwrap();
    touched(&mark, Duration::ZERO);
    assert!(next(&mut changes).await);
    assert!(in_use().await);
    touched(&mark, Duration::from_secs(60));
    assert!(!next(&mut changes).await);
}

#[tokio::test]
async fn a_daemon_that_is_stopping_takes_back_its_waiting_approval() {
    // Left behind it would keep the AI from pressing anything, the login screen included.
    let dir = scratch("stopping");
    let socket = dir.join("sock");
    let heard = fake_service(&socket);
    end_screen_approvals(&socket).await;
    heard_becomes(&heard, &[waiting(false)]).await;
}
