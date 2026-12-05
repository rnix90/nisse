// SPDX-License-Identifier: GPL-2.0-or-later
//! Telling the screen service (ledger N-621) that the kill switch was turned on or off. The service is machine-wide and
//! keeps its own stop flag. It lets a release come only from root or from this program.

use std::io::ErrorKind;
use std::path::Path;
use std::time::Duration;

use serde_json::{json, Value};
use tokio::io::{AsyncBufReadExt, AsyncWriteExt, BufReader};
use tokio::net::UnixStream;

pub const SOCKET: &str = "/run/nisse-screen/sock";
/// The service may have to be started by this connection.
const WAIT: Duration = Duration::from_secs(10);

/// One request and its answer. A computer without the service (nothing at `socket`, or nothing listening) is not an
/// error: there is no screen control there to stop.
pub async fn tell_stop(socket: &Path, engaged: bool) -> Result<(), String> {
    tokio::time::timeout(WAIT, exchange(socket, engaged))
        .await
        .unwrap_or_else(|_| Err("the screen service did not answer".into()))
}

async fn exchange(socket: &Path, engaged: bool) -> Result<(), String> {
    let stream = match UnixStream::connect(socket).await {
        Ok(stream) => stream,
        Err(error) if matches!(error.kind(), ErrorKind::NotFound | ErrorKind::ConnectionRefused) => return Ok(()),
        Err(error) => return Err(format!("the screen service cannot be reached: {error}")),
    };
    let (read, mut write) = stream.into_split();
    let request = format!("{}\n", json!({ "id": 1, "op": "stop", "engaged": engaged }));
    write
        .write_all(request.as_bytes())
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
