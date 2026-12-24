// SPDX-License-Identifier: GPL-2.0-or-later
//! A translator between Claude Code and a provider that has only an OpenAI-style API (N-921j). The daemon opens one for a turn: it listens on a port of its own on this
//! computer's loopback address, knows a password made for that turn, and is gone when the turn is. Claude Code gets the port and that password; the provider's real key stays
//! in the daemon and is never in the environment of a process the AI runs.
pub mod translate;

use std::io;
use std::sync::Arc;
use std::time::Duration;

use serde_json::Value;
use tokio::io::{AsyncBufRead, AsyncBufReadExt, AsyncRead, AsyncReadExt, AsyncWrite, AsyncWriteExt, BufReader};
use tokio::net::{TcpListener, TcpStream};
use tokio_rustls::rustls::pki_types::ServerName;
use tokio_rustls::rustls::{self, ClientConfig, RootCertStore};

/// A request holds the whole conversation, pictures too.
const MAX_REQUEST: usize = 64 * 1024 * 1024;
const MAX_LINE: usize = 16 * 1024 * 1024;
const CONNECT: Duration = Duration::from_secs(20);
/// A model that reasons may be silent for minutes before its first word.
const QUIET: Duration = Duration::from_secs(600);

/// Where the requests go.
#[derive(Clone)]
pub struct Provider {
    /// The address up to and without `/chat/completions`, for example `https://api.example.com/v1`.
    pub base_url: String,
    pub model: String,
    pub key: String,
    tls: Arc<ClientConfig>,
}

impl Provider {
    /// Trusts the certificates this system trusts.
    pub fn new(base_url: &str, model: &str, key: &str) -> Provider {
        let mut roots = RootCertStore::empty();
        for cert in rustls_native_certs::load_native_certs().certs {
            let _ = roots.add(cert);
        }
        Provider::trusting(base_url, model, key, roots)
    }

    #[allow(deprecated)] // rustls's ring provider has no post-quantum key exchange; the alternative needs a C build of its own
    pub fn trusting(base_url: &str, model: &str, key: &str, roots: RootCertStore) -> Provider {
        let tls = ClientConfig::builder_with_provider(Arc::new(rustls::crypto::ring::default_provider()))
            .with_safe_default_protocol_versions()
            .expect("ring has the default TLS versions")
            .with_root_certificates(roots)
            .with_no_client_auth();
        // a person may paste the whole address from the provider's page
        let base_url = base_url.trim_end_matches('/').trim_end_matches("/chat/completions").trim_end_matches('/');
        Provider { base_url: base_url.to_string(), model: model.into(), key: key.into(), tls: Arc::new(tls) }
    }

    /// What a provider says is shown to the person and to the AI, and some repeat the key they were given.
    fn without_key(&self, text: &str) -> String {
        if self.key.is_empty() {
            text.to_string()
        } else {
            text.replace(&self.key, "(your key)")
        }
    }
}

/// An open translator. Dropping it closes the port and every connection.
pub struct Gateway {
    pub url: String,
    pub password: String,
    task: tokio::task::JoinHandle<()>,
}

impl Drop for Gateway {
    fn drop(&mut self) {
        self.task.abort();
    }
}

impl Gateway {
    pub async fn open(provider: Provider, password: String) -> io::Result<Gateway> {
        let listener = TcpListener::bind(("127.0.0.1", 0)).await?;
        let url = format!("http://{}", listener.local_addr()?);
        let expected = Arc::new(password.clone());
        let task = tokio::spawn(async move {
            let mut open = tokio::task::JoinSet::new();
            loop {
                while open.try_join_next().is_some() {}
                let Ok((stream, _)) = listener.accept().await else {
                    tokio::time::sleep(Duration::from_millis(100)).await;
                    continue;
                };
                let (provider, expected) = (provider.clone(), Arc::clone(&expected));
                open.spawn(async move {
                    let _ = serve(stream, &provider, &expected).await;
                });
            }
        });
        Ok(Gateway { url, password, task })
    }
}

fn bad(why: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidData, why)
}

/// The first line and the headers (names in lower case).
struct Head {
    first: String,
    headers: Vec<(String, String)>,
}

impl Head {
    fn get(&self, name: &str) -> Option<&str> {
        self.headers.iter().find(|(n, _)| n == name).map(|(_, v)| v.as_str())
    }
}

/// A line without its ending, or None at the end; never longer than `MAX_LINE`.
async fn line<R: AsyncBufRead + Unpin>(r: &mut R) -> io::Result<Option<String>> {
    let mut bytes = Vec::new();
    let n = (&mut *r).take(MAX_LINE as u64).read_until(b'\n', &mut bytes).await?;
    if n == 0 {
        return Ok(None);
    }
    if n == MAX_LINE {
        return Err(bad("a line is too long"));
    }
    while matches!(bytes.last(), Some(b'\n' | b'\r')) {
        bytes.pop();
    }
    Ok(Some(String::from_utf8_lossy(&bytes).into_owned()))
}

async fn head<R: AsyncBufRead + Unpin>(r: &mut R) -> io::Result<Head> {
    let first = line(r).await?.ok_or_else(|| bad("closed"))?;
    let mut headers = Vec::new();
    while let Some(l) = line(r).await?.filter(|l| !l.is_empty()) {
        if let Some((name, value)) = l.split_once(':') {
            headers.push((name.trim().to_ascii_lowercase(), value.trim().to_string()));
        }
        if headers.len() > 200 {
            return Err(bad("too many headers"));
        }
    }
    Ok(Head { first, headers })
}

/// How the bytes after a head are marked off.
enum Body {
    Length(u64),
    Chunked,
    UntilClosed,
}

impl Body {
    fn of(h: &Head, without: Body) -> Body {
        if h.get("transfer-encoding").is_some_and(|t| t.to_ascii_lowercase().contains("chunked")) {
            Body::Chunked
        } else {
            h.get("content-length").and_then(|n| n.parse().ok()).map_or(without, Body::Length)
        }
    }
}

/// Reads a body piece by piece.
struct Pieces<R> {
    from: R,
    body: Body,
}

impl<R: AsyncBufRead + Unpin> Pieces<R> {
    async fn next(&mut self) -> io::Result<Option<Vec<u8>>> {
        let mut buffer = vec![0; 16 * 1024];
        match &mut self.body {
            Body::UntilClosed => {
                let n = self.from.read(&mut buffer).await?;
                buffer.truncate(n);
                Ok((n > 0).then_some(buffer))
            }
            Body::Length(left) => {
                if *left == 0 {
                    return Ok(None);
                }
                let want = buffer.len().min(*left as usize);
                let n = self.from.read(&mut buffer[..want]).await?;
                if n == 0 {
                    return Err(bad("it was cut short"));
                }
                *left -= n as u64;
                buffer.truncate(n);
                Ok(Some(buffer))
            }
            Body::Chunked => {
                let size = line(&mut self.from).await?.ok_or_else(|| bad("it was cut short"))?;
                let size = usize::from_str_radix(size.split(';').next().unwrap_or("").trim(), 16).map_err(|_| bad("a piece has no size"))?;
                if size == 0 {
                    while line(&mut self.from).await?.is_some_and(|l| !l.is_empty()) {}
                    self.body = Body::Length(0);
                    return Ok(None);
                }
                if size > MAX_LINE {
                    return Err(bad("a piece is too large"));
                }
                let mut piece = vec![0; size];
                self.from.read_exact(&mut piece).await?;
                line(&mut self.from).await?;
                Ok(Some(piece))
            }
        }
    }

    async fn all(mut self, most: usize) -> io::Result<Vec<u8>> {
        let mut out = Vec::new();
        while let Some(piece) = self.next().await? {
            out.extend(piece);
            if out.len() > most {
                return Err(bad("too large"));
            }
        }
        Ok(out)
    }
}

fn same(a: &str, b: &str) -> bool {
    a.len() == b.len() && a.bytes().zip(b.bytes()).fold(0, |acc, (x, y)| acc | (x ^ y)) == 0
}

async fn reply<W: AsyncWrite + Unpin>(to: &mut W, status: u16, retry_after: Option<&str>, body: &Value) -> io::Result<()> {
    let body = body.to_string();
    let wait = retry_after.map(|s| format!("retry-after: {s}\r\n")).unwrap_or_default();
    let head = format!("HTTP/1.1 {status} nisse\r\ncontent-type: application/json\r\ncontent-length: {}\r\n{wait}connection: close\r\n\r\n", body.len());
    to.write_all(head.as_bytes()).await?;
    to.write_all(body.as_bytes()).await?;
    to.shutdown().await
}

/// One request of Claude Code's.
async fn serve(stream: TcpStream, provider: &Provider, password: &str) -> io::Result<()> {
    let (from, mut to) = stream.into_split();
    let mut from = BufReader::new(from);
    let h = head(&mut from).await?;
    let given = h.get("authorization").and_then(|a| a.strip_prefix("Bearer ")).or(h.get("x-api-key")).unwrap_or("");
    if !same(given, password) {
        return reply(&mut to, 401, None, &translate::error(401, "This port belongs to a turn of nisse's.")).await;
    }
    let mut first = h.first.split(' ');
    let (method, path) = (first.next().unwrap_or(""), first.next().unwrap_or("").split('?').next().unwrap_or(""));
    if method != "POST" || !matches!(path, "/v1/messages" | "/v1/messages/count_tokens") {
        return reply(&mut to, 404, None, &translate::error(404, "The gateway knows messages only.")).await;
    }
    if h.get("expect").is_some_and(|e| e.eq_ignore_ascii_case("100-continue")) {
        to.write_all(b"HTTP/1.1 100 Continue\r\n\r\n").await?;
    }
    let body = Pieces { body: Body::of(&h, Body::Length(0)), from }.all(MAX_REQUEST).await?;
    let Ok(ask) = serde_json::from_slice::<Value>(&body) else {
        return reply(&mut to, 400, None, &translate::error(400, "The request is not JSON.")).await;
    };
    if path.ends_with("count_tokens") {
        return reply(&mut to, 200, None, &serde_json::json!({ "input_tokens": translate::count(&ask) })).await;
    }
    let asked_model = ask["model"].as_str().unwrap_or(&provider.model).to_string();
    let mut request = translate::request(&ask, &provider.model);
    // providers differ in what they take: one they name in their complaint is left out, and the rest is asked again
    let (answer, pieces) = loop {
        let (answer, pieces) = match post(provider, &request).await {
            Ok(got) => got,
            Err(e) => return reply(&mut to, 502, None, &translate::error(502, &provider.without_key(&format!("The provider could not be reached ({e})."))) ).await,
        };
        let status = status_of(&answer);
        if (200..300).contains(&status) {
            break (answer, pieces);
        }
        let said = pieces.all(1024 * 1024).await.unwrap_or_default();
        let said = String::from_utf8_lossy(&said).into_owned();
        if matches!(status, 400 | 422) {
            if let Some(field) = translate::unwanted(&said, &request) {
                request.as_object_mut().map(|r| r.remove(field));
                continue;
            }
        }
        let words = serde_json::from_str::<Value>(&said)
            .ok()
            .and_then(|v| [&v["error"]["message"], &v["message"], &v["error"], &v["detail"]].into_iter().find_map(|m| m.as_str().map(String::from)))
            .unwrap_or_else(|| said.chars().take(300).collect());
        return reply(&mut to, status, answer.get("retry-after"), &translate::error(status, &provider.without_key(&words))).await;
    };
    if ask["stream"] == true && answer.get("content-type").is_some_and(|t| t.contains("event-stream")) {
        return pass_on(to, pieces, &asked_model, provider).await;
    }
    let Ok(whole) = serde_json::from_slice::<Value>(&pieces.all(MAX_REQUEST).await?) else {
        return reply(&mut to, 502, None, &translate::error(502, "The provider's answer makes no sense.")).await;
    };
    if ask["stream"] == true {
        // it was asked for a stream and gave a whole answer: the pieces of a stream with everything in one
        let mut stream = translate::Stream::default();
        let choice = &whole["choices"][0];
        let one = serde_json::json!({ "choices": [{ "delta": choice["message"], "finish_reason": choice["finish_reason"] }], "usage": whole["usage"] });
        to.write_all(STREAM_HEAD).await?;
        let words = translate::Stream::start(&asked_model) + &stream.take(&one.to_string()) + &stream.end();
        to.write_all(words.as_bytes()).await?;
        return to.shutdown().await;
    }
    reply(&mut to, 200, None, &translate::answer(&whole, &asked_model)).await
}

const STREAM_HEAD: &[u8] = b"HTTP/1.1 200 OK\r\ncontent-type: text/event-stream\r\ncache-control: no-cache\r\nconnection: close\r\n\r\n";

/// The provider's stream, translated as it comes.
async fn pass_on<W: AsyncWrite + Unpin>(mut to: W, mut pieces: Pieces<Upstream>, asked_model: &str, provider: &Provider) -> io::Result<()> {
    to.write_all(STREAM_HEAD).await?;
    to.write_all(translate::Stream::start(asked_model).as_bytes()).await?;
    let mut stream = translate::Stream::default();
    let mut waiting: Vec<u8> = Vec::new();
    let trouble = loop {
        let piece = match tokio::time::timeout(QUIET, pieces.next()).await {
            Err(_) => break Some("it was silent for 10 minutes".to_string()),
            Ok(Err(e)) => break Some(e.to_string()),
            Ok(Ok(piece)) => piece,
        };
        let ended = piece.is_none();
        waiting.extend(piece.unwrap_or_else(|| b"\n".to_vec()));
        if waiting.len() > MAX_LINE {
            break Some("a line is too long".to_string());
        }
        let mut done = false;
        while let Some(at) = waiting.iter().position(|b| *b == b'\n') {
            let l: Vec<u8> = waiting.drain(..=at).collect();
            let l = String::from_utf8_lossy(&l);
            let Some(data) = l.trim().strip_prefix("data:").map(str::trim) else { continue };
            if data == "[DONE]" {
                done = true;
                break;
            }
            if let Some(why) = serde_json::from_str::<Value>(data).ok().filter(|v| !v["error"].is_null()) {
                let words = why["error"]["message"].as_str().or(why["error"].as_str()).unwrap_or("it gave an error").to_string();
                to.write_all(translate::error_event(&provider.without_key(&words)).as_bytes()).await?;
                return to.shutdown().await;
            }
            to.write_all(stream.take(data).as_bytes()).await?;
        }
        if done || ended {
            break (!done && !stream.finished()).then(|| "it stopped in the middle".to_string());
        }
    };
    let last = match trouble {
        Some(why) => translate::error_event(&format!("The provider's answer broke off ({why}).")),
        None => stream.end(),
    };
    to.write_all(last.as_bytes()).await?;
    to.shutdown().await
}

fn status_of(h: &Head) -> u16 {
    h.first.split(' ').nth(1).and_then(|s| s.parse().ok()).unwrap_or(502)
}

type Upstream = BufReader<Box<dyn AsyncRead + Send + Unpin>>;

/// Sends the request on, with the real key, and reads the head of the answer.
async fn post(provider: &Provider, request: &Value) -> io::Result<(Head, Pieces<Upstream>)> {
    let (tls, rest) = match provider.base_url.split_once("://") {
        Some(("https", rest)) => (true, rest),
        Some(("http", rest)) => (false, rest),
        _ => return Err(bad("the address does not start with https")),
    };
    let (authority, path) = rest.split_once('/').map_or((rest, String::new()), |(a, p)| (a, format!("/{p}")));
    let (host, port) = match authority.rsplit_once(':') {
        Some((h, p)) if !p.contains(']') => (h, p.parse().map_err(|_| bad("the address has no usable port"))?),
        _ => (authority, if tls { 443 } else { 80 }),
    };
    let host = host.trim_start_matches('[').trim_end_matches(']');
    let body = request.to_string();
    let head_out = format!(
        "POST {path}/chat/completions HTTP/1.1\r\nhost: {authority}\r\nuser-agent: nisse\r\nauthorization: Bearer {}\r\ncontent-type: application/json\r\naccept: application/json, text/event-stream\r\ncontent-length: {}\r\nconnection: close\r\n\r\n",
        provider.key,
        body.len()
    );
    let tcp = tokio::time::timeout(CONNECT, TcpStream::connect((host, port))).await.map_err(|_| bad("no answer"))??;
    let mut from: Upstream = if tls {
        let name = ServerName::try_from(host.to_string()).map_err(|_| bad("the address has no usable name"))?;
        let connect = tokio_rustls::TlsConnector::from(Arc::clone(&provider.tls)).connect(name, tcp);
        let mut stream = tokio::time::timeout(CONNECT, connect).await.map_err(|_| bad("no answer"))??;
        stream.write_all(head_out.as_bytes()).await?;
        stream.write_all(body.as_bytes()).await?;
        stream.flush().await?;
        BufReader::new(Box::new(stream))
    } else {
        let mut stream = tcp;
        stream.write_all(head_out.as_bytes()).await?;
        stream.write_all(body.as_bytes()).await?;
        BufReader::new(Box::new(stream))
    };
    let answer = tokio::time::timeout(QUIET, head(&mut from)).await.map_err(|_| bad("it was silent for 10 minutes"))??;
    let body = Body::of(&answer, Body::UntilClosed);
    Ok((answer, Pieces { from, body }))
}
