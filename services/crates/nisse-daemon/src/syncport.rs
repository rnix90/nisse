// SPDX-License-Identifier: GPL-2.0-or-later
//! The way a paired phone or tablet reaches the daemon (N-940d, docs/sync.md). Decided 2026-12-24: over a private network only. The port exists while Sync is on AND
//! Tailscale or Cloudflare WARP is up, on that network's own interface; on ordinary Wi-Fi or a cable nothing ever listens.
//!
//! One TLS 1.3 connection carries frames both ways: four bytes of length (big-endian) and that many bytes of JSON. The device knows this computer by the SHA-256 of its
//! certificate, which it got from the pairing link; the daemon knows the device by the signature on every call (`devices.rs`), so the port itself trusts nobody.
use std::collections::HashMap;
use std::net::{IpAddr, SocketAddr};
use std::path::{Path, PathBuf};
use std::sync::{Arc, Mutex};
use std::time::Duration;

use async_trait::async_trait;
use serde::Deserialize;
use serde_json::{json, Value};
use tokio::io::{AsyncRead, AsyncReadExt, AsyncWrite, AsyncWriteExt};
use tokio::sync::{watch, Notify, Semaphore};
use tokio_rustls::rustls::pki_types::{CertificateDer, PrivatePkcs8KeyDer};
use tokio_rustls::rustls::{self, ServerConfig};
use tokio_rustls::TlsAcceptor;

pub const PORT: u16 = 47620;
/// The interfaces of the private networks nisse offers (N-928): Tailscale's and Cloudflare WARP's.
pub const INTERFACES: [&str; 2] = ["tailscale0", "CloudflareWARP"];
const MAX_FRAME: u32 = 1024 * 1024;
const MAX_CONNECTIONS: usize = 16;
const HANDSHAKE: Duration = Duration::from_secs(10);
/// Longer than the longest wait a call may ask for, so a device that waits for news is not cut off.
const IDLE: Duration = Duration::from_secs(90);
/// How often the interfaces are looked at while Sync is on.
const LOOK: Duration = Duration::from_secs(5);
/// Refused calls a connection may make before it is closed.
const MAX_REFUSED: u32 = 3;

/// What a device can ask for; the daemon answers.
#[async_trait]
pub trait Answers: Send + Sync {
    /// The one-time code from the panel and the device's public key. Ok is the paired device as JSON.
    async fn pair(&self, code: &str, public_key_hex: &str) -> Result<Value, String>;
    /// A signed call. Ok is the answer (`{"ok": ...}`), Err the refusal in words.
    async fn call(&self, request_json: String) -> Result<Value, String>;
}

#[derive(Deserialize)]
#[serde(tag = "op", rename_all = "snake_case")]
enum Ask {
    Pair { code: String, public_key_hex: String },
    Call { request: Value },
}

/// Finds the interfaces to listen on: their names and addresses.
pub type Look = Arc<dyn Fn() -> Vec<(String, IpAddr)> + Send + Sync>;

/// The addresses of the private networks' interfaces that are up, without the link-local ones.
pub fn private_addresses() -> Vec<(String, IpAddr)> {
    let mut out = Vec::new();
    // SAFETY: getifaddrs fills a list that stays valid until freeifaddrs; every pointer is checked before it is read, and the address family says which struct it is.
    unsafe {
        let mut head: *mut libc::ifaddrs = std::ptr::null_mut();
        if libc::getifaddrs(&mut head) != 0 {
            return out;
        }
        let mut at = head;
        while !at.is_null() {
            let i = &*at;
            at = i.ifa_next;
            if i.ifa_addr.is_null() || i.ifa_name.is_null() || i.ifa_flags & libc::IFF_UP as u32 == 0 {
                continue;
            }
            let name = std::ffi::CStr::from_ptr(i.ifa_name).to_string_lossy().into_owned();
            if !INTERFACES.contains(&name.as_str()) {
                continue;
            }
            match i32::from((*i.ifa_addr).sa_family) {
                libc::AF_INET => {
                    let a = &*(i.ifa_addr as *const libc::sockaddr_in);
                    out.push((name, IpAddr::from(a.sin_addr.s_addr.to_ne_bytes())));
                }
                libc::AF_INET6 => {
                    let a = &*(i.ifa_addr as *const libc::sockaddr_in6);
                    let ip = std::net::Ipv6Addr::from(a.sin6_addr.s6_addr);
                    if !ip.is_unicast_link_local() {
                        out.push((name, IpAddr::from(ip)));
                    }
                }
                _ => {}
            }
        }
        libc::freeifaddrs(head);
    }
    reachable(out)
}

/// Those another device can reach, IPv4 before IPv6 for each network. Cloudflare WARP puts one and the same address on every device's interface (172.16.0.2) beside a
/// tunnel address of its own; only the device address a Zero Trust organization gives (100.96.0.0/12, 2606:4700:cf1:1000::/64, or a range of its own) leads here.
pub fn reachable(mut seen: Vec<(String, IpAddr)>) -> Vec<(String, IpAddr)> {
    seen.retain(|(name, ip)| {
        name != "CloudflareWARP"
            || match ip {
                IpAddr::V4(v4) => v4.octets() != [172, 16, 0, 2],
                IpAddr::V6(v6) => v6.segments()[..3] != [0x2606, 0x4700, 0x110],
            }
    });
    seen.sort();
    seen.dedup();
    seen
}

/// This computer's certificate for the port: made once, its key readable by the person alone. Devices pin its fingerprint, so if it is ever lost they pair again.
struct Identity {
    config: Arc<ServerConfig>,
    fingerprint: String,
}

fn private_write(path: &Path, bytes: &[u8]) -> std::io::Result<()> {
    use std::io::Write;
    use std::os::unix::fs::OpenOptionsExt;
    let _ = std::fs::remove_file(path);
    std::fs::OpenOptions::new().write(true).create_new(true).mode(0o600).open(path)?.write_all(bytes)
}

/// The ring provider has no post-quantum key exchange, which is why rustls marks it; the port is reached only through a private network's own encryption, the phones it
/// serves have none either, and the alternative needs a C build of its own.
#[allow(deprecated)]
fn crypto() -> Arc<rustls::crypto::CryptoProvider> {
    Arc::new(rustls::crypto::ring::default_provider())
}

impl Identity {
    fn open(dir: &Path) -> Result<Identity, String> {
        let (cert_file, key_file) = (dir.join("certificate.der"), dir.join("key.der"));
        let kept = std::fs::read(&cert_file).ok().zip(std::fs::read(&key_file).ok());
        if let Some(identity) = kept.and_then(|(c, k)| Identity::from(c, k).ok()) {
            return Ok(identity);
        }
        let made = rcgen::generate_simple_self_signed(vec!["nisse.internal".to_string()]).map_err(|e| e.to_string())?;
        let (cert, key) = (made.cert.der().to_vec(), made.signing_key.serialize_der());
        std::fs::create_dir_all(dir).map_err(|e| e.to_string())?;
        private_write(&key_file, &key).map_err(|e| e.to_string())?;
        private_write(&cert_file, &cert).map_err(|e| e.to_string())?;
        Identity::from(cert, key)
    }

    fn from(cert: Vec<u8>, key: Vec<u8>) -> Result<Identity, String> {
        let fingerprint = ring::digest::digest(&ring::digest::SHA256, &cert).as_ref().iter().map(|b| format!("{b:02x}")).collect();
        let config = ServerConfig::builder_with_provider(crypto())
            .with_protocol_versions(&[&rustls::version::TLS13])
            .map_err(|e| e.to_string())?
            .with_no_client_auth()
            .with_single_cert(vec![CertificateDer::from(cert)], PrivatePkcs8KeyDer::from(key).into())
            .map_err(|e| e.to_string())?;
        Ok(Identity { config: Arc::new(config), fingerprint })
    }
}

/// What the panel shows. `state` is `off`, `waiting` (on, but no private network is up), `on` or `failed`.
#[derive(Debug, Clone, PartialEq, Eq, serde::Serialize)]
pub struct SyncStatus {
    pub enabled: bool,
    pub state: &'static str,
    /// The private networks it listens on (`tailscale0`, `CloudflareWARP`).
    pub networks: Vec<String>,
    /// Why, when it failed.
    pub error: String,
}

impl SyncStatus {
    fn switched(on: bool) -> SyncStatus {
        SyncStatus { enabled: on, state: if on { "waiting" } else { "off" }, networks: Vec::new(), error: String::new() }
    }
}

pub struct SyncPort {
    dir: PathBuf,
    port: u16,
    look: Look,
    enabled: Mutex<bool>,
    wake: Notify,
    status: watch::Sender<SyncStatus>,
    /// Where it listens now, and the certificate's fingerprint: what a pairing link carries.
    live: Mutex<(Vec<SocketAddr>, String)>,
}

impl SyncPort {
    /// `dir` keeps the switch and the certificate.
    pub fn open(dir: PathBuf) -> SyncPort {
        SyncPort::with(dir, PORT, Arc::new(private_addresses))
    }

    /// Tests give the port (0 for any) and the addresses.
    pub fn with(dir: PathBuf, port: u16, look: Look) -> SyncPort {
        let enabled = dir.join("on").exists();
        SyncPort { dir, port, look, enabled: Mutex::new(enabled), wake: Notify::new(), status: watch::Sender::new(SyncStatus::switched(enabled)), live: Mutex::default() }
    }

    pub fn status(&self) -> SyncStatus {
        self.status.borrow().clone()
    }

    pub fn subscribe(&self) -> watch::Receiver<SyncStatus> {
        self.status.subscribe()
    }

    pub fn addresses(&self) -> Vec<SocketAddr> {
        self.live.lock().map(|l| l.0.clone()).unwrap_or_default()
    }

    /// Turns Sync on or off and remembers it for the next start.
    pub fn set_enabled(&self, on: bool) -> std::io::Result<()> {
        let file = self.dir.join("on");
        if on {
            std::fs::create_dir_all(&self.dir)?;
            std::fs::write(&file, "")?;
        } else if let Err(e) = std::fs::remove_file(&file) {
            if e.kind() != std::io::ErrorKind::NotFound {
                return Err(e);
            }
        }
        if let Ok(mut e) = self.enabled.lock() {
            if *e == on {
                return Ok(());
            }
            *e = on;
        }
        self.status.send_replace(SyncStatus::switched(on));
        self.wake.notify_one();
        Ok(())
    }

    /// What a device needs to find this computer and be sure it is this one, with the one-time code: `nisse-pair:1?h=...&p=...&f=...&c=...`. None while nothing listens.
    pub fn link(&self, code: &str) -> Option<String> {
        let live = self.live.lock().ok()?;
        let port = live.0.first()?.port();
        let hosts: Vec<String> = live.0.iter().map(|a| a.ip().to_string()).collect();
        Some(format!("nisse-pair:1?h={}&p={port}&f={}&c={code}", hosts.join(","), live.1))
    }

    /// Keeps the port in step with the switch and the networks, until the daemon ends. A listener that goes takes its connections with it.
    pub async fn run(self: Arc<Self>, answers: Arc<dyn Answers>) {
        let seats = Arc::new(Semaphore::new(MAX_CONNECTIONS));
        let mut open: HashMap<(String, IpAddr), (SocketAddr, tokio::task::JoinHandle<()>)> = HashMap::new();
        let mut identity: Option<Identity> = None;
        loop {
            let enabled = self.enabled.lock().map(|e| *e).unwrap_or(false);
            let wanted = if enabled { (self.look)() } else { Vec::new() };
            open.retain(|key, (_, task)| {
                let stays = wanted.contains(key) && !task.is_finished();
                if !stays {
                    task.abort();
                }
                stays
            });
            let mut error = String::new();
            if !wanted.is_empty() && identity.is_none() {
                match Identity::open(&self.dir) {
                    Ok(i) => identity = Some(i),
                    Err(e) => error = format!("The certificate could not be made ({e})."),
                }
            }
            if let Some(identity) = &identity {
                for key in wanted {
                    if open.contains_key(&key) {
                        continue;
                    }
                    match listen(&key.0, key.1, self.port) {
                        Ok((addr, listener)) => {
                            let acceptor = TlsAcceptor::from(Arc::clone(&identity.config));
                            open.insert(key, (addr, tokio::spawn(accept(listener, acceptor, Arc::clone(&answers), Arc::clone(&seats)))));
                        }
                        Err(e) => error = format!("The port could not be opened ({e})."),
                    }
                }
            }
            let mut networks: Vec<String> = open.keys().map(|k| k.0.clone()).collect();
            networks.sort();
            networks.dedup();
            let mut addresses: Vec<SocketAddr> = open.values().map(|v| v.0).collect();
            addresses.sort();
            if let Ok(mut live) = self.live.lock() {
                *live = (addresses, identity.as_ref().map(|i| i.fingerprint.clone()).unwrap_or_default());
            }
            let state = match (enabled, networks.is_empty(), error.is_empty()) {
                (false, ..) => "off",
                (true, false, _) => "on",
                (true, true, true) => "waiting",
                (true, true, false) => "failed",
            };
            let now = SyncStatus { enabled, state, networks, error };
            self.status.send_if_modified(|s| {
                let changed = *s != now;
                *s = now;
                changed
            });
            if enabled {
                let _ = tokio::time::timeout(LOOK, self.wake.notified()).await;
            } else {
                self.wake.notified().await;
            }
        }
    }
}

/// A listener that hears only what comes in through `interface`: an address alone is not enough, because Linux answers for any of its addresses on every interface.
fn listen(interface: &str, ip: IpAddr, port: u16) -> std::io::Result<(SocketAddr, tokio::net::TcpListener)> {
    let socket = if ip.is_ipv4() { tokio::net::TcpSocket::new_v4()? } else { tokio::net::TcpSocket::new_v6()? };
    socket.set_reuseaddr(true)?;
    socket.bind_device(Some(interface.as_bytes()))?;
    socket.bind(SocketAddr::new(ip, port))?;
    let listener = socket.listen(16)?;
    Ok((listener.local_addr()?, listener))
}

async fn accept(listener: tokio::net::TcpListener, tls: TlsAcceptor, answers: Arc<dyn Answers>, seats: Arc<Semaphore>) {
    // dropped with this task, which ends every connection it took
    let mut connections = tokio::task::JoinSet::new();
    loop {
        while connections.try_join_next().is_some() {}
        let Ok((stream, _)) = listener.accept().await else {
            tokio::time::sleep(Duration::from_millis(200)).await;
            continue;
        };
        let Ok(seat) = Arc::clone(&seats).try_acquire_owned() else { continue };
        let (tls, answers) = (tls.clone(), Arc::clone(&answers));
        connections.spawn(async move {
            let _seat = seat;
            if let Ok(Ok(stream)) = tokio::time::timeout(HANDSHAKE, tls.accept(stream)).await {
                let _ = serve(stream, answers).await;
            }
        });
    }
}

async fn serve<S: AsyncRead + AsyncWrite + Unpin>(mut stream: S, answers: Arc<dyn Answers>) -> std::io::Result<()> {
    let mut refused = 0;
    while refused < MAX_REFUSED {
        let Ok(frame) = tokio::time::timeout(IDLE, read_frame(&mut stream)).await else { break };
        let Some(frame) = frame? else { break };
        let answer = match serde_json::from_slice::<Ask>(&frame) {
            Ok(Ask::Pair { code, public_key_hex }) => answers.pair(&code, &public_key_hex).await.map(|device| json!({ "ok": device })),
            Ok(Ask::Call { request }) => answers.call(request.to_string()).await,
            Err(_) => Err("That is not a request nisse knows.".to_string()),
        };
        let answer = answer.unwrap_or_else(|why| {
            refused += 1;
            json!({ "error": why })
        });
        write_frame(&mut stream, answer.to_string().as_bytes()).await?;
    }
    stream.shutdown().await
}

/// One frame, or None when the other side closed.
pub async fn read_frame<S: AsyncRead + Unpin>(stream: &mut S) -> std::io::Result<Option<Vec<u8>>> {
    let len = match stream.read_u32().await {
        Ok(n) => n,
        Err(e) if e.kind() == std::io::ErrorKind::UnexpectedEof => return Ok(None),
        Err(e) => return Err(e),
    };
    if len > MAX_FRAME {
        return Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "the frame is too long"));
    }
    // read as it comes: the length is only a claim until the bytes are here
    let mut frame = Vec::new();
    stream.take(u64::from(len)).read_to_end(&mut frame).await?;
    Ok((frame.len() == len as usize).then_some(frame))
}

pub async fn write_frame<S: AsyncWrite + Unpin>(stream: &mut S, bytes: &[u8]) -> std::io::Result<()> {
    let mut out = (bytes.len() as u32).to_be_bytes().to_vec();
    out.extend_from_slice(bytes);
    stream.write_all(&out).await?;
    stream.flush().await
}

/// The link as a QR code: one string of 0 and 1 per row, without the quiet zone (the panel draws it).
pub fn qr_rows(text: &str) -> Vec<String> {
    let Ok(code) = qrcode::QrCode::with_error_correction_level(text, qrcode::EcLevel::M) else { return Vec::new() };
    code.to_colors().chunks(code.width()).map(|row| row.iter().map(|c| c.select('1', '0')).collect()).collect()
}
