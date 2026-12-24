// SPDX-License-Identifier: GPL-2.0-or-later
//! Which backend a turn really goes to when one of them may be away (ledger N-212, N-213).
//!
//! A remote Ollama (another computer on the LAN, a laptop over a VPN) is sometimes not there. Before a turn is sent to
//! an Ollama backend it is probed; if it is not reachable, the turn steps up through the fallbacks named in the config
//! (`fallback = "name"` on a backend, switched off altogether by `fallback = "off"` at the top), and the chat is told.
//! Only named fallbacks are ever used, so nothing reaches the cloud unless the person wrote the Max account into a chain.
//!
//! A machine that comes and goes would bounce a session between backends, so results are remembered for a while
//! (longer while it is up, shorter while it is down) and a backend that was down must answer twice in a row before it is
//! trusted again; one that was up is dropped on its first failure.

use std::collections::HashMap;
use std::fmt;
use std::sync::Arc;
use std::time::Duration;

use async_trait::async_trait;
use nisse_config::{Backend, BackendKind, Config};
use tokio::io::{AsyncReadExt, AsyncWriteExt};
use tokio::net::TcpStream;
use tokio::sync::Mutex;
use tokio::time::Instant;

/// Asks whether a backend can be reached right now.
#[async_trait]
pub trait Prober: Send + Sync {
    async fn reachable(&self, backend: &Backend) -> bool;
}

/// The real probe: connects to the backend's address and, for http, asks for `/api/version`. Any answer below 500 counts
/// (the server is there); a failing server, a silent one, something that is not http and a closed port do not. An https
/// address is checked by connecting only (no TLS here).
pub struct NetworkProber {
    timeout: Duration,
    /// For a server on this computer: the packed-in model's starts with the first connection (N-923c), and on a small computer that takes many seconds. A port that
    /// nothing listens on is refused at once all the same.
    starting: Duration,
}

impl NetworkProber {
    pub fn new(timeout: Duration) -> NetworkProber {
        NetworkProber { timeout, starting: timeout }
    }

    pub fn with_starting(mut self, starting: Duration) -> NetworkProber {
        self.starting = starting;
        self
    }
}

impl Default for NetworkProber {
    fn default() -> Self {
        NetworkProber::new(Duration::from_secs(2)).with_starting(Duration::from_secs(60))
    }
}

#[async_trait]
impl Prober for NetworkProber {
    async fn reachable(&self, backend: &Backend) -> bool {
        let Some(endpoint) = backend.endpoint() else {
            return false;
        };
        let here = endpoint.host == "localhost" || endpoint.host.parse::<std::net::IpAddr>().is_ok_and(|ip| ip.is_loopback());
        let timeout = if here { self.starting } else { self.timeout };
        let attempt = async {
            let mut stream = TcpStream::connect((endpoint.host.as_str(), endpoint.port)).await.ok()?;
            if endpoint.tls {
                return Some(true);
            }
            let request = format!(
                "GET /api/version HTTP/1.1\r\nHost: {}\r\nUser-Agent: nisse\r\nConnection: close\r\n\r\n",
                endpoint.host
            );
            stream.write_all(request.as_bytes()).await.ok()?;
            let mut head = Vec::new();
            let mut chunk = [0u8; 256];
            while head.len() < 12 {
                let n = stream.read(&mut chunk).await.ok()?;
                if n == 0 {
                    break;
                }
                head.extend_from_slice(&chunk[..n]);
            }
            let text = String::from_utf8_lossy(&head);
            let status: u16 = text.strip_prefix("HTTP/1.")?.get(2..5)?.parse().ok()?;
            Some(status < 500)
        };
        tokio::time::timeout(timeout, attempt)
            .await
            .ok()
            .flatten()
            .unwrap_or(false)
    }
}

/// How big a backend's model is, in billions of parameters (N-923k). None when it cannot be found out.
#[async_trait]
pub trait Sizer: Send + Sync {
    async fn billions(&self, backend: &Backend) -> Option<f64>;
}

/// Asks an Ollama server for the model's size (`POST /api/show`, the `details.parameter_size` of the reply). An https address, a server that is not
/// there or silent, and an answer with no size are all "not known".
pub struct OllamaSizer {
    timeout: Duration,
}

impl OllamaSizer {
    pub fn new(timeout: Duration) -> OllamaSizer {
        OllamaSizer { timeout }
    }
}

impl Default for OllamaSizer {
    fn default() -> Self {
        OllamaSizer::new(Duration::from_secs(3))
    }
}

/// The body of an HTTP response, chunked or not.
fn http_body(raw: &[u8]) -> Option<Vec<u8>> {
    let split = raw.windows(4).position(|w| w == b"\r\n\r\n")?;
    let head = String::from_utf8_lossy(&raw[..split]).to_lowercase();
    let status_ok = head.lines().next().is_some_and(|l| l.contains(" 200"));
    if !status_ok {
        return None;
    }
    let body = &raw[split + 4..];
    if !head.contains("transfer-encoding: chunked") {
        return Some(body.to_vec());
    }
    let mut out = Vec::new();
    let mut rest = body;
    loop {
        let line_end = rest.windows(2).position(|w| w == b"\r\n")?;
        let size = usize::from_str_radix(String::from_utf8_lossy(&rest[..line_end]).split(';').next()?.trim(), 16).ok()?;
        rest = &rest[line_end + 2..];
        if size == 0 {
            return Some(out);
        }
        if rest.len() < size {
            return None;
        }
        out.extend_from_slice(&rest[..size]);
        rest = rest.get(size + 2..)?;
    }
}

#[async_trait]
impl Sizer for OllamaSizer {
    async fn billions(&self, backend: &Backend) -> Option<f64> {
        if backend.kind != nisse_config::BackendKind::Ollama {
            return None;
        }
        let endpoint = backend.endpoint()?;
        if endpoint.tls {
            return None;
        }
        let model = backend.model.as_deref().filter(|m| !m.is_empty())?;
        let attempt = async {
            let mut stream = TcpStream::connect((endpoint.host.as_str(), endpoint.port)).await.ok()?;
            let body = serde_json::json!({ "model": model }).to_string();
            let request = format!(
                "POST /api/show HTTP/1.1\r\nHost: {}\r\nUser-Agent: nisse\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}",
                endpoint.host,
                body.len()
            );
            stream.write_all(request.as_bytes()).await.ok()?;
            let mut raw = Vec::new();
            // the reply carries the model's details and a block of tokenizer data: read it all, but never without bound
            stream.take(8 * 1024 * 1024).read_to_end(&mut raw).await.ok()?;
            let body = http_body(&raw)?;
            let v: serde_json::Value = serde_json::from_slice(&body).ok()?;
            nisse_config::parameter_billions(v["details"]["parameter_size"].as_str()?)
        };
        tokio::time::timeout(self.timeout, attempt).await.ok().flatten()
    }
}

/// The line the chat gets, once per spell offline, when a turn steps down to the local model (N-923d).
pub const OFFLINE_NOTE: &str = "Working offline with the local model. It can answer questions and look at pictures, but it cannot change this computer.";

/// Whether this computer can reach the internet right now.
#[async_trait]
pub trait Connectivity: Send + Sync {
    async fn online(&self) -> bool;
}

/// NetworkManager's `Connectivity` value as online or not: 0 unknown (believed, so a machine with no NetworkManager is never cut off), 1 none,
/// 2 behind a captive portal, 3 limited (connected to a network with no way out), 4 full.
pub fn connectivity_is_online(value: u32) -> bool {
    matches!(value, 0 | 4)
}

/// What is believed after one reading: its answer; on a computer too busy to give one in time, what was known before; and online when nothing is known (a missing
/// NetworkManager or bus never turns the cloud off).
pub fn connectivity_after(read: Result<Option<u32>, ()>, known: Option<bool>) -> bool {
    match read {
        Ok(Some(value)) => connectivity_is_online(value),
        Ok(None) => true,
        Err(()) => known.unwrap_or(true),
    }
}

/// The real answer: NetworkManager's own periodic check, read from the system bus.
pub struct NmConnectivity {
    timeout: Duration,
    /// The last answer. A small computer with the model loaded can take seconds to answer anything (N-923f), and one late answer must not send a question to the cloud.
    known: std::sync::Mutex<Option<bool>>,
}

impl NmConnectivity {
    pub fn new(timeout: Duration) -> NmConnectivity {
        NmConnectivity { timeout, known: std::sync::Mutex::new(None) }
    }
}

impl Default for NmConnectivity {
    fn default() -> Self {
        NmConnectivity::new(Duration::from_secs(2))
    }
}

#[async_trait]
impl Connectivity for NmConnectivity {
    async fn online(&self) -> bool {
        let read = async {
            let conn = zbus::Connection::system().await.ok()?;
            let proxy = zbus::Proxy::new(
                &conn,
                "org.freedesktop.NetworkManager",
                "/org/freedesktop/NetworkManager",
                "org.freedesktop.NetworkManager",
            )
            .await
            .ok()?;
            proxy.get_property::<u32>("Connectivity").await.ok()
        };
        let known = self.known.lock().map(|k| *k).unwrap_or(None);
        // the first time there is nothing to fall back on, so it gets longer
        let patience = if known.is_some() { self.timeout } else { self.timeout * 5 };
        let read = tokio::time::timeout(patience, read).await.map_err(|_| ());
        let online = connectivity_after(read, known);
        if let Ok(mut k) = self.known.lock() {
            *k = Some(online);
        }
        online
    }
}

/// How long a result is believed, and how much proof a backend that was down needs.
#[derive(Debug, Clone, Copy)]
pub struct HealthOptions {
    pub ttl_up: Duration,
    pub ttl_down: Duration,
    /// Good answers in a row a backend that was down needs before it is trusted again.
    pub ups_needed: u32,
}

impl Default for HealthOptions {
    fn default() -> Self {
        HealthOptions {
            ttl_up: Duration::from_secs(30),
            ttl_down: Duration::from_secs(5),
            ups_needed: 2,
        }
    }
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum State {
    Up,
    Down,
}

struct Entry {
    state: State,
    good_streak: u32,
    checked_at: Instant,
}

/// The backend a turn is sent to, and why.
#[derive(Debug, Clone)]
pub struct Resolution {
    pub backend: Backend,
    /// The name that was asked for (the session's backend or the route).
    pub requested: String,
    /// The turn is going somewhere else because the requested backend is not reachable.
    pub fell_back: bool,
    /// A line for the chat when `fell_back`.
    pub note: Option<String>,
    /// The turn stepped down to the local model because the internet is away (N-923d): chat and pictures only, no tools.
    pub offline: bool,
}

/// Nothing that could be tried is reachable.
#[derive(Debug, Clone)]
pub struct Unreachable {
    /// Every backend looked at, in order.
    pub tried: Vec<String>,
    switched_off: bool,
}

impl fmt::Display for Unreachable {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self.tried.as_slice() {
            [one] => write!(
                f,
                "The backend {one:?} is not reachable. Pick another backend for this session, or try again when it is back."
            )?,
            many => write!(
                f,
                "None of these backends is reachable: {}. Pick another backend for this session, or try again when one is back.",
                many.join(", ")
            )?,
        }
        if self.switched_off {
            write!(f, " Fallbacks are switched off in the configuration.")?;
        }
        Ok(())
    }
}

impl std::error::Error for Unreachable {}

pub struct Resolver {
    prober: Arc<dyn Prober>,
    opts: HealthOptions,
    entries: Mutex<HashMap<String, Entry>>,
    connectivity: std::sync::Mutex<Option<Arc<dyn Connectivity>>>,
    sizer: std::sync::Mutex<Option<Arc<dyn Sizer>>>,
    sizes: std::sync::Mutex<HashMap<String, (Option<f64>, Instant)>>,
}

/// Whether a turn may use tools, and if not why (N-923k).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum ToolsState {
    Allowed,
    SwitchedOff,
    TooSmall,
    SizeUnknown,
}

impl ToolsState {
    /// The word the settings page reads.
    pub fn as_str(self) -> &'static str {
        match self {
            ToolsState::Allowed => "allowed",
            ToolsState::SwitchedOff => "switched-off",
            ToolsState::TooSmall => "too-small",
            ToolsState::SizeUnknown => "unknown",
        }
    }

    /// The line the chat gets, once per session, when a turn is chat only for this reason.
    pub fn note(self) -> Option<&'static str> {
        match self {
            ToolsState::Allowed => None,
            ToolsState::SwitchedOff => Some("Tools are switched off for this model. It can answer questions and look at pictures."),
            ToolsState::TooSmall => Some("This model is too small to change this computer. It can answer questions and look at pictures."),
            ToolsState::SizeUnknown => Some("nisse could not find out how big this model is, so it can only answer questions and look at pictures."),
        }
    }
}

/// How long a model's size is remembered: a model changes size only when the person picks another one, which is a different key.
const SIZE_TTL: Duration = Duration::from_secs(600);
/// A size that could not be found is asked for again sooner: the server may only be starting.
const UNKNOWN_SIZE_TTL: Duration = Duration::from_secs(30);

impl Resolver {
    pub fn new(prober: Arc<dyn Prober>, opts: HealthOptions) -> Resolver {
        Resolver {
            prober,
            opts,
            entries: Mutex::new(HashMap::new()),
            connectivity: std::sync::Mutex::new(None),
            sizer: std::sync::Mutex::new(None),
            sizes: std::sync::Mutex::new(HashMap::new()),
        }
    }

    /// Lets the resolver learn how big an Ollama model is, so that a model of seven billion parameters or more gets tools (N-923k). Without it (the
    /// default) an Ollama model's size is not known and it answers chat only.
    pub fn with_sizer(self, sizer: Arc<dyn Sizer>) -> Resolver {
        self.set_sizer(sizer);
        self
    }

    /// The same, for a resolver that is already shared.
    pub fn set_sizer(&self, sizer: Arc<dyn Sizer>) {
        *self.sizer.lock().expect("sizer lock") = Some(sizer);
    }

    /// Whether a turn on this backend may use tools (N-923k): any backend that is not Ollama, and an Ollama one whose model is big enough and not switched off.
    pub async fn tools_allowed(&self, backend: &Backend) -> bool {
        self.tools_state(backend).await == ToolsState::Allowed
    }

    /// Why a turn on this backend has tools or has not.
    pub async fn tools_state(&self, backend: &Backend) -> ToolsState {
        self.tools_info(backend).await.1
    }

    /// The model's size in billions of parameters (None: not known) and the tools state, for the settings page. A backend that is switched off
    /// still has its size shown, so the person can see why the switch is there.
    pub async fn tools_info(&self, backend: &Backend) -> (Option<f64>, ToolsState) {
        if backend.kind != BackendKind::Ollama {
            return (None, ToolsState::Allowed);
        }
        let key = format!("{}|{}|{}", backend.name, backend.base_url.as_deref().unwrap_or(""), backend.model.as_deref().unwrap_or(""));
        let remembered = {
            let sizes = self.sizes.lock().expect("sizes lock");
            sizes.get(&key).filter(|(size, at)| at.elapsed() < if size.is_some() { SIZE_TTL } else { UNKNOWN_SIZE_TTL }).map(|(size, _)| *size)
        };
        let size = match remembered {
            Some(size) => size,
            None => {
                let sizer = self.sizer.lock().expect("sizer lock").clone();
                let size = match sizer {
                    Some(sizer) => sizer.billions(backend).await,
                    None => None,
                };
                self.sizes.lock().expect("sizes lock").insert(key, (size, Instant::now()));
                size
            }
        };
        let state = match size {
            None => ToolsState::SizeUnknown,
            Some(b) if b < nisse_config::TOOLS_MIN_BILLIONS => ToolsState::TooSmall,
            Some(_) if backend.tools == Some(false) => ToolsState::SwitchedOff,
            Some(_) => ToolsState::Allowed,
        };
        (size, state)
    }

    /// Lets a turn for a backend that needs the internet step down to the config's offline backend while it is away. Without it
    /// (the default) the internet is believed to be there.
    pub fn with_connectivity(self, connectivity: Arc<dyn Connectivity>) -> Resolver {
        self.set_connectivity(connectivity);
        self
    }

    /// The same, for a resolver that is already shared.
    pub fn set_connectivity(&self, connectivity: Arc<dyn Connectivity>) {
        *self.connectivity.lock().expect("connectivity lock") = Some(connectivity);
    }

    /// Whether the backend can be used now. Only an Ollama backend is probed, at most once per remembered period: the Max account,
    /// a provider CLI and an `api` backend (a company's web address) are the CLI's own login and network, not a machine that may be away.
    pub async fn is_up(&self, backend: &Backend) -> bool {
        if backend.kind != BackendKind::Ollama {
            return true;
        }
        let now = Instant::now();
        {
            let entries = self.entries.lock().await;
            if let Some(entry) = entries.get(&backend.name) {
                let ttl = match entry.state {
                    State::Up => self.opts.ttl_up,
                    State::Down => self.opts.ttl_down,
                };
                if now.duration_since(entry.checked_at) < ttl {
                    return entry.state == State::Up;
                }
            }
        }
        let ok = self.prober.reachable(backend).await;
        let mut entries = self.entries.lock().await;
        let state = match entries.get_mut(&backend.name) {
            // Seen for the first time: believed at once.
            None => {
                let state = if ok { State::Up } else { State::Down };
                entries.insert(
                    backend.name.clone(),
                    Entry {
                        state,
                        good_streak: u32::from(ok),
                        checked_at: now,
                    },
                );
                state
            }
            Some(entry) => {
                match (entry.state, ok) {
                    (State::Up, true) => {}
                    (State::Up, false) => {
                        entry.state = State::Down;
                        entry.good_streak = 0;
                    }
                    (State::Down, true) => {
                        entry.good_streak += 1;
                        if entry.good_streak >= self.opts.ups_needed {
                            entry.state = State::Up;
                        }
                    }
                    (State::Down, false) => entry.good_streak = 0,
                }
                entry.checked_at = now;
                entry.state
            }
        };
        state == State::Up
    }

    /// The backend to use for `requested`: itself when it is reachable, else the first reachable one in its fallback
    /// chain. `Err` lists what was tried.
    pub async fn resolve(&self, config: &Config, requested: &Backend) -> Result<Resolution, Unreachable> {
        // The internet is away and this backend needs it: the offline backend the config names, or the normal path when none is named.
        if requested.needs_internet() {
            let connectivity = self.connectivity.lock().expect("connectivity lock").clone();
            if let (Some(connectivity), Some(local)) = (connectivity, config.offline_backend()) {
                if !connectivity.online().await {
                    if self.is_up(local).await {
                        return Ok(Resolution {
                            backend: local.clone(),
                            requested: requested.name.clone(),
                            fell_back: true,
                            note: Some(OFFLINE_NOTE.to_string()),
                            offline: true,
                        });
                    }
                    return Err(Unreachable {
                        tried: vec![local.name.clone()],
                        switched_off: false,
                    });
                }
            }
        }
        let mut tried = Vec::new();
        let chain = config.fallback_chain(requested);
        for (index, candidate) in std::iter::once(requested).chain(chain.iter().copied()).enumerate() {
            if self.is_up(candidate).await {
                let fell_back = index > 0;
                let note = fell_back.then(|| {
                    format!(
                        "[{} is not reachable; using {} for this message]",
                        requested.name, candidate.name
                    )
                });
                return Ok(Resolution {
                    backend: candidate.clone(),
                    requested: requested.name.clone(),
                    fell_back,
                    note,
                    offline: false,
                });
            }
            tried.push(candidate.name.clone());
        }
        Err(Unreachable {
            tried,
            switched_off: !config.fallback_enabled && requested.fallback.is_some(),
        })
    }
}
