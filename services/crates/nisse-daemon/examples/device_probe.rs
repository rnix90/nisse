// SPDX-License-Identifier: GPL-2.0-or-later
//! A loopback test client for device pairing (ledger N-221): pairs with a code and makes signed calls to the daemon on the
//! session bus, the way a phone would over some other transport. A development tool, not shipped.
//!
//!   device_probe pair SEED CODE                       prints the device id
//!   device_probe call SEED DEVICE_ID METHOD ARGS_JSON prints the result (or the refusal, exit 1)
//!
//! Over the network, the way a phone really does (N-940d; LINK is the text under the QR code):
//!   device_probe net-pair SEED LINK                             prints the device id
//!   device_probe net-call SEED LINK DEVICE_ID METHOD ARGS_JSON  prints the answer (exit 1 when refused)
//!
//! SEED is a number 0 to 255: the private key is that byte repeated 32 times, so a test can use the same key twice.

#![allow(deprecated)] // rustls's ring provider, see syncport.rs
use std::io::Read;
use std::sync::Arc;

use ed25519_dalek::{Signer, SigningKey};
use nisse_daemon::syncport::{read_frame, write_frame};
use nisse_proto::SignedRequest;
use tokio_rustls::rustls::client::danger::{HandshakeSignatureValid, ServerCertVerified, ServerCertVerifier};
use tokio_rustls::rustls::pki_types::{CertificateDer, ServerName, UnixTime};
use tokio_rustls::rustls::{self, ClientConfig, DigitallySignedStruct, SignatureScheme};

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

fn random_hex(n: usize) -> String {
    let mut bytes = vec![0u8; n];
    if let Ok(mut f) = std::fs::File::open("/dev/urandom") {
        let _ = f.read_exact(&mut bytes);
    }
    hex(&bytes)
}

fn key(seed: &str) -> SigningKey {
    let byte: u8 = seed.parse().expect("SEED is a number 0 to 255");
    SigningKey::from_bytes(&[byte; 32])
}

fn request(seed: &str, device_id: &str, method: &str, args_json: &str) -> SignedRequest {
    let ts_ms = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_millis() as i64;
    let mut req = SignedRequest {
        device_id: device_id.into(),
        ts_ms,
        nonce: random_hex(16),
        method: method.into(),
        args_json: args_json.into(),
        signature_hex: String::new(),
    };
    req.signature_hex = hex(&key(seed).sign(&req.message()).to_bytes());
    req
}

/// Accepts the certificate the link names and no other.
#[derive(Debug)]
struct Pin(String);

impl ServerCertVerifier for Pin {
    fn verify_server_cert(&self, cert: &CertificateDer<'_>, _: &[CertificateDer<'_>], _: &ServerName<'_>, _: &[u8], _: UnixTime) -> Result<ServerCertVerified, rustls::Error> {
        if hex(ring::digest::digest(&ring::digest::SHA256, cert).as_ref()) == self.0 {
            Ok(ServerCertVerified::assertion())
        } else {
            Err(rustls::Error::General("another computer".into()))
        }
    }
    fn verify_tls12_signature(&self, _: &[u8], _: &CertificateDer<'_>, _: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        Err(rustls::Error::General("TLS 1.3 only".into()))
    }
    fn verify_tls13_signature(&self, message: &[u8], cert: &CertificateDer<'_>, dss: &DigitallySignedStruct) -> Result<HandshakeSignatureValid, rustls::Error> {
        rustls::crypto::verify_tls13_signature(message, cert, dss, &rustls::crypto::ring::default_provider().signature_verification_algorithms)
    }
    fn supported_verify_schemes(&self) -> Vec<SignatureScheme> {
        rustls::crypto::ring::default_provider().signature_verification_algorithms.supported_schemes()
    }
}

fn part<'a>(link: &'a str, name: &str) -> &'a str {
    link.split_once('?').and_then(|(_, q)| q.split('&').find_map(|p| p.strip_prefix(name)?.strip_prefix('='))).expect("that is not a pairing link")
}

/// One question over the port, trying each address of the link.
async fn over_the_network(link: &str, ask: serde_json::Value) -> serde_json::Value {
    let config = ClientConfig::builder_with_provider(Arc::new(rustls::crypto::ring::default_provider()))
        .with_protocol_versions(&[&rustls::version::TLS13])
        .unwrap()
        .dangerous()
        .with_custom_certificate_verifier(Arc::new(Pin(part(link, "f").to_string())))
        .with_no_client_auth();
    let port: u16 = part(link, "p").parse().expect("the port");
    for host in part(link, "h").split(',') {
        let connect = tokio::net::TcpStream::connect((host, port));
        let Ok(Ok(stream)) = tokio::time::timeout(std::time::Duration::from_secs(5), connect).await else {
            eprintln!("no answer from {host}");
            continue;
        };
        let mut stream = tokio_rustls::TlsConnector::from(Arc::new(config)).connect(ServerName::try_from("nisse.internal").unwrap(), stream).await.expect("TLS");
        write_frame(&mut stream, ask.to_string().as_bytes()).await.expect("send");
        return serde_json::from_slice(&read_frame(&mut stream).await.expect("answer").expect("closed")).expect("JSON");
    }
    eprintln!("the computer cannot be reached");
    std::process::exit(3);
}

fn finish(answer: serde_json::Value, show: impl Fn(&serde_json::Value) -> String) {
    if let Some(why) = answer["error"].as_str() {
        eprintln!("refused: {why}");
        std::process::exit(1);
    }
    println!("{}", show(&answer["ok"]));
}

#[tokio::main]
async fn main() {
    let args: Vec<String> = std::env::args().collect();
    match args.get(1).map(String::as_str) {
        Some("net-pair") if args.len() == 4 => {
            let public = hex(key(&args[2]).verifying_key().as_bytes());
            let ask = serde_json::json!({ "op": "pair", "code": part(&args[3], "c"), "public_key_hex": public });
            return finish(over_the_network(&args[3], ask).await, |device| device["id"].as_str().unwrap_or_default().to_string());
        }
        Some("net-call") if args.len() == 7 => {
            let ask = serde_json::json!({ "op": "call", "request": request(&args[2], &args[4], &args[5], &args[6]) });
            return finish(over_the_network(&args[3], ask).await, |v| v.to_string());
        }
        _ => {}
    }
    let connection = zbus::Connection::session().await.expect("session bus");
    let proxy = zbus::Proxy::new(
        &connection,
        "org.nisse.Daemon1",
        "/org/nisse/Daemon1",
        "org.nisse.Daemon1",
    )
    .await
    .expect("the daemon is not on the bus");
    match args.get(1).map(String::as_str) {
        Some("pair") if args.len() == 4 => {
            let public = hex(key(&args[2]).verifying_key().as_bytes());
            match proxy
                .call::<_, _, String>("CompletePairing", &(args[3].as_str(), public))
                .await
            {
                Ok(device) => {
                    let v: serde_json::Value = serde_json::from_str(&device).unwrap();
                    println!("{}", v["id"].as_str().unwrap());
                }
                Err(e) => {
                    eprintln!("refused: {e}");
                    std::process::exit(1);
                }
            }
        }
        Some("call") if args.len() == 6 => {
            let req = request(&args[2], &args[3], &args[4], &args[5]);
            match proxy
                .call::<_, _, String>("DeviceCall", &(serde_json::to_string(&req).unwrap(),))
                .await
            {
                Ok(result) => println!("{result}"),
                Err(e) => {
                    eprintln!("refused: {e}");
                    std::process::exit(1);
                }
            }
        }
        _ => {
            eprintln!("usage: device_probe pair SEED CODE | device_probe call SEED DEVICE_ID METHOD ARGS_JSON");
            std::process::exit(2);
        }
    }
}
