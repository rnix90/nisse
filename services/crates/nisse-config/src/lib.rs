// SPDX-License-Identifier: GPL-2.0-or-later
//! Which AI backend nisse talks to: the Max account or an Ollama endpoint (local or on the network), with a main backend
//! and per-category routes (N-210).

use std::collections::BTreeMap;
use std::io;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Deserializer};

/// How much the AI may do without asking. `Supervised` sessions send each permission prompt of the Claude CLI to the
/// approvals queue (the host protocol, N-222); without a queue they fall back to the CLI's default mode, which denies
/// anything that would need a prompt in print mode.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum Authority {
    #[default]
    Autonomous,
    Supervised,
}

impl Authority {
    pub fn as_str(self) -> &'static str {
        match self {
            Authority::Autonomous => "autonomous",
            Authority::Supervised => "supervised",
        }
    }
}

/// Only the exact string "on" (or no setting at all) allows fallbacks: a step up can send work off this machine, so a
/// typo or a wrong type fails closed to off.
fn lenient_on<'de, D: Deserializer<'de>>(deserializer: D) -> Result<bool, D::Error> {
    let value = toml::Value::deserialize(deserializer)?;
    Ok(value.as_str() == Some("on"))
}

fn default_fallback_enabled() -> bool {
    true
}

/// Only the exact string "autonomous" grants autonomy; anything else (a typo, a wrong type) fails closed.
fn lenient_authority<'de, D: Deserializer<'de>>(deserializer: D) -> Result<Authority, D::Error> {
    let value = toml::Value::deserialize(deserializer)?;
    Ok(if value.as_str() == Some("autonomous") {
        Authority::Autonomous
    } else {
        Authority::Supervised
    })
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Hash, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum BackendKind {
    Max,
    Ollama,
    /// OpenAI's Codex CLI, signed in with the person's own account (N-921).
    Codex,
    /// Google's Antigravity CLI, `agy` (N-921d). Google ended Gemini CLI for personal accounts on 2026-06-18, so there is no `gemini` kind.
    Antigravity,
    /// xAI's Grok Build CLI (N-921).
    Grok,
    /// Another company's Anthropic-compatible address, reached through Claude Code with a key kept in the wallet (N-921f).
    Api,
}

impl BackendKind {
    /// The word used in the file and in the panel.
    pub fn as_str(self) -> &'static str {
        match self {
            BackendKind::Max => "max",
            BackendKind::Ollama => "ollama",
            BackendKind::Codex => "codex",
            BackendKind::Antigravity => "antigravity",
            BackendKind::Grok => "grok",
            BackendKind::Api => "api",
        }
    }

    pub fn parse(word: &str) -> Option<BackendKind> {
        [BackendKind::Max, BackendKind::Ollama, BackendKind::Codex, BackendKind::Antigravity, BackendKind::Grok, BackendKind::Api]
            .into_iter()
            .find(|k| k.as_str() == word)
    }

    /// True for a vendor's own CLI signed in as the person (not Claude Code): its work goes to that company.
    pub fn is_provider_cli(self) -> bool {
        matches!(self, BackendKind::Codex | BackendKind::Antigravity | BackendKind::Grok)
    }

    /// Whether the picture tools can use it: they only talk to Claude or an Ollama model.
    pub fn can_be_eye(self) -> bool {
        matches!(self, BackendKind::Max | BackendKind::Ollama)
    }
}

/// What kind of work a request is, for routing: each category can go to its own backend (`[routes]` in the file); a
/// category with no route uses the main backend.
#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Hash)]
pub enum Category {
    /// Conversation and code work: what a panel session does.
    Chat,
    /// Looking at images.
    Vision,
    /// Jobs nobody is waiting on (summaries, digests, maintenance).
    Background,
}

impl Category {
    pub const ALL: [Category; 3] = [Category::Chat, Category::Vision, Category::Background];

    pub fn as_str(self) -> &'static str {
        match self {
            Category::Chat => "chat",
            Category::Vision => "vision",
            Category::Background => "background",
        }
    }

    pub fn parse(text: &str) -> Option<Category> {
        Category::ALL.into_iter().find(|c| c.as_str() == text)
    }
}

/// Where a backend is, in the three ways the design cares about.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Target {
    /// The Max account, through the CLI's own login.
    MaxAccount,
    /// Ollama on this machine.
    LocalOllama,
    /// Ollama on another machine (LAN or VPN); it may be away.
    RemoteOllama,
    /// A vendor's own CLI signed in as the person (Codex, Antigravity, Grok Build): the work goes to that company (N-921).
    ProviderAccount,
}

impl Target {
    pub fn as_str(self) -> &'static str {
        match self {
            Target::MaxAccount => "max-account",
            Target::LocalOllama => "local-ollama",
            Target::RemoteOllama => "remote-ollama",
            Target::ProviderAccount => "provider-account",
        }
    }
}

#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct Backend {
    pub name: String,
    pub kind: BackendKind,
    pub base_url: Option<String>,
    pub model: Option<String>,
    /// The backend to step up to when this one is not reachable (N-212, N-213). Followed in order; the chain ends at a
    /// backend with none. Ignored when the top-level `fallback` switch is off.
    #[serde(default)]
    pub fallback: Option<String>,
    /// Whether turns on this Ollama backend may use tools (N-923k). Not said means yes, but only for a model of at least [`TOOLS_MIN_BILLIONS`]
    /// billion parameters: a smaller one answers questions and looks at pictures and cannot change the computer.
    #[serde(default)]
    pub tools: Option<bool>,
    /// How an `api` backend is spoken to (N-921j): `style = "openai"` for a provider with only an OpenAI-style API, which nisse's own gateway translates for. Not said
    /// means Anthropic's style, which Claude Code speaks itself.
    #[serde(default)]
    pub style: Option<ApiStyle>,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum ApiStyle {
    Anthropic,
    OpenAi,
}

impl ApiStyle {
    pub fn as_str(self) -> &'static str {
        match self {
            ApiStyle::Anthropic => "anthropic",
            ApiStyle::OpenAi => "openai",
        }
    }
}

/// The smallest model, in billions of parameters, that the settings let run with tools (Bert, 2026-12-22).
pub const TOOLS_MIN_BILLIONS: f64 = 7.0;

/// A model's size in billions of parameters from the words Ollama uses for it ("2.3B", "7B", "566M", "1.2T").
pub fn parameter_billions(text: &str) -> Option<f64> {
    let text = text.trim();
    let unit = text.chars().last()?.to_ascii_uppercase();
    let number: f64 = text[..text.len() - 1].trim().parse().ok().filter(|n: &f64| n.is_finite() && *n > 0.0)?;
    match unit {
        'K' => Some(number / 1_000_000.0),
        'M' => Some(number / 1000.0),
        'B' => Some(number),
        'T' => Some(number * 1000.0),
        _ => None,
    }
}

impl Backend {
    /// Whether a turn on this backend may use tools, given the size of its model (None: not known). Only an Ollama model is limited by size.
    pub fn tools_allowed(&self, billions: Option<f64>) -> bool {
        if self.kind != BackendKind::Ollama {
            return true;
        }
        self.tools.unwrap_or(true) && billions.is_some_and(|b| b >= TOOLS_MIN_BILLIONS)
    }

    /// The wallet name of this backend's key (`api` backends only): "api-key-" and the backend's name in lowercase letters, digits
    /// and dashes, 40 characters at most (the wallet's rule, `nisse-secrets`).
    pub fn key_secret(&self) -> Option<String> {
        if self.kind != BackendKind::Api {
            return None;
        }
        let mut slug = String::new();
        for c in self.name.chars().flat_map(|c| c.to_lowercase()) {
            if c.is_ascii_alphanumeric() {
                slug.push(c);
            } else if !slug.ends_with('-') {
                slug.push('-');
            }
        }
        let slug = slug.trim_matches('-');
        let slug = if slug.is_empty() { "backend" } else { slug };
        let mut name = format!("api-key-{slug}");
        name.truncate(40);
        Some(name.trim_end_matches('-').to_string())
    }

    /// Whether this backend needs the internet to answer (N-923d): the Max account and the provider CLIs always do; an `api` backend does
    /// unless its address is a loopback, private or link-local IP (a gateway at home). An Ollama backend is on this computer or the
    /// home network. A name that is not an IP is believed to be on the internet.
    pub fn needs_internet(&self) -> bool {
        match self.kind {
            BackendKind::Max | BackendKind::Codex | BackendKind::Antigravity | BackendKind::Grok => true,
            BackendKind::Ollama => false,
            BackendKind::Api => match self.base_url.as_deref().and_then(host_of).and_then(|h| h.parse::<std::net::IpAddr>().ok()) {
                Some(std::net::IpAddr::V4(ip)) => !(ip.is_loopback() || ip.is_private() || ip.is_link_local()),
                Some(std::net::IpAddr::V6(ip)) => !ip.is_loopback(),
                None => true,
            },
        }
    }

    /// Where to connect for an Ollama backend; `None` for the Max account or an address that is not an http(s) one.
    pub fn endpoint(&self) -> Option<Endpoint> {
        if self.kind != BackendKind::Ollama {
            return None;
        }
        let (host, port, tls) = parse_http(self.base_url.as_deref()?)?;
        Some(Endpoint {
            host,
            port: port.unwrap_or(if tls { 443 } else { 80 }),
            tls,
        })
    }

    /// Max account, local Ollama or remote Ollama. An Ollama address that is this machine (`localhost`, `127.x.x.x`,
    /// `::1`) is local; any other host is remote.
    pub fn target(&self) -> Target {
        match self.kind {
            BackendKind::Max => Target::MaxAccount,
            BackendKind::Codex | BackendKind::Antigravity | BackendKind::Grok | BackendKind::Api => Target::ProviderAccount,
            BackendKind::Ollama => match self.base_url.as_deref().and_then(host_of) {
                Some(host) if is_this_machine(&host) => Target::LocalOllama,
                _ => Target::RemoteOllama,
            },
        }
    }
}

/// A backend's address as a connection.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Endpoint {
    /// Lower case; an IPv6 address without its brackets.
    pub host: String,
    pub port: u16,
    pub tls: bool,
}

/// An http(s) address taken apart: host, explicit port if any, and whether it is https.
fn parse_http(url: &str) -> Option<(String, Option<u16>, bool)> {
    let lower = url.get(..8).unwrap_or(url).to_ascii_lowercase();
    let (tls, rest) = if lower.starts_with("https://") {
        (true, &url[8..])
    } else if lower.starts_with("http://") {
        (false, &url[7..])
    } else {
        return None;
    };
    let authority = rest.split(['/', '?', '#']).next()?;
    if authority.is_empty() || authority.chars().any(|c| c.is_whitespace()) {
        return None;
    }
    let authority = authority.rsplit('@').next()?;
    let (host, port_text) = if let Some(inner) = authority.strip_prefix('[') {
        let (host, after) = inner.split_once(']')?;
        (host.to_string(), after.strip_prefix(':'))
    } else {
        match authority.split_once(':') {
            Some((host, port)) => (host.to_string(), Some(port)),
            None => (authority.to_string(), None),
        }
    };
    if host.is_empty() {
        return None;
    }
    let port = match port_text {
        Some(text) => Some(text.parse::<u16>().ok()?),
        None => None,
    };
    Some((host.to_ascii_lowercase(), port, tls))
}

/// The host of an http(s) address, or `None` if it is not one.
fn host_of(url: &str) -> Option<String> {
    parse_http(url).map(|(host, _, _)| host)
}

fn is_this_machine(host: &str) -> bool {
    host == "localhost" || host == "::1" || host.parse::<std::net::Ipv4Addr>().is_ok_and(|ip| ip.is_loopback())
}

#[derive(Debug, Clone, PartialEq, Eq, Deserialize)]
pub struct Config {
    pub main: String,
    pub backends: Vec<Backend>,
    /// Category ("chat", "vision" or "background") to backend name; a category with no entry uses `main`.
    #[serde(default)]
    pub routes: BTreeMap<String, String>,
    /// `fallback = "on" | "off"` at the top of the file: whether a backend that is not reachable steps up to the
    /// fallback named in its entry. On when absent; anything but the exact string "on" counts as off.
    #[serde(
        default = "default_fallback_enabled",
        rename = "fallback",
        deserialize_with = "lenient_on"
    )]
    pub fallback_enabled: bool,
    /// `authority = "autonomous" | "supervised"` at the top of the file; autonomous when absent.
    #[serde(default, deserialize_with = "lenient_authority")]
    pub authority: Authority,
    /// `approval_expiry_secs = 900` at the top of the file: how long an approval waits for an answer before it
    /// expires (and counts as denied). Fifteen minutes when absent; zero is refused.
    #[serde(default = "default_approval_expiry_secs")]
    pub approval_expiry_secs: u64,
    /// `eye_pictures = false` is "Never Send Pictures to Claude" (N-621): with a model eye, no picture of the screen
    /// reaches the session. Strictly a boolean, so a mistyped value is an error and not a quiet "send them".
    #[serde(default = "default_eye_pictures")]
    pub eye_pictures: bool,
    /// `offline = "NAME"` at the top of the file (N-923d): the Ollama backend the AI steps down to when the internet is away, so
    /// that a question is still answered (chat and pictures, no tools). None when absent: nothing steps down.
    #[serde(default)]
    pub offline: Option<String>,
}

fn default_eye_pictures() -> bool {
    true
}

/// The system's default backends (N-923d), shipped by the local model's package: the Max account and the local model it steps down to
/// offline. Used when a person has no `backends.toml` of their own.
pub const SYSTEM_CONFIG: &str = "/etc/nisse/backends.toml";

/// The config of a person who has set nothing up: the system's file when it loads, else the Max account alone. A damaged system file
/// must not stop the AI, so it falls back quietly (it is a package's file, not the person's).
pub fn default_config_from(system: &Path) -> Config {
    load(system).unwrap_or_else(|_| Config::default_max())
}

/// The system's default eye, written by first-boot setup.
pub const EYE_DEFAULT: &str = "/etc/nisse/eye.toml";

/// Who looks at the screen for the AI (N-621).
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Eye {
    /// The session's own model is given the picture.
    Claude,
    /// A model that describes the screen and finds things on it. Its fallback is never followed.
    Model(Backend),
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct EyeSetting {
    pub eye: Eye,
    /// Whether pictures may still reach the session when the eye is a model.
    pub pictures: bool,
}

/// `eye.toml`: one backend, without a name.
#[derive(Deserialize)]
struct SystemEye {
    kind: BackendKind,
    base_url: Option<String>,
    model: Option<String>,
}

/// The system's default eye; None when there is no such file.
pub fn load_system_eye(path: &Path) -> Result<Option<Backend>, ConfigError> {
    let text = match std::fs::read_to_string(path) {
        Ok(text) => text,
        Err(e) if e.kind() == io::ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(ConfigError::Io(e)),
    };
    let file: SystemEye = toml::from_str(&text).map_err(ConfigError::Parse)?;
    let backend = Backend {
        name: "eye".into(),
        kind: file.kind,
        base_url: file.base_url,
        model: file.model,
        fallback: None,
        tools: None,
        style: None,
    };
    if backend.kind == BackendKind::Ollama {
        let missing = |field| ConfigError::MissingField {
            backend: "eye".into(),
            field,
        };
        let url = backend.base_url.clone().ok_or_else(|| missing("base_url"))?;
        if backend.endpoint().is_none() {
            return Err(ConfigError::BadUrl {
                backend: "eye".into(),
                url,
            });
        }
        if backend.model.as_deref().unwrap_or_default().is_empty() {
            return Err(missing("model"));
        }
    }
    Ok(Some(backend))
}

/// The eye as it stands now, from the person's settings and the system's default. A file that is missing means its
/// default; a file that cannot be read or understood is an error, so that a mistake never sends pictures to Claude.
pub fn load_eye(user: &Path, system: &Path) -> Result<EyeSetting, ConfigError> {
    let config = match load(user) {
        Ok(config) => config,
        Err(ConfigError::NotFound) => Config::default_max(),
        Err(e) => return Err(e),
    };
    // The system's default matters only when the person has not chosen an eye of their own.
    let default = match config.routes.contains_key(Category::Vision.as_str()) {
        true => None,
        false => load_system_eye(system)?,
    };
    Ok(EyeSetting {
        eye: config.eye(default.as_ref()),
        pictures: config.eye_pictures,
    })
}

fn default_approval_expiry_secs() -> u64 {
    900
}

#[derive(Debug, thiserror::Error)]
pub enum ConfigError {
    #[error("config file not found")]
    NotFound,
    #[error("cannot read config: {0}")]
    Io(io::Error),
    #[error("invalid config: {0}")]
    Parse(toml::de::Error),
    #[error("approval_expiry_secs must be at least 1")]
    BadApprovalExpiry,
    #[error("main backend {0:?} is not defined")]
    UnknownMain(String),
    #[error("route {category:?} points at undefined backend {backend:?}")]
    UnknownRoute { category: String, backend: String },
    #[error("route for unknown category {0:?} (known: chat, vision, background)")]
    UnknownCategory(String),
    #[error("backend {backend:?} needs {field}")]
    MissingField { backend: String, field: &'static str },
    #[error("backend {backend:?} has an address that is not an http or https web address: {url:?}")]
    BadUrl { backend: String, url: String },
    #[error("backend {0:?} is a Max backend and takes no base_url")]
    MaxWithAddress(String),
    #[error("backend {0:?} is a provider CLI signed in as the person and takes no base_url")]
    ProviderWithAddress(String),
    #[error("the Eye route names {0:?}, a provider: the picture tools can only use Claude or an Ollama model")]
    EyeNeedsPictureBackend(String),
    #[error("backend {0:?} is not an api backend, so it has no style")]
    StyleNeedsApi(String),
    #[error("backend {0:?} is not an Ollama backend, so it has no tools switch")]
    ToolsNeedOllama(String),
    #[error("backend name {0:?} is used twice")]
    DuplicateBackend(String),
    #[error("a backend has an empty name")]
    EmptyName,
    #[error("backend {backend:?} names an unknown fallback {fallback:?}")]
    UnknownFallback { backend: String, fallback: String },
    #[error("the offline backend {0:?} is not in the configuration")]
    UnknownOffline(String),
    #[error("the offline backend {0:?} is not an Ollama backend: only one on this computer or the home network can answer with no internet")]
    OfflineNeedsOllama(String),
    #[error("invalid settings: {0}")]
    Invalid(String),
    #[error("the fallbacks starting at backend {0:?} lead back to a backend already in the chain")]
    FallbackLoop(String),
}

impl Config {
    /// What a fresh install uses until the user configures anything.
    pub fn default_max() -> Config {
        Config {
            main: "max".into(),
            backends: vec![Backend {
                name: "max".into(),
                kind: BackendKind::Max,
                base_url: None,
                model: None,
                fallback: None,
                tools: None,
                style: None,
            }],
            routes: BTreeMap::new(),
            fallback_enabled: true,
            authority: Authority::Autonomous,
            approval_expiry_secs: default_approval_expiry_secs(),
            eye_pictures: true,
            offline: None,
        }
    }

    /// The backend a turn steps down to when the internet is away, when one is named.
    pub fn offline_backend(&self) -> Option<&Backend> {
        let name = self.offline.as_deref()?;
        self.backends.iter().find(|b| b.name == name)
    }

    /// Who looks at the screen: the "vision" route, else the system's default, else Claude. Unlike other kinds of work
    /// a missing route does not mean the main backend.
    pub fn eye(&self, system: Option<&Backend>) -> Eye {
        let routed = self
            .routes
            .get(Category::Vision.as_str())
            .and_then(|name| self.backends.iter().find(|b| &b.name == name));
        match routed.or(system) {
            Some(backend) if backend.kind == BackendKind::Ollama => Eye::Model(backend.clone()),
            // No eye chosen anywhere, and pictures are never to go to Claude (N-923e): the local model the offline step-down uses looks at the
            // screen, so the setting works on every install. A person who has not asked for it keeps Claude as the eye.
            None if !self.eye_pictures => self.offline_backend().map_or(Eye::Claude, |b| Eye::Model(b.clone())),
            _ => Eye::Claude,
        }
    }

    /// The backend for a kind of work: its route, or the main backend when it has none.
    pub fn backend_for(&self, category: Category) -> &Backend {
        self.routes
            .get(category.as_str())
            .and_then(|name| self.backends.iter().find(|b| &b.name == name))
            .unwrap_or_else(|| self.main_backend())
    }

    /// The backends to try, in order, when `backend` is not reachable: the one it names, then the one that names, and so
    /// on. Empty when it names none or when fallbacks are switched off.
    pub fn fallback_chain(&self, backend: &Backend) -> Vec<&Backend> {
        let mut chain = Vec::new();
        if !self.fallback_enabled {
            return chain;
        }
        let mut next = backend.fallback.as_deref();
        while let Some(name) = next {
            let Some(found) = self.backends.iter().find(|b| b.name == name) else {
                break;
            };
            if chain.len() > self.backends.len() {
                break; // cannot happen in a validated config; never loops forever anyway
            }
            chain.push(found);
            next = found.fallback.as_deref();
        }
        chain
    }

    /// The whole config as the file the daemon reads. Comments of a hand-edited file are not kept.
    pub fn to_toml(&self) -> String {
        use toml::Value;
        let text = |s: &str| Value::String(s.to_string());
        let mut top = toml::Table::new();
        top.insert("authority".into(), text(self.authority.as_str()));
        top.insert(
            "approval_expiry_secs".into(),
            Value::Integer(self.approval_expiry_secs.min(i64::MAX as u64) as i64),
        );
        top.insert(
            "fallback".into(),
            text(if self.fallback_enabled { "on" } else { "off" }),
        );
        top.insert("main".into(), text(&self.main));
        if !self.eye_pictures {
            top.insert("eye_pictures".into(), Value::Boolean(false));
        }
        if let Some(offline) = &self.offline {
            top.insert("offline".into(), text(offline));
        }
        let backends: Vec<Value> = self
            .backends
            .iter()
            .map(|b| {
                let mut t = toml::Table::new();
                t.insert("name".into(), text(&b.name));
                t.insert(
                    "kind".into(),
                    text(b.kind.as_str()),
                );
                for (key, value) in [
                    ("base_url", &b.base_url),
                    ("model", &b.model),
                    ("fallback", &b.fallback),
                ] {
                    if let Some(v) = value.as_deref().filter(|v| !v.is_empty()) {
                        t.insert(key.into(), text(v));
                    }
                }
                if let Some(tools) = b.tools {
                    t.insert("tools".into(), Value::Boolean(tools));
                }
                if let Some(style) = b.style {
                    t.insert("style".into(), text(style.as_str()));
                }
                Value::Table(t)
            })
            .collect();
        top.insert("backends".into(), Value::Array(backends));
        if !self.routes.is_empty() {
            let routes: toml::Table = self.routes.iter().map(|(k, v)| (k.clone(), text(v))).collect();
            top.insert("routes".into(), Value::Table(routes));
        }
        let body = toml::to_string(&top).unwrap_or_default();
        format!(
            "# Written by nisse (the settings panel). You can edit it by hand; comments are not kept when it is saved again.\n{body}"
        )
    }

    /// The config as the settings panel edits it, plus the `target` of each backend for display.
    pub fn to_json(&self) -> serde_json::Value {
        use serde_json::json;
        let backends: Vec<serde_json::Value> = self
            .backends
            .iter()
            .map(|b| {
                json!({
                    "name": b.name,
                    "kind": b.kind.as_str(),
                    "base_url": b.base_url,
                    "model": b.model,
                    "fallback": b.fallback,
                    "tools": b.tools,
                    "style": b.style.map(ApiStyle::as_str),
                    // derived, for the panel's key box; reading a config ignores it
                    "key_secret": b.key_secret(),
                })
            })
            .collect();
        let targets: serde_json::Map<String, serde_json::Value> = self
            .backends
            .iter()
            .map(|b| (b.name.clone(), json!(b.target().as_str())))
            .collect();
        json!({
            "authority": self.authority.as_str(),
            "approval_expiry_secs": self.approval_expiry_secs,
            "fallback": self.fallback_enabled,
            "eye_pictures": self.eye_pictures,
            "offline": self.offline,
            "main": self.main,
            "backends": backends,
            "routes": self.routes,
            "targets": targets,
        })
    }

    /// A config from what the settings panel sends, checked exactly like the file is. Optional fields may be left out.
    pub fn from_json(v: &serde_json::Value) -> Result<Config, ConfigError> {
        let bad = |what: &str| ConfigError::Invalid(what.to_string());
        let obj = v.as_object().ok_or_else(|| bad("the settings are not an object"))?;
        let main = obj
            .get("main")
            .and_then(|m| m.as_str())
            .ok_or_else(|| bad("main must name a backend"))?
            .to_string();
        let list = obj
            .get("backends")
            .and_then(|b| b.as_array())
            .ok_or_else(|| bad("backends must be a list"))?;
        let optional = |b: &serde_json::Value, key: &str| -> Option<String> {
            b.get(key)
                .and_then(|x| x.as_str())
                .filter(|x| !x.is_empty())
                .map(String::from)
        };
        let mut backends = Vec::new();
        for b in list {
            let name = b
                .get("name")
                .and_then(|n| n.as_str())
                .ok_or_else(|| bad("every backend needs a name"))?
                .to_string();
            let kind = match b.get("kind").and_then(|k| k.as_str()).and_then(BackendKind::parse) {
                Some(kind) => kind,
                None => return Err(bad("a backend kind is max, ollama, codex, antigravity, grok or api")),
            };
            backends.push(Backend {
                name,
                kind,
                base_url: optional(b, "base_url"),
                model: optional(b, "model"),
                fallback: optional(b, "fallback"),
                tools: match b.get("tools") {
                    None | Some(serde_json::Value::Null) => None,
                    Some(v) => Some(v.as_bool().ok_or_else(|| bad("tools is true or false"))?),
                },
                style: match b.get("style") {
                    None | Some(serde_json::Value::Null) => None,
                    Some(v) => Some(serde_json::from_value(v.clone()).map_err(|_| bad("style is anthropic or openai"))?),
                },
            });
        }
        let mut routes = BTreeMap::new();
        match obj.get("routes") {
            None | Some(serde_json::Value::Null) => {}
            Some(serde_json::Value::Object(map)) => {
                for (category, backend) in map {
                    let name = backend.as_str().ok_or_else(|| bad("a route names a backend"))?;
                    routes.insert(category.clone(), name.to_string());
                }
            }
            Some(_) => return Err(bad("routes must be an object")),
        }
        // Only the exact word keeps the AI autonomous; anything else is supervised (same rule as the file).
        let authority = match obj.get("authority") {
            None | Some(serde_json::Value::Null) => Authority::Autonomous,
            Some(a) if a.as_str() == Some("autonomous") => Authority::Autonomous,
            Some(_) => Authority::Supervised,
        };
        let approval_expiry_secs = match obj.get("approval_expiry_secs") {
            None | Some(serde_json::Value::Null) => default_approval_expiry_secs(),
            Some(n) => n
                .as_u64()
                .ok_or_else(|| bad("approval_expiry_secs must be a whole number"))?,
        };
        let fallback_enabled = match obj.get("fallback") {
            None | Some(serde_json::Value::Null) => true,
            Some(f) => f.as_bool().ok_or_else(|| bad("fallback is true or false"))?,
        };
        let eye_pictures = match obj.get("eye_pictures") {
            None | Some(serde_json::Value::Null) => true,
            Some(f) => f.as_bool().ok_or_else(|| bad("eye_pictures is true or false"))?,
        };
        let offline = match obj.get("offline") {
            None | Some(serde_json::Value::Null) => None,
            Some(v) => match v.as_str() {
                Some("") => None,
                Some(name) => Some(name.to_string()),
                None => return Err(bad("offline is a backend name")),
            },
        };
        Config {
            main,
            backends,
            routes,
            fallback_enabled,
            authority,
            approval_expiry_secs,
            eye_pictures,
            offline,
        }
        .validate()
    }

    pub fn main_backend(&self) -> &Backend {
        self.backends
            .iter()
            .find(|b| b.name == self.main)
            .expect("config was validated: main backend exists")
    }

    fn validate(self) -> Result<Config, ConfigError> {
        if self.approval_expiry_secs == 0 {
            return Err(ConfigError::BadApprovalExpiry);
        }
        let mut seen = std::collections::BTreeSet::new();
        for backend in &self.backends {
            if backend.name.is_empty() {
                return Err(ConfigError::EmptyName);
            }
            if !seen.insert(backend.name.as_str()) {
                return Err(ConfigError::DuplicateBackend(backend.name.clone()));
            }
            if backend.tools.is_some() && backend.kind != BackendKind::Ollama {
                return Err(ConfigError::ToolsNeedOllama(backend.name.clone()));
            }
            if backend.style.is_some() && backend.kind != BackendKind::Api {
                return Err(ConfigError::StyleNeedsApi(backend.name.clone()));
            }
            match backend.kind {
                BackendKind::Max => {
                    if backend.base_url.as_deref().is_some_and(|u| !u.is_empty()) {
                        return Err(ConfigError::MaxWithAddress(backend.name.clone()));
                    }
                }
                BackendKind::Codex | BackendKind::Antigravity | BackendKind::Grok => {
                    if backend.base_url.as_deref().is_some_and(|u| !u.is_empty()) {
                        return Err(ConfigError::ProviderWithAddress(backend.name.clone()));
                    }
                }
                BackendKind::Ollama | BackendKind::Api => {
                    let url = backend.base_url.as_deref().unwrap_or_default();
                    if url.is_empty() {
                        return Err(ConfigError::MissingField {
                            backend: backend.name.clone(),
                            field: "base_url",
                        });
                    }
                    if host_of(url).is_none() {
                        return Err(ConfigError::BadUrl {
                            backend: backend.name.clone(),
                            url: url.to_string(),
                        });
                    }
                    if backend.model.as_deref().unwrap_or_default().is_empty() {
                        return Err(ConfigError::MissingField {
                            backend: backend.name.clone(),
                            field: "model",
                        });
                    }
                }
            }
        }
        if let Some(offline) = &self.offline {
            match self.backends.iter().find(|b| &b.name == offline) {
                None => return Err(ConfigError::UnknownOffline(offline.clone())),
                Some(b) if b.kind != BackendKind::Ollama => return Err(ConfigError::OfflineNeedsOllama(offline.clone())),
                Some(_) => {}
            }
        }
        for backend in &self.backends {
            if let Some(fallback) = &backend.fallback {
                if !self.backends.iter().any(|b| &b.name == fallback) {
                    return Err(ConfigError::UnknownFallback {
                        backend: backend.name.clone(),
                        fallback: fallback.clone(),
                    });
                }
            }
        }
        for backend in &self.backends {
            let mut seen = std::collections::BTreeSet::new();
            seen.insert(backend.name.as_str());
            let mut next = backend.fallback.as_deref();
            while let Some(name) = next {
                if !seen.insert(name) {
                    return Err(ConfigError::FallbackLoop(backend.name.clone()));
                }
                next = self
                    .backends
                    .iter()
                    .find(|b| b.name == name)
                    .and_then(|b| b.fallback.as_deref());
            }
        }
        if !self.backends.iter().any(|b| b.name == self.main) {
            return Err(ConfigError::UnknownMain(self.main));
        }
        for category in self.routes.keys() {
            if Category::parse(category).is_none() {
                return Err(ConfigError::UnknownCategory(category.clone()));
            }
        }
        for (category, backend) in &self.routes {
            let Some(found) = self.backends.iter().find(|b| &b.name == backend) else {
                return Err(ConfigError::UnknownRoute {
                    category: category.clone(),
                    backend: backend.clone(),
                });
            };
            if category == Category::Vision.as_str() && !found.kind.can_be_eye() {
                return Err(ConfigError::EyeNeedsPictureBackend(backend.clone()));
            }
        }
        Ok(self)
    }
}

pub fn load(path: &Path) -> Result<Config, ConfigError> {
    let text = std::fs::read_to_string(path).map_err(|e| match e.kind() {
        io::ErrorKind::NotFound => ConfigError::NotFound,
        _ => ConfigError::Io(e),
    })?;
    parse(&text)
}

/// Reads and checks a config from text (what `load` does with the file's content).
pub fn parse(text: &str) -> Result<Config, ConfigError> {
    toml::from_str::<Config>(text).map_err(ConfigError::Parse)?.validate()
}

/// Environment that points the Claude Code CLI at `backend`. Max needs none (its own login is used). An `api` backend needs
/// its key too: see `claude_env_with_key`.
pub fn claude_env(backend: &Backend) -> Vec<(String, String)> {
    claude_env_with_key(backend, None)
}

/// `claude_env` with the key of an `api` backend, read from the wallet at the moment of the turn (never from the config).
pub fn claude_env_with_key(backend: &Backend, key: Option<&str>) -> Vec<(String, String)> {
    match backend.kind {
        BackendKind::Max | BackendKind::Codex | BackendKind::Antigravity | BackendKind::Grok => Vec::new(),
        BackendKind::Api => {
            let mut env = vec![(
                "ANTHROPIC_BASE_URL".to_string(),
                backend.base_url.clone().unwrap_or_default(),
            )];
            if let Some(key) = key {
                env.push(("ANTHROPIC_AUTH_TOKEN".into(), key.to_string()));
            }
            // an Anthropic login's own key must never go to another company
            env.push(("ANTHROPIC_API_KEY".into(), String::new()));
            env.push(("ANTHROPIC_MODEL".into(), backend.model.clone().unwrap_or_default()));
            env
        }
        BackendKind::Ollama => vec![
            (
                "ANTHROPIC_BASE_URL".into(),
                backend.base_url.clone().unwrap_or_default(),
            ),
            ("ANTHROPIC_AUTH_TOKEN".into(), "ollama".into()),
            ("ANTHROPIC_API_KEY".into(), String::new()),
            ("ANTHROPIC_MODEL".into(), backend.model.clone().unwrap_or_default()),
        ],
    }
}

/// Where backends.toml lives: `NISSE_CONFIG`, else `$XDG_CONFIG_HOME/nisse/`, else `~/.config/nisse/`.
pub fn config_path_from(override_path: Option<&str>, xdg_config: Option<&str>, home: Option<&str>) -> PathBuf {
    let set = |v: Option<&str>| v.filter(|s| !s.is_empty()).map(PathBuf::from);
    if let Some(path) = set(override_path) {
        return path;
    }
    if let Some(dir) = set(xdg_config) {
        return dir.join("nisse").join("backends.toml");
    }
    if let Some(dir) = set(home) {
        return dir.join(".config").join("nisse").join("backends.toml");
    }
    PathBuf::from("backends.toml")
}

pub fn default_config_path() -> PathBuf {
    let get = |k: &str| std::env::var(k).ok();
    config_path_from(
        get("NISSE_CONFIG").as_deref(),
        get("XDG_CONFIG_HOME").as_deref(),
        get("HOME").as_deref(),
    )
}
