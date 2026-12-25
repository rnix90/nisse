// SPDX-License-Identifier: GPL-2.0-or-later
//! N-923f: a computer that has never been online has no Claude Code, and its packed-in model answers all the same.
use std::sync::{Arc, Mutex};
use std::time::Duration;

use nisse_config::{Authority, BackendKind};
use nisse_daemon::backend::{NetworkProber, Prober};
use nisse_daemon::runner::{AgentRunner, ClaudeCliRunner, RunEvent, RunRequest, NOT_INSTALLED};
use serde_json::{json, Value};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::TcpListener;
use tokio::sync::mpsc;

/// A stand-in Ollama: answers each request with the given body after the head and keeps what it was asked.
async fn ollama(status: &'static str, body: &'static str, delay: Duration) -> (String, Arc<Mutex<Vec<Value>>>) {
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let url = format!("http://{}", listener.local_addr().unwrap());
    let asked = Arc::new(Mutex::new(Vec::new()));
    let seen = Arc::clone(&asked);
    tokio::spawn(async move {
        loop {
            let (mut s, _) = listener.accept().await.unwrap();
            let seen = Arc::clone(&seen);
            tokio::spawn(async move {
                let mut raw = Vec::new();
                let mut buf = [0u8; 4096];
                loop {
                    let n = s.read(&mut buf).await.unwrap_or(0);
                    raw.extend_from_slice(&buf[..n]);
                    let text = String::from_utf8_lossy(&raw).to_string();
                    let Some((head, sent)) = text.split_once("\r\n\r\n") else {
                        if n == 0 { return }
                        continue;
                    };
                    let want: usize = head.lines().find_map(|l| l.strip_prefix("Content-Length: ")).map_or(0, |v| v.parse().unwrap());
                    if sent.len() >= want {
                        if want > 0 {
                            seen.lock().unwrap().push(serde_json::from_str(sent).unwrap());
                        }
                        break;
                    }
                }
                tokio::time::sleep(delay).await;
                let _ = s.write_all(format!("HTTP/1.0 {status}\r\nContent-Type: application/x-ndjson\r\n\r\n{body}").as_bytes()).await;
            });
        }
    });
    (url, asked)
}

fn request(url: &str, session: &str, prompt: &str, chat_only: bool) -> RunRequest {
    RunRequest {
        session_id: session.into(),
        prompt: prompt.into(),
        env: vec![("ANTHROPIC_BASE_URL".into(), url.into())],
        resume: false,
        authority: Authority::Autonomous,
        approvals: None,
        kind: BackendKind::Ollama,
        model: Some("qwen3-vl:2b-instruct".into()),
        chat_only,
    }
}

async fn run(runner: &ClaudeCliRunner, req: RunRequest) -> Vec<RunEvent> {
    let (tx, mut rx) = mpsc::channel(64);
    let read = async {
        let mut out = Vec::new();
        while let Some(e) = rx.recv().await {
            out.push(e);
        }
        out
    };
    tokio::time::timeout(Duration::from_secs(10), async { tokio::join!(runner.run(req, tx), read).1 }).await.expect("hung")
}

fn no_claude() -> ClaudeCliRunner {
    ClaudeCliRunner::new().with_binary("/nonexistent/claude")
}

const HELLO: &str = "{\"message\":{\"role\":\"assistant\",\"content\":\"It is \"},\"done\":false}\n{\"message\":{\"content\":\"Paris.\"},\"done\":false}\n{\"message\":{\"content\":\"\"},\"done\":true}\n";

#[tokio::test]
async fn without_claude_code_the_local_model_answers_and_remembers() {
    let (url, asked) = ollama("200 OK", HELLO, Duration::ZERO).await;
    let runner = no_claude();
    let events = run(&runner, request(&url, "s1", "What is the capital of France?", true)).await;
    assert_eq!(events, [RunEvent::Text("It is ".into()), RunEvent::Text("Paris.".into()), RunEvent::Done], "no Started: Claude Code has no such session to resume later");
    run(&runner, request(&url, "s1", "And of Spain?", true)).await;
    run(&runner, request(&url, "s2", "Hello", true)).await;
    let asked = asked.lock().unwrap();
    assert_eq!(asked[0]["model"], "qwen3-vl:2b-instruct");
    let said: Vec<&str> = asked[1]["messages"].as_array().unwrap().iter().map(|m| m["content"].as_str().unwrap()).collect();
    assert!(said[0].contains("cannot run tools"), "the same words as the trimmed Claude Code gets");
    assert_eq!(said[1..], ["What is the capital of France?", "It is Paris.", "And of Spain?"]);
    assert_eq!(asked[2]["messages"].as_array().unwrap().len(), 2, "another chat knows nothing of the first");
}

#[tokio::test]
async fn a_long_chat_tells_only_what_fits() {
    let (url, asked) = ollama("200 OK", HELLO, Duration::ZERO).await;
    let runner = no_claude();
    for n in 0..5 {
        run(&runner, request(&url, "s", &format!("{n}{}", "x".repeat(2500)), true)).await;
    }
    let asked = asked.lock().unwrap();
    let last = asked[4]["messages"].as_array().unwrap();
    assert_eq!(last.len(), 1 + 2 * 2 + 1);
    assert!(last[1]["content"].as_str().unwrap().starts_with('2'), "the newest are kept");
}

#[tokio::test]
async fn a_model_that_fails_says_why_in_words() {
    let (url, _) = ollama("404 Not Found", "{\"error\":\"model not found\"}\n", Duration::ZERO).await;
    let events = run(&no_claude(), request(&url, "s", "hi", true)).await;
    assert_eq!(events, [RunEvent::Error("The local model did not answer (model not found).".into()), RunEvent::Done]);
    let (url, _) = ollama("200 OK", "{\"message\":{\"content\":\"It\"},\"done\":false}\n", Duration::ZERO).await;
    let events = run(&no_claude(), request(&url, "s", "hi", true)).await;
    assert_eq!(events[1], RunEvent::Error("The local model did not answer (it stopped in the middle).".into()));
}

#[tokio::test]
async fn only_a_chat_with_the_local_model_goes_this_way() {
    let (url, asked) = ollama("200 OK", HELLO, Duration::ZERO).await;
    let events = run(&no_claude(), request(&url, "s", "hi", false)).await;
    assert_eq!(events, [RunEvent::Error(NOT_INSTALLED.into()), RunEvent::Done], "a turn with tools needs Claude Code");
    let mut cloud = request(&url, "s", "hi", true);
    cloud.kind = BackendKind::Max;
    assert_eq!(run(&no_claude(), cloud).await[0], RunEvent::Error(NOT_INSTALLED.into()));
    assert!(asked.lock().unwrap().is_empty());
}

// The packed-in server starts on the first connection, which takes many seconds on a small computer: that is not "away".
#[tokio::test]
async fn a_local_server_that_is_still_starting_is_waited_for() {
    let (url, _) = ollama("200 OK", "{}", Duration::from_millis(600)).await;
    let backend: nisse_config::Backend = serde_json::from_value(json!({ "name": "local", "kind": "ollama", "base_url": url, "model": "m" })).unwrap();
    let short = Duration::from_millis(200);
    assert!(!NetworkProber::new(short).reachable(&backend).await);
    assert!(NetworkProber::new(short).with_starting(Duration::from_secs(5)).reachable(&backend).await);
}

#[test]
fn a_late_answer_about_the_internet_leaves_things_as_they_were() {
    use nisse_daemon::backend::connectivity_after;
    assert!(!connectivity_after(Err(()), Some(false)), "offline stays offline on a busy computer");
    assert!(connectivity_after(Err(()), Some(true)));
    assert!(connectivity_after(Err(()), None), "nothing known: online");
    assert!(connectivity_after(Ok(None), Some(false)), "no NetworkManager: online");
    assert!(!connectivity_after(Ok(Some(1)), Some(true)));
    assert!(connectivity_after(Ok(Some(4)), Some(false)));
}

fn said(events: &[RunEvent]) -> String {
    events.iter().filter_map(|e| if let RunEvent::Text(t) = e { Some(t.as_str()) } else { None }).collect()
}

fn line(text: &str) -> String {
    json!({ "message": { "content": text }, "done": false }).to_string() + "\n"
}

// Found on the trial image of 2026-12-25: asked to read the screen, the small model wrote "h" on line after line. Nothing would have ended that but the person.
#[tokio::test]
async fn a_model_that_repeats_itself_is_stopped() {
    let body: &'static str = Box::leak((line("The words are:\n") + &line("h\n").repeat(500) + "{\"done\":true}\n").into_boxed_str());
    let (url, asked) = ollama("200 OK", body, Duration::ZERO).await;
    let runner = no_claude();
    let events = run(&runner, request(&url, "loop", "Read the screen.", true)).await;
    let text = said(&events);
    assert!(text.starts_with("The words are:\nh\n"), "{text}");
    assert!(text.matches("h\n").count() < 30, "{} times", text.matches("h\n").count());
    assert!(text.ends_with("\n\nThe local model began to repeat itself, so nisse stopped it."), "{text}");
    assert!(matches!(events.last(), Some(RunEvent::Done)));
    // the loop is not told to the model again: it would only start over
    run(&runner, request(&url, "loop", "And now?", true)).await;
    let told = asked.lock().unwrap()[1]["messages"][2]["content"].as_str().unwrap().to_string();
    assert_eq!(told, "The words are:\nh");
}

#[tokio::test]
async fn lines_that_differ_and_short_repeats_are_an_answer() {
    let list: String = (1..60).map(|n| line(&format!("{n}. item\n"))).collect();
    let body: &'static str = Box::leak((list + &line("ha\n").repeat(5) + &line("\n").repeat(5) + "{\"done\":true}\n").into_boxed_str());
    let (url, _) = ollama("200 OK", body, Duration::ZERO).await;
    let text = said(&run(&no_claude(), request(&url, "list", "Count.", true)).await);
    assert!(text.contains("59. item") && !text.contains("repeat itself"), "{text}");
}

#[tokio::test]
async fn an_answer_has_a_limit_and_says_when_it_reached_it() {
    let body: &'static str = Box::leak((line("Once upon a time") + "{\"done\":true,\"done_reason\":\"length\"}\n").into_boxed_str());
    let (url, asked) = ollama("200 OK", body, Duration::ZERO).await;
    let text = said(&run(&no_claude(), request(&url, "long", "Tell a story.", true)).await);
    let limit = asked.lock().unwrap()[0]["options"]["num_predict"].as_i64().unwrap_or(-1);
    assert!((500..4096).contains(&limit), "{limit}: without one the model may write for ever");
    assert_eq!(text, "Once upon a time\n\nThis is as long as the local model's answers get. Ask it to go on for more.");
}
