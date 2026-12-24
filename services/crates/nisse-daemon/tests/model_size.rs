// SPDX-License-Identifier: GPL-2.0-or-later
//! N-923k: how big a model is (Ollama's `/api/show`), and whether a turn on an Ollama backend may use tools because of it. Proven against a stand-in
//! Ollama (a plain TCP server that answers like Ollama's JSON replies).
use std::sync::atomic::{AtomicUsize, Ordering};
use std::sync::Arc;
use std::time::Duration;

use nisse_config::{Backend, BackendKind};
use nisse_daemon::backend::{HealthOptions, NetworkProber, OllamaSizer, Resolver, Sizer};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::TcpListener;

/// A server that answers every request with `reply` (a whole HTTP response) and counts them; the request text is kept.
async fn server(reply: String) -> (u16, Arc<AtomicUsize>, Arc<std::sync::Mutex<Vec<String>>>) {
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let port = listener.local_addr().unwrap().port();
    let hits = Arc::new(AtomicUsize::new(0));
    let seen = Arc::new(std::sync::Mutex::new(Vec::new()));
    let (h, s) = (hits.clone(), seen.clone());
    tokio::spawn(async move {
        loop {
            let Ok((mut sock, _)) = listener.accept().await else { return };
            let (reply, h, s) = (reply.clone(), h.clone(), s.clone());
            tokio::spawn(async move {
                let mut buf = vec![0u8; 8192];
                let n = sock.read(&mut buf).await.unwrap_or(0);
                s.lock().unwrap().push(String::from_utf8_lossy(&buf[..n]).to_string());
                h.fetch_add(1, Ordering::SeqCst);
                let _ = sock.write_all(reply.as_bytes()).await;
                let _ = sock.shutdown().await;
            });
        }
    });
    (port, hits, seen)
}

fn json_reply(body: &str) -> String {
    format!("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}", body.len())
}

fn ollama(port: u16, model: &str) -> Backend {
    Backend {
        name: "big".into(),
        kind: BackendKind::Ollama,
        base_url: Some(format!("http://127.0.0.1:{port}")),
        model: Some(model.into()),
        fallback: None,
        tools: None, style: None,
    }
}

#[tokio::test]
async fn the_size_comes_from_the_models_details_in_ollamas_words() {
    let (port, _, seen) = server(json_reply(r#"{"details":{"family":"qwen","parameter_size":"7.6B","quantization_level":"Q4_K_M"},"model_info":{"x":1}}"#)).await;
    let sizer = OllamaSizer::default();
    assert_eq!(sizer.billions(&ollama(port, "a-model:7b")).await, Some(7.6));
    let request = seen.lock().unwrap()[0].clone();
    assert!(request.starts_with("POST /api/show HTTP/1.1"), "{request}");
    assert!(request.contains(r#""model":"a-model:7b""#) || request.contains(r#""name":"a-model:7b""#), "{request}");
}

#[tokio::test]
async fn a_chunked_reply_is_read_too() {
    let body = r#"{"details":{"parameter_size":"2.3B"}}"#;
    let reply = format!("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n{:x}\r\n{body}\r\n0\r\n\r\n", body.len());
    let (port, _, _) = server(reply).await;
    assert_eq!(OllamaSizer::default().billions(&ollama(port, "m")).await, Some(2.3));
}

#[tokio::test]
async fn an_answer_that_is_not_a_size_is_not_a_size() {
    for reply in [
        json_reply(r#"{"error":"model not found"}"#),
        json_reply(r#"{"details":{"parameter_size":"huge"}}"#),
        json_reply("not json"),
        "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n".to_string(),
    ] {
        let (port, _, _) = server(reply.clone()).await;
        assert_eq!(OllamaSizer::default().billions(&ollama(port, "m")).await, None, "{reply}");
    }
}

#[tokio::test]
async fn nothing_listening_or_a_silent_server_is_an_unknown_size_found_quickly() {
    let sizer = OllamaSizer::new(Duration::from_millis(300));
    let closed = TcpListener::bind("127.0.0.1:0").await.unwrap().local_addr().unwrap().port();
    assert_eq!(sizer.billions(&ollama(closed, "m")).await, None);
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let port = listener.local_addr().unwrap().port();
    tokio::spawn(async move {
        let _held = listener.accept().await;
        tokio::time::sleep(Duration::from_secs(5)).await;
    });
    let started = std::time::Instant::now();
    assert_eq!(sizer.billions(&ollama(port, "m")).await, None);
    assert!(started.elapsed() < Duration::from_secs(2));
}

#[tokio::test]
async fn only_an_ollama_backend_is_asked() {
    let (port, hits, _) = server(json_reply(r#"{"details":{"parameter_size":"7B"}}"#)).await;
    let mut b = ollama(port, "m");
    b.kind = BackendKind::Max;
    assert_eq!(OllamaSizer::default().billions(&b).await, None);
    assert_eq!(hits.load(Ordering::SeqCst), 0, "nothing was asked of a server that is not Ollama");
}

fn resolver_with(sizer: Option<Arc<dyn Sizer>>) -> Resolver {
    let r = Resolver::new(Arc::new(NetworkProber::default()), HealthOptions::default());
    match sizer {
        Some(s) => r.with_sizer(s),
        None => r,
    }
}

#[tokio::test]
async fn the_resolver_gives_tools_to_a_big_model_and_not_to_a_small_one_and_remembers_the_size() {
    let (port, hits, _) = server(json_reply(r#"{"details":{"parameter_size":"8.0B"}}"#)).await;
    let r = resolver_with(Some(Arc::new(OllamaSizer::default())));
    let big = ollama(port, "big:8b");
    assert!(r.tools_allowed(&big).await);
    assert!(r.tools_allowed(&big).await);
    assert_eq!(hits.load(Ordering::SeqCst), 1, "the size is asked for once, not at every turn");
    let mut off = big.clone();
    off.tools = Some(false);
    assert!(!r.tools_allowed(&off).await, "the person switched it off");
    let (small_port, _, _) = server(json_reply(r#"{"details":{"parameter_size":"2.3B"}}"#)).await;
    assert!(!r.tools_allowed(&ollama(small_port, "tiny:2b")).await);
}

#[tokio::test]
async fn without_a_way_to_learn_the_size_an_ollama_model_gets_no_tools_and_other_kinds_are_unaffected() {
    let r = resolver_with(None);
    assert!(!r.tools_allowed(&ollama(1, "m")).await);
    let mut max = ollama(1, "m");
    max.kind = BackendKind::Max;
    assert!(r.tools_allowed(&max).await);
}

#[tokio::test]
async fn a_model_the_person_changes_is_asked_about_again() {
    let (port, hits, _) = server(json_reply(r#"{"details":{"parameter_size":"8.0B"}}"#)).await;
    let r = resolver_with(Some(Arc::new(OllamaSizer::default())));
    assert!(r.tools_allowed(&ollama(port, "one:8b")).await);
    assert!(r.tools_allowed(&ollama(port, "two:8b")).await);
    assert_eq!(hits.load(Ordering::SeqCst), 2, "a different model is a different answer");
}
