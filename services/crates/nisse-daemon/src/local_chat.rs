// SPDX-License-Identifier: GPL-2.0-or-later
//! Talking to the local model without Claude Code (N-923f). The model comes with nisse, but Claude Code is fetched from the internet at the first start: on a computer that has
//! never been online there is no Claude Code, and that is the very computer the packed-in model is for. A chat-only turn then goes straight to Ollama's own `/api/chat`.
//! With Claude Code installed nothing changes: its turns keep the session they belong to.
use std::collections::VecDeque;
use std::sync::Mutex;
use std::time::Duration;

use nisse_config::Backend;
use serde_json::{json, Value};
use tokio::io::{AsyncBufReadExt, AsyncReadExt, AsyncWriteExt, BufReader};
use tokio::net::TcpStream;
use tokio::sync::mpsc::Sender;

use crate::runner::RunEvent;

/// The model loads from the disk before its first word, and a small computer reads slowly.
const QUIET: Duration = Duration::from_secs(300);
/// What is told again of the conversation so far, in characters: the model holds 4096 tokens, and every one is read again each turn.
const MEMORY: usize = 6000;
const SESSIONS: usize = 20;
/// `OllamaEye::ask` has the same number: change both together.
const CONTEXT: u32 = 4096;
/// The longest answer, in tokens: about a thousand words. Ollama itself has no limit, and a small model can fall into a loop that never ends.
const ANSWER: u32 = 1500;
/// So many lines the same, one after the other, are a loop and not an answer.
const SAME_LINES: usize = 12;
const REPEATS: &str = "\n\nThe local model began to repeat itself, so nisse stopped it.";
const TOO_LONG: &str = "\n\nThis is as long as the local model's answers get. Ask it to go on for more.";

/// The answer without its loop, when it ends in one: the last [`SAME_LINES`] whole lines are the same and not empty.
fn before_the_loop(answer: &str) -> Option<&str> {
    let whole = &answer[..answer.rfind('\n')?];
    let mut lines = whole.rsplit('\n').map(str::trim);
    let last = lines.next().filter(|l| !l.is_empty())?;
    let same = 1 + lines.take_while(|l| *l == last).count();
    if same < SAME_LINES {
        return None;
    }
    // up to the end of the first of them
    let extra: usize = whole.rsplit('\n').take(same - 1).map(|l| l.len() + 1).sum();
    Some(&whole[..whole.len() - extra])
}

/// One message and its answer.
type Exchange = (String, String);

/// The conversations held this way since the daemon started.
#[derive(Default)]
pub struct LocalChat {
    sessions: Mutex<VecDeque<(String, Vec<Exchange>)>>,
}

impl LocalChat {
    /// The last exchanges that fit, oldest first.
    fn remembered(&self, session: &str) -> Vec<Exchange> {
        let sessions = self.sessions.lock().unwrap_or_else(|e| e.into_inner());
        let Some((_, all)) = sessions.iter().find(|(id, _)| id == session) else { return Vec::new() };
        let mut room = MEMORY;
        let mut kept: Vec<Exchange> = all
            .iter()
            .rev()
            .take_while(|(q, a)| {
                let size = q.len() + a.len();
                let fits = size <= room;
                room = room.saturating_sub(size);
                fits
            })
            .cloned()
            .collect();
        kept.reverse();
        kept
    }

    fn remember(&self, session: &str, question: String, answer: String) {
        let mut sessions = self.sessions.lock().unwrap_or_else(|e| e.into_inner());
        let mut all = sessions.iter().position(|(id, _)| id == session).and_then(|i| sessions.remove(i)).map(|(_, a)| a).unwrap_or_default();
        all.push((question, answer));
        sessions.push_back((session.to_string(), all));
        if sessions.len() > SESSIONS {
            sessions.pop_front();
        }
    }

    /// Asks the model and passes its answer on as it comes. Every way out sends `Done`.
    pub async fn answer(&self, backend: &Backend, session: &str, system: &str, question: &str, tx: &Sender<RunEvent>) {
        let mut messages = vec![json!({ "role": "system", "content": system })];
        for (q, a) in self.remembered(session) {
            messages.push(json!({ "role": "user", "content": q }));
            messages.push(json!({ "role": "assistant", "content": a }));
        }
        messages.push(json!({ "role": "user", "content": question }));
        let ask = json!({ "model": backend.model, "messages": messages, "stream": true, "options": { "num_ctx": CONTEXT, "num_predict": ANSWER } });
        match stream(backend, &ask.to_string(), tx).await {
            Ok(answer) => self.remember(session, question.to_string(), answer),
            Err(why) => {
                let _ = tx.send(RunEvent::Error(format!("The local model did not answer ({why})."))).await;
            }
        }
        let _ = tx.send(RunEvent::Done).await;
    }
}

/// One question and its answer, with nothing remembered and the most likely words: what the watcher asks about windows. The answer is short by nature.
pub async fn once(backend: &Backend, question: &str) -> Result<String, String> {
    let options = json!({ "num_ctx": CONTEXT, "num_predict": 700, "temperature": 0 });
    let ask = json!({ "model": backend.model, "messages": [{ "role": "user", "content": question }], "stream": true, "options": options }).to_string();
    let (tx, mut rx) = tokio::sync::mpsc::channel(64);
    let asked = async move { stream(backend, &ask, &tx).await }; // the sender ends with it, and so does the receiver
    let (answer, ()) = tokio::join!(asked, async { while rx.recv().await.is_some() {} });
    answer
}

async fn stream(backend: &Backend, body: &str, tx: &Sender<RunEvent>) -> Result<String, String> {
    let endpoint = backend.endpoint().filter(|e| !e.tls).ok_or("its address is not a plain http one")?;
    let mut socket = TcpStream::connect((endpoint.host.as_str(), endpoint.port)).await.map_err(|e| e.to_string())?;
    // HTTP/1.0: the answer is plain lines until the server closes, with no chunk sizes in between
    let head = format!(
        "POST /api/chat HTTP/1.0\r\nHost: {}\r\nUser-Agent: nisse\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n",
        endpoint.host,
        body.len()
    );
    socket.write_all(head.as_bytes()).await.map_err(|e| e.to_string())?;
    socket.write_all(body.as_bytes()).await.map_err(|e| e.to_string())?;
    // an answer is a few thousand words at most: never without bound
    let mut lines = BufReader::new(socket.take(16 * 1024 * 1024)).lines();
    let mut next = async || match tokio::time::timeout(QUIET, lines.next_line()).await {
        Err(_) => Err(format!("nothing came for {} minutes", QUIET.as_secs() / 60)),
        Ok(Err(e)) => Err(e.to_string()),
        Ok(Ok(line)) => Ok(line),
    };
    let status = next().await?.ok_or("it closed the connection")?;
    while next().await?.is_some_and(|l| !l.is_empty()) {}
    let mut answer = String::new();
    while let Some(line) = next().await? {
        let Ok(v) = serde_json::from_str::<Value>(&line) else { continue };
        if let Some(why) = v["error"].as_str() {
            return Err(why.to_string());
        }
        if let Some(text) = v["message"]["content"].as_str().filter(|t| !t.is_empty()) {
            answer.push_str(text);
            if tx.send(RunEvent::Text(text.to_string())).await.is_err() {
                return Ok(answer); // stopped by the person: closing the connection stops the model
            }
            if let Some(kept) = text.contains('\n').then(|| before_the_loop(&answer)).flatten() {
                let _ = tx.send(RunEvent::Text(REPEATS.to_string())).await;
                return Ok(kept.to_string());
            }
        }
        if v["done"].as_bool() == Some(true) {
            if v["done_reason"] == "length" && !answer.is_empty() {
                let _ = tx.send(RunEvent::Text(TOO_LONG.to_string())).await;
            }
            return if answer.is_empty() { Err("it said nothing".into()) } else { Ok(answer) };
        }
    }
    Err(if status.contains(" 200") { "it stopped in the middle".to_string() } else { status })
}
