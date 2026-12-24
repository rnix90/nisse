// SPDX-License-Identifier: GPL-2.0-or-later
//! N-921j: Claude Code's requests through the gateway to a stand-in OpenAI-style provider, and the answers back.
use std::sync::{Arc, Mutex};
use std::time::Duration;

use nisse_gateway::{translate, Gateway, Provider};
use serde_json::{json, Value};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::{TcpListener, TcpStream};

const KEY: &str = "sk-real-0123456789";

type Asked = Arc<Mutex<Vec<(String, Value)>>>;

/// Answers each request in turn with one of `answers` (the whole reply, head and all; the last is repeated) and keeps the heads and bodies.
async fn provider(answers: Vec<String>) -> (String, Asked) {
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let url = format!("http://{}/v1", listener.local_addr().unwrap());
    let asked: Asked = Arc::default();
    let seen = Arc::clone(&asked);
    tokio::spawn(async move {
        loop {
            let (mut s, _) = listener.accept().await.unwrap();
            let (head, body) = read_request(&mut s).await;
            let n = {
                let mut seen = seen.lock().unwrap();
                seen.push((head, serde_json::from_slice(&body).unwrap()));
                seen.len() - 1
            };
            let _ = s.write_all(answers[n.min(answers.len() - 1)].as_bytes()).await;
        }
    });
    (url, asked)
}

async fn read_request<S: AsyncReadExt + Unpin>(s: &mut S) -> (String, Vec<u8>) {
    let mut raw = Vec::new();
    let mut buf = [0u8; 8192];
    loop {
        let n = s.read(&mut buf).await.unwrap();
        assert!(n > 0, "closed early");
        raw.extend_from_slice(&buf[..n]);
        if let Some(at) = raw.windows(4).position(|w| w == b"\r\n\r\n") {
            let head = String::from_utf8_lossy(&raw[..at]).to_string();
            let len: usize = head.lines().find_map(|l| l.strip_prefix("content-length: ")).unwrap().parse().unwrap();
            if raw.len() >= at + 4 + len {
                return (head, raw[at + 4..at + 4 + len].to_vec());
            }
        }
    }
}

fn whole(status: &str, body: Value) -> String {
    let body = body.to_string();
    format!("HTTP/1.1 {status}\r\nContent-Type: application/json\r\nContent-Length: {}\r\n\r\n{body}", body.len())
}

/// A stream in HTTP chunks that are cut where it suits nobody: in the middle of a line.
fn stream(lines: &[Value], done: bool) -> String {
    let mut text: String = lines.iter().map(|l| format!("data: {l}\n\n")).collect();
    if done {
        text += "data: [DONE]\n\n";
    }
    let mut out = "HTTP/1.1 200 OK\r\nContent-Type: text/event-stream; charset=utf-8\r\nTransfer-Encoding: chunked\r\n\r\n".to_string();
    for piece in text.as_bytes().chunks(37) {
        out += &format!("{:x}\r\n{}\r\n", piece.len(), std::str::from_utf8(piece).unwrap());
    }
    out + "0\r\n\r\n"
}

async fn open(url: &str) -> Gateway {
    Gateway::open(Provider::trusting(url, "their-model", KEY, tokio_rustls::rustls::RootCertStore::empty()), "one-turn".into()).await.unwrap()
}

/// What Claude Code gets: the status and the body.
async fn ask(g: &Gateway, path: &str, password: &str, body: &Value) -> (u16, String) {
    let mut s = TcpStream::connect(g.url.strip_prefix("http://").unwrap()).await.unwrap();
    let body = body.to_string();
    let head = format!("POST {path} HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer {password}\r\nContent-Length: {}\r\n\r\n", body.len());
    s.write_all((head + &body).as_bytes()).await.unwrap();
    let mut raw = String::new();
    tokio::time::timeout(Duration::from_secs(10), s.read_to_string(&mut raw)).await.expect("hung").unwrap();
    let (head, body) = raw.split_once("\r\n\r\n").unwrap();
    (head.split(' ').nth(1).unwrap().parse().unwrap(), body.to_string())
}

/// The events of an Anthropic stream.
fn events(body: &str) -> Vec<Value> {
    body.split("\n\n").filter(|e| !e.is_empty()).map(|e| {
        let (name, data) = e.split_once('\n').unwrap();
        let data: Value = serde_json::from_str(data.strip_prefix("data: ").unwrap()).unwrap();
        assert_eq!(name.strip_prefix("event: ").unwrap(), data["type"], "the name and the data agree");
        data
    }).collect()
}

fn hello(stream: bool) -> Value {
    json!({ "model": "claude-something", "max_tokens": 32000, "stream": stream, "system": [{ "type": "text", "text": "Be brief." }], "messages": [{ "role": "user", "content": "Hi" }] })
}

#[test]
fn a_conversation_with_tools_and_a_picture_is_translated() {
    let ask = json!({
        "model": "claude-x", "max_tokens": 100, "temperature": 0.5, "stop_sequences": ["END"],
        "system": "Be brief.",
        "tools": [
            { "name": "Read", "description": "Reads a file", "input_schema": { "type": "object", "properties": { "path": { "type": "string" } } } },
            { "type": "web_search_20250305", "name": "web_search" }
        ],
        "tool_choice": { "type": "any" },
        "messages": [
            { "role": "user", "content": [{ "type": "text", "text": "Look" }, { "type": "image", "source": { "type": "base64", "media_type": "image/png", "data": "QUJD" } }] },
            { "role": "assistant", "content": [{ "type": "thinking", "thinking": "hm", "signature": "s" }, { "type": "text", "text": "Reading." }, { "type": "tool_use", "id": "t1", "name": "Read", "input": { "path": "/a" } }] },
            { "role": "user", "content": [
                { "type": "tool_result", "tool_use_id": "t1", "content": [{ "type": "text", "text": "no such file" }], "is_error": true },
                { "type": "text", "text": "Try again" }
            ] }
        ]
    });
    let r = translate::request(&ask, "their-model");
    assert_eq!(r["model"], "their-model");
    assert_eq!((&r["max_tokens"], &r["temperature"], &r["stop"]), (&json!(100), &json!(0.5), &json!(["END"])));
    let m = r["messages"].as_array().unwrap();
    assert_eq!(m[0], json!({ "role": "system", "content": "Be brief." }));
    assert_eq!(m[1]["content"][1], json!({ "type": "image_url", "image_url": { "url": "data:image/png;base64,QUJD" } }));
    assert_eq!(m[2]["content"], "Reading.", "no thinking in it");
    assert_eq!(m[2]["tool_calls"][0]["function"], json!({ "name": "Read", "arguments": "{\"path\":\"/a\"}" }));
    assert_eq!(m[3], json!({ "role": "tool", "tool_call_id": "t1", "content": "Error: no such file" }), "results come right after the call");
    assert_eq!(m[4], json!({ "role": "user", "content": "Try again" }));
    assert_eq!(r["tools"].as_array().unwrap().len(), 1, "Anthropic's own search cannot run elsewhere");
    assert_eq!(r["tool_choice"], "required");
    assert!(r.get("stream").is_none());
}

#[tokio::test]
async fn words_and_a_call_come_back_as_a_stream() {
    let (url, asked) = provider(vec![stream(&[
        json!({ "choices": [{ "delta": { "role": "assistant", "content": "" } }] }),
        json!({ "choices": [{ "delta": { "content": "Let me " } }] }),
        json!({ "choices": [{ "delta": { "content": "look." } }] }),
        json!({ "choices": [{ "delta": { "tool_calls": [{ "index": 0, "id": "c1", "function": { "name": "Read", "arguments": "{\"pa" } }, { "index": 1, "id": "c2", "function": { "name": "Bash", "arguments": "" } }] } }] }),
        json!({ "choices": [{ "delta": { "tool_calls": [{ "index": 0, "function": { "arguments": "th\":\"/a\"}" } }] } }] }),
        json!({ "choices": [{ "delta": {}, "finish_reason": "tool_calls" }] }),
        json!({ "choices": [], "usage": { "prompt_tokens": 50, "completion_tokens": 9, "prompt_tokens_details": { "cached_tokens": 20 } } }),
    ], true)]).await;
    let g = open(&url).await;
    let (status, body) = ask(&g, "/v1/messages?beta=true", "one-turn", &hello(true)).await;
    assert_eq!(status, 200);
    let e = events(&body);
    let kinds: Vec<&str> = e.iter().map(|v| v["type"].as_str().unwrap()).collect();
    assert_eq!(kinds, ["message_start", "ping", "content_block_start", "content_block_delta", "content_block_delta", "content_block_stop",
        "content_block_start", "content_block_delta", "content_block_stop", "content_block_start", "content_block_delta", "content_block_stop", "message_delta", "message_stop"]);
    assert_eq!(e[4]["delta"]["text"], "look.");
    assert_eq!(e[6]["content_block"], json!({ "type": "tool_use", "id": "c1", "name": "Read", "input": {} }));
    assert_eq!(e[7]["delta"]["partial_json"], "{\"path\":\"/a\"}");
    assert_eq!((&e[9]["index"], &e[10]["delta"]["partial_json"]), (&json!(2), &json!("{}")), "a call with no arguments");
    assert_eq!(e[12]["delta"]["stop_reason"], "tool_use");
    assert_eq!(e[12]["usage"], json!({ "input_tokens": 30, "cache_read_input_tokens": 20, "cache_creation_input_tokens": 0, "output_tokens": 9 }));
    let asked = asked.lock().unwrap();
    assert!(asked[0].0.starts_with("POST /v1/chat/completions HTTP/1.1"), "{}", asked[0].0);
    assert!(asked[0].0.contains(&format!("authorization: Bearer {KEY}")));
    assert_eq!(asked[0].1["messages"][0]["content"], "Be brief.");
}

#[tokio::test]
async fn a_whole_answer_comes_back_whole() {
    let (url, _) = provider(vec![whole("200 OK", json!({ "id": "x", "choices": [{ "message": { "content": "Hello.", "tool_calls": null }, "finish_reason": "length" }], "usage": { "prompt_tokens": 5, "completion_tokens": 2 } }))]).await;
    let g = open(&format!("{url}/chat/completions/")).await; // the whole address, as a provider's page shows it
    let (_, body) = ask(&g, "/v1/messages", "one-turn", &hello(false)).await;
    let v: Value = serde_json::from_str(&body).unwrap();
    assert_eq!((&v["content"], &v["stop_reason"], &v["model"]), (&json!([{ "type": "text", "text": "Hello." }]), &json!("max_tokens"), &json!("claude-something")));
    // a provider that ignores "stream" is still a stream to Claude Code
    let (_, body) = ask(&g, "/v1/messages", "one-turn", &hello(true)).await;
    assert_eq!(events(&body).last().unwrap()["type"], "message_stop");
}

#[tokio::test]
async fn a_field_the_provider_will_not_take_is_left_out() {
    let (url, asked) = provider(vec![
        whole("400 Bad Request", json!({ "error": { "message": "max_tokens is too large: 32000. This model supports at most 8192." } })),
        whole("422 Unprocessable", json!({ "detail": "unknown field: stream_options" })),
        whole("200 OK", json!({ "choices": [{ "message": { "content": "ok" }, "finish_reason": "stop" }] })),
    ]).await;
    let g = open(&url).await;
    assert_eq!(ask(&g, "/v1/messages", "one-turn", &hello(true)).await.0, 200);
    let asked = asked.lock().unwrap();
    assert_eq!(asked.len(), 3);
    assert!(asked[1].1.get("max_tokens").is_none() && asked[1].1.get("stream_options").is_some());
    assert!(asked[2].1.get("stream_options").is_none());
}

#[tokio::test]
async fn a_refusal_comes_back_in_words_without_the_key() {
    let (url, asked) = provider(vec![whole("401 Unauthorized", json!({ "error": { "message": format!("Incorrect API key provided: {KEY}.") } }))]).await;
    let g = open(&url).await;
    let (status, body) = ask(&g, "/v1/messages", "one-turn", &hello(true)).await;
    assert_eq!(status, 401);
    let v: Value = serde_json::from_str(&body).unwrap();
    assert_eq!(v["error"], json!({ "type": "authentication_error", "message": "Incorrect API key provided: (your key)." }));
    assert_eq!(asked.lock().unwrap().len(), 1, "asked once");
}

#[tokio::test]
async fn an_answer_that_breaks_off_is_an_error_and_not_an_end() {
    let half = json!({ "choices": [{ "delta": { "content": "I will now" } }] });
    for (lines, done) in [(vec![half.clone()], false), (vec![half.clone(), json!({ "error": { "message": "server overloaded" } })], true)] {
        let (url, _) = provider(vec![stream(&lines, done)]).await;
        let g = open(&url).await;
        let (_, body) = ask(&g, "/v1/messages", "one-turn", &hello(true)).await;
        let last = events_until_error(&body);
        assert_eq!(last["type"], "error", "{body}");
    }
    // some providers say why they finished and then never send [DONE]
    let (url, _) = provider(vec![stream(&[half, json!({ "choices": [{ "delta": {}, "finish_reason": "stop" }] })], false)]).await;
    let g = open(&url).await;
    assert_eq!(events(&ask(&g, "/v1/messages", "one-turn", &hello(true)).await.1).last().unwrap()["type"], "message_stop");
}

fn events_until_error(body: &str) -> Value {
    let data = body.trim_end().rsplit("data: ").next().unwrap();
    serde_json::from_str(data).unwrap()
}

#[tokio::test]
async fn only_this_turn_gets_in_and_only_for_messages() {
    let (url, asked) = provider(vec![whole("200 OK", json!({}))]).await;
    let g = open(&url).await;
    assert!(g.url.starts_with("http://127.0.0.1:"));
    for wrong in ["", "one-tur", "one-turn2", KEY] {
        assert_eq!(ask(&g, "/v1/messages", wrong, &hello(false)).await.0, 401, "{wrong:?}");
    }
    assert_eq!(ask(&g, "/v1/models", "one-turn", &hello(false)).await.0, 404);
    let (status, body) = ask(&g, "/v1/messages/count_tokens", "one-turn", &hello(false)).await;
    assert_eq!(status, 200);
    assert!(serde_json::from_str::<Value>(&body).unwrap()["input_tokens"].as_u64().unwrap() > 5);
    assert!(asked.lock().unwrap().is_empty(), "nothing reached the provider");
}

#[tokio::test]
async fn the_port_is_gone_with_the_turn() {
    let g = open("http://127.0.0.1:1/v1").await;
    let addr = g.url.strip_prefix("http://").unwrap().to_string();
    let (status, body) = ask(&g, "/v1/messages", "one-turn", &hello(false)).await;
    assert_eq!(status, 502);
    assert!(body.contains("could not be reached"));
    drop(g);
    for _ in 0..50 {
        if TcpStream::connect(&addr).await.is_err() {
            return;
        }
        tokio::time::sleep(Duration::from_millis(20)).await;
    }
    panic!("the port is still open");
}

#[tokio::test]
#[allow(deprecated)]
async fn a_provider_is_known_by_its_certificate() {
    use tokio_rustls::rustls::pki_types::PrivatePkcs8KeyDer;
    use tokio_rustls::rustls::{crypto::ring, RootCertStore, ServerConfig};
    let made = rcgen::generate_simple_self_signed(vec!["localhost".to_string()]).unwrap();
    let cert = made.cert.der().clone();
    let config = ServerConfig::builder_with_provider(Arc::new(ring::default_provider()))
        .with_safe_default_protocol_versions()
        .unwrap()
        .with_no_client_auth()
        .with_single_cert(vec![cert.clone()], PrivatePkcs8KeyDer::from(made.signing_key.serialize_der()).into())
        .unwrap();
    let listener = TcpListener::bind("127.0.0.1:0").await.unwrap();
    let url = format!("https://localhost:{}/v1", listener.local_addr().unwrap().port());
    let tls = tokio_rustls::TlsAcceptor::from(Arc::new(config));
    tokio::spawn(async move {
        loop {
            let (s, _) = listener.accept().await.unwrap();
            if let Ok(mut s) = tls.accept(s).await {
                read_request(&mut s).await;
                let _ = s.write_all(whole("200 OK", json!({ "choices": [{ "message": { "content": "over TLS" }, "finish_reason": "stop" }] })).as_bytes()).await;
                let _ = s.shutdown().await;
            }
        }
    });
    let mut roots = RootCertStore::empty();
    roots.add(cert).unwrap();
    let g = Gateway::open(Provider::trusting(&url, "m", KEY, roots), "one-turn".into()).await.unwrap();
    assert!(ask(&g, "/v1/messages", "one-turn", &hello(false)).await.1.contains("over TLS"));
    let g = open(&url).await; // trusts nobody
    let (status, body) = ask(&g, "/v1/messages", "one-turn", &hello(false)).await;
    assert_eq!(status, 502, "{body}");
}
