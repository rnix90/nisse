// SPDX-License-Identifier: GPL-2.0-or-later
//! A stand-in Ollama server: answers each request with what the test says and keeps what it was sent.

use std::io::{BufRead, BufReader, Read, Write};
use std::net::TcpListener;
use std::sync::{Arc, Mutex};

use serde_json::Value;

// Each test binary uses its own part of this.
#[allow(dead_code)]
#[derive(Debug, Clone)]
pub struct Request {
    pub line: String,
    pub body: Value,
}

pub struct StandIn {
    pub url: String,
    pub seen: Arc<Mutex<Vec<Request>>>,
}

/// `answer` is given each request's body and returns the status and the reply body.
pub fn stand_in(answer: impl Fn(&Value) -> (u16, String) + Send + 'static) -> StandIn {
    let listener = TcpListener::bind("127.0.0.1:0").unwrap();
    let url = format!("http://{}", listener.local_addr().unwrap());
    let seen: Arc<Mutex<Vec<Request>>> = Arc::default();
    let kept = Arc::clone(&seen);
    std::thread::spawn(move || {
        for stream in listener.incoming() {
            let Ok(stream) = stream else { return };
            let mut reader = BufReader::new(stream.try_clone().unwrap());
            let mut line = String::new();
            reader.read_line(&mut line).unwrap();
            let mut length = 0;
            loop {
                let mut header = String::new();
                reader.read_line(&mut header).unwrap();
                if header.trim().is_empty() {
                    break;
                }
                if let Some(value) = header.to_ascii_lowercase().strip_prefix("content-length:") {
                    length = value.trim().parse().unwrap();
                }
            }
            let mut body = vec![0; length];
            reader.read_exact(&mut body).unwrap();
            let body: Value = serde_json::from_slice(&body).unwrap_or(Value::Null);
            let (status, reply) = answer(&body);
            kept.lock().unwrap().push(Request {
                line: line.trim().to_string(),
                body,
            });
            let mut stream = stream;
            let _ = write!(
                stream,
                "HTTP/1.1 {status} X\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{reply}",
                reply.len()
            );
        }
    });
    StandIn { url, seen }
}

pub fn said(content: &str) -> (u16, String) {
    (
        200,
        serde_json::json!({ "message": { "role": "assistant", "content": content }, "done": true }).to_string(),
    )
}

/// An address where nothing listens. A port that was free a moment ago is not that: another test's server may take it (the
/// eye test "a stopped model of nisse's is said to be stopped" failed that way once), so it is the first port, which no
/// test server is given and nothing listens on.
pub fn dead_url() -> String {
    "http://127.0.0.1:1".to_string()
}
