// SPDX-License-Identifier: GPL-2.0-or-later
//! The kill switch reaches the screen service (ledger N-621). The service here is a fake that reads requests with the
//! real service's own types.

use std::fs;
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};

use nisse_daemon::dbus::Daemon;
use nisse_daemon::runner::FakeRunner;
use nisse_screen::proto::{decode_line, encode_line, ErrorKind, Op, Request, Response};
use tokio::io::{AsyncBufReadExt, AsyncWriteExt, BufReader};
use zbus::{Connection, Proxy};

const PATH: &str = "/org/nisse/Daemon1";
const NAME: &str = "org.nisse.Daemon1";

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-screenstop-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// Listens like the screen service, records what it is told and answers yes, or refuses.
fn fake_service(socket: &Path, refuse: bool) -> Arc<Mutex<Vec<Op>>> {
    refusing(socket, if refuse { usize::MAX } else { 0 })
}

/// The same, refusing only the first `refusals` requests.
fn refusing(socket: &Path, mut refusals: usize) -> Arc<Mutex<Vec<Op>>> {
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
            let answer = if refusals > 0 {
                refusals -= 1;
                Response::err(request.id, ErrorKind::NotAllowed, "no")
            } else {
                Response::ok_with(request.id, serde_json::json!({}))
            };
            write.write_all(encode_line(&answer).as_bytes()).await.unwrap();
        }
    });
    heard
}

fn daemon(dir: &Path, socket: &Path) -> Daemon {
    Daemon::new(Arc::new(FakeRunner), dir.join("backends.toml"), dir.join("audit.jsonl"))
        .with_killswitch_file(dir.join("killswitch.json"))
        .with_screen_socket(socket.to_path_buf())
}

struct Client {
    _server: Connection,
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
    Client { _server: server, proxy }
}

async fn engage(client: &Client) -> String {
    client
        .proxy
        .call("EngageKillSwitch", &("desktop", "why"))
        .await
        .unwrap()
}

async fn release(client: &Client) -> String {
    client.proxy.call("ReleaseKillSwitch", &("desktop",)).await.unwrap()
}

fn audit(dir: &Path) -> String {
    fs::read_to_string(dir.join("audit.jsonl")).unwrap_or_default()
}

fn stop(engaged: bool) -> Op {
    Op::Stop { engaged }
}

#[tokio::test]
async fn turning_the_switch_on_and_off_reaches_the_screen_service() {
    let dir = scratch("onoff");
    let socket = dir.join("sock");
    let heard = fake_service(&socket, false);
    let client = serve(daemon(&dir, &socket)).await;
    engage(&client).await;
    assert_eq!(*heard.lock().unwrap(), [stop(true)]);
    release(&client).await;
    assert_eq!(*heard.lock().unwrap(), [stop(true), stop(false)]);
    assert!(
        !audit(&dir).contains("screen-stop"),
        "nothing failed, so nothing is said"
    );
}

#[tokio::test]
async fn pressing_it_again_tells_the_service_again() {
    // A service that missed it the first time is put right by pressing the switch once more.
    let dir = scratch("again");
    let socket = dir.join("sock");
    let heard = fake_service(&socket, false);
    let client = serve(daemon(&dir, &socket)).await;
    engage(&client).await;
    engage(&client).await;
    assert_eq!(*heard.lock().unwrap(), [stop(true), stop(true)]);
}

#[tokio::test]
async fn the_saved_state_is_sent_when_the_daemon_starts() {
    let dir = scratch("start");
    let socket = dir.join("sock");
    let heard = fake_service(&socket, false);
    daemon(&dir, &socket).sync_screen_stop().await;
    assert_eq!(*heard.lock().unwrap(), [stop(false)]);
    engage(&serve(daemon(&dir, &socket)).await).await;
    heard.lock().unwrap().clear();
    daemon(&dir, &socket).sync_screen_stop().await;
    assert_eq!(*heard.lock().unwrap(), [stop(true)]);
}

#[tokio::test]
async fn a_computer_without_the_service_is_not_an_error() {
    let dir = scratch("absent");
    let client = serve(daemon(&dir, &dir.join("nothing-here"))).await;
    assert!(engage(&client).await.contains("\"engaged\":true"));
    assert!(release(&client).await.contains("\"engaged\":false"));
    assert!(!audit(&dir).contains("screen-stop"));
}

#[tokio::test]
async fn a_service_that_does_not_take_it_is_written_to_the_audit_log() {
    let dir = scratch("refused");
    let socket = dir.join("sock");
    let _heard = fake_service(&socket, true);
    let client = serve(daemon(&dir, &socket)).await;
    let status = engage(&client).await;
    assert!(
        status.contains("\"engaged\":true"),
        "the rest of the switch still works"
    );
    assert!(audit(&dir).contains("screen-stop"), "{}", audit(&dir));
}

#[tokio::test]
async fn a_stop_the_service_did_not_take_is_said_again() {
    let dir = scratch("retry");
    let socket = dir.join("sock");
    let heard = refusing(&socket, 1);
    let client = serve(daemon(&dir, &socket)).await;
    engage(&client).await;
    for _ in 0..80 {
        if heard.lock().unwrap().len() >= 2 {
            break;
        }
        tokio::time::sleep(std::time::Duration::from_millis(100)).await;
    }
    assert_eq!(*heard.lock().unwrap(), [stop(true), stop(true)]);
}
