// SPDX-License-Identifier: GPL-2.0-or-later
//! Talking to the screen service (ledger N-621): that the kill switch was turned on or off, and that an approval is
//! waiting. The service is machine-wide and keeps its own flags; it takes a release, and word about approvals, only from
//! root or from this program. And the other way: the file it touches while this account's AI uses the screen.

use std::io::ErrorKind;
use std::path::{Path, PathBuf};
use std::time::Duration;

use serde_json::{json, Value};
use tokio::io::{AsyncBufReadExt, AsyncWriteExt, BufReader};
use tokio::net::UnixStream;

pub const SOCKET: &str = "/run/nisse-screen/sock";
/// How long after the last mark the screen still counts as in use.
const IN_USE: Duration = Duration::from_secs(5);
/// The service may have to be started by this connection.
const WAIT: Duration = Duration::from_secs(10);

/// One request and its answer. A computer without the service (nothing at `socket`, or nothing listening) is not an
/// error: there is no screen control there to stop.
pub async fn tell_stop(socket: &Path, engaged: bool) -> Result<(), String> {
    tell(socket, json!({ "id": 1, "op": "stop", "engaged": engaged })).await
}

/// Whether one of this account's approvals is waiting: while it is, the AI may look but not click or type.
pub async fn tell_approvals(socket: &Path, waiting: bool) -> Result<(), String> {
    tell(socket, json!({ "id": 1, "op": "approvals", "waiting": waiting })).await
}

/// Where the service marks that this account's AI is using the screen. The account is the one this process runs as.
pub fn mark_path() -> Option<PathBuf> {
    use std::os::unix::fs::MetadataExt;
    let uid = std::fs::metadata("/proc/self").ok()?.uid();
    Some(PathBuf::from(format!("/run/nisse-screen/active/{uid}")))
}

/// Whether the mark was touched in the last few seconds.
pub fn in_use(mark: &Path) -> bool {
    std::fs::metadata(mark)
        .and_then(|m| m.modified())
        .is_ok_and(|at| at.elapsed().map_or(true, |ago| ago < IN_USE))
}

async fn tell(socket: &Path, request: Value) -> Result<(), String> {
    tokio::time::timeout(WAIT, exchange(socket, request))
        .await
        .unwrap_or_else(|_| Err("the screen service did not answer".into()))
}

async fn exchange(socket: &Path, request: Value) -> Result<(), String> {
    let stream = match UnixStream::connect(socket).await {
        Ok(stream) => stream,
        Err(error) if matches!(error.kind(), ErrorKind::NotFound | ErrorKind::ConnectionRefused) => return Ok(()),
        Err(error) => return Err(format!("the screen service cannot be reached: {error}")),
    };
    let (read, mut write) = stream.into_split();
    write
        .write_all(format!("{request}\n").as_bytes())
        .await
        .map_err(|e| format!("the screen service cannot be told: {e}"))?;
    let mut line = String::new();
    BufReader::new(read)
        .read_line(&mut line)
        .await
        .map_err(|e| format!("the screen service did not answer: {e}"))?;
    let answer: Value = serde_json::from_str(&line).map_err(|_| "the screen service's answer makes no sense")?;
    if answer["ok"].as_bool() == Some(true) {
        Ok(())
    } else {
        let why = answer["error"]["message"].as_str().unwrap_or("no reason given");
        Err(format!("the screen service refused: {why}"))
    }
}
