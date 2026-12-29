// SPDX-License-Identifier: GPL-2.0-or-later
//! Windows packages signed by a root of the test's own, made the way Microsoft's are: with the `openssl` command for the keys, certificates and the signature, and the PKCS#7 put together here
//! (openssl would wrap the content in an octet string, which these signatures do not have). One change per package, so that a test says what it is about.
#![allow(dead_code)] // nisse-winrun uses it too, and neither uses all of it
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::OnceLock;

use sha2::{Digest, Sha256};
use zip::write::SimpleFileOptions;

pub const PUBLISHER: &str = "CN=Test Maker, O=Test Maker, C=US";

#[derive(Default, Clone)]
pub struct Change {
    /// A version other than 1.2.3.4.
    pub version: Option<&'static str>,
    pub name: Option<&'static str>,
    /// One byte of this file differs from what the block list says.
    pub flip: Option<&'static str>,
    /// A file that is in the package and not in the block list.
    pub extra: Option<&'static str>,
    /// A file of the block list that is not in the package.
    pub missing: Option<&'static str>,
    /// The block list was changed after signing.
    pub other_block_list: bool,
    pub other_publisher: bool,
    /// The certificate is for something else than signing programs.
    pub no_code_signing: bool,
    pub no_signature: bool,
}

pub struct Keys {
    pub dir: PathBuf,
    pub root: Vec<u8>,
}

fn openssl(dir: &Path, args: &[&str]) {
    let out = Command::new("openssl").current_dir(dir).args(args).stdin(Stdio::null()).output().expect("the openssl command");
    assert!(out.status.success(), "openssl {args:?}: {}", String::from_utf8_lossy(&out.stderr));
}

/// A root, a certificate that may sign programs, and one that may not. Made once.
pub fn keys() -> &'static Keys {
    static KEYS: OnceLock<Keys> = OnceLock::new();
    KEYS.get_or_init(|| {
        let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("keys-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        fs::write(dir.join("root.cnf"), "[req]\ndistinguished_name=dn\nx509_extensions=ca\n[dn]\n[ca]\nbasicConstraints=critical,CA:TRUE\nkeyUsage=keyCertSign\n").unwrap();
        openssl(&dir, &["req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", "root.key", "-out", "root.pem", "-days", "30", "-subj", "/C=US/CN=Test Root", "-config", "root.cnf"]);
        openssl(&dir, &["x509", "-in", "root.pem", "-outform", "DER", "-out", "root.der"]);
        for (name, usage) in [("leaf", "codeSigning"), ("mail", "emailProtection")] {
            fs::write(dir.join("ext.cnf"), format!("basicConstraints=CA:FALSE\nextendedKeyUsage={usage}\n")).unwrap();
            openssl(&dir, &["req", "-newkey", "rsa:2048", "-nodes", "-keyout", &format!("{name}.key"), "-out", "leaf.csr", "-subj", "/C=US/O=Test Maker/CN=Test Maker"]);
            openssl(&dir, &["x509", "-req", "-in", "leaf.csr", "-CA", "root.pem", "-CAkey", "root.key", "-set_serial", "7", "-days", "30", "-extfile", "ext.cnf", "-outform", "DER", "-out", &format!("{name}.der")]);
        }
        Keys { root: fs::read(dir.join("root.der")).unwrap(), dir }
    })
}

/// One value of DER.
fn der(tag: u8, parts: &[&[u8]]) -> Vec<u8> {
    let body: Vec<u8> = parts.concat();
    let mut out = vec![tag];
    match body.len() {
        n if n < 0x80 => out.push(n as u8),
        n if n < 0x100 => out.extend([0x81, n as u8]),
        n if n < 0x10000 => out.extend([0x82, (n >> 8) as u8, n as u8]),
        n => out.extend([0x83, (n >> 16) as u8, (n >> 8) as u8, n as u8]),
    }
    out.extend(body);
    out
}

/// What is inside a DER value: its bytes without tag and length.
fn body(value: &[u8]) -> &[u8] {
    let skip = if value[1] < 0x80 { 2 } else { 2 + (value[1] & 0x7f) as usize };
    &value[skip..]
}

const SIGNED_DATA: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x02];
const INDIRECT_DATA: &[u8] = &[0x2b, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x01, 0x04];
const SIP_INFO: &[u8] = &[0x2b, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x01, 0x1e];
const SHA256: &[u8] = &[0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01];
const RSA: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x01, 0x01];
const CONTENT_TYPE: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x03];
const MESSAGE_DIGEST: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x04];

fn signature(digests: &[u8], leaf: &str) -> Vec<u8> {
    let keys = keys();
    let algorithm = |oid: &[u8]| der(0x30, &[&der(0x06, &[oid]), &der(0x05, &[])]);
    let content = der(0x30, &[&der(0x30, &[&der(0x06, &[SIP_INFO]), &der(0x30, &[&der(0x02, &[&[1]])])]), &der(0x30, &[&algorithm(SHA256), &der(0x04, &[digests])])]);
    let attribute = |oid: &[u8], value: &[u8]| der(0x30, &[&der(0x06, &[oid]), &der(0x31, &[value])]);
    let hash = Sha256::digest(body(&content));
    let attributes = [attribute(CONTENT_TYPE, &der(0x06, &[INDIRECT_DATA])), attribute(MESSAGE_DIGEST, &der(0x04, &[&hash]))].concat();
    // signed as a set, and written with a tag of its own
    let work = keys.dir.join(format!("sign-{:?}-{leaf}", std::thread::current().id()).replace(['(', ')'], ""));
    fs::write(&work, der(0x31, &[&attributes])).unwrap();
    let signed = Command::new("openssl").arg("dgst").args(["-sha256", "-sign"]).arg(keys.dir.join(format!("{leaf}.key"))).arg(&work).output().unwrap().stdout;
    let certificate = fs::read(keys.dir.join(format!("{leaf}.der"))).unwrap();
    let issuer = der(0x30, &[&der(0x31, &[&der(0x30, &[&der(0x06, &[&[0x55, 0x04, 0x06]]), &der(0x13, &[b"US"])])]), &der(0x31, &[&der(0x30, &[&der(0x06, &[&[0x55, 0x04, 0x03]]), &der(0x0c, &[b"Test Root"])])])]);
    let signer = der(
        0x30,
        &[&der(0x02, &[&[1]]), &der(0x30, &[&issuer, &der(0x02, &[&[7]])]), &algorithm(SHA256), &der(0xa0, &[&attributes]), &algorithm(RSA), &der(0x04, &[&signed])],
    );
    let data = der(
        0x30,
        &[
            &der(0x02, &[&[1]]),
            &der(0x31, &[&algorithm(SHA256)]),
            &der(0x30, &[&der(0x06, &[INDIRECT_DATA]), &der(0xa0, &[&content])]),
            &der(0xa0, &[&certificate]),
            &der(0x31, &[&signer]),
        ],
    );
    [b"PKCX".to_vec(), der(0x30, &[&der(0x06, &[SIGNED_DATA]), &der(0xa0, &[&data])])].concat()
}

fn base64(bytes: &[u8]) -> String {
    const LETTERS: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    bytes
        .chunks(3)
        .map(|c| {
            let n = (u32::from(c[0]) << 16) | (u32::from(*c.get(1).unwrap_or(&0)) << 8) | u32::from(*c.get(2).unwrap_or(&0));
            (0..4).map(|i| if i <= c.len() { LETTERS[(n >> (18 - 6 * i) & 63) as usize] as char } else { '=' }).collect::<String>()
        })
        .collect()
}

/// The files every test package has: names as the program sees them, and what is in them.
pub fn files() -> Vec<(&'static str, Vec<u8>)> {
    vec![
        ("program.exe", b"MZ a program".repeat(20)),
        ("Assets/large.bin", (0..200_000u32).map(|i| (i * 7 % 251) as u8).collect()),
        ("Assets/an empty one", Vec::new()),
        ("Assets/icon.png", b"not really a picture".to_vec()),
    ]
}

/// Writes a package into `dir` and gives its path.
pub fn package(dir: &Path, change: &Change) -> PathBuf {
    fs::create_dir_all(dir).unwrap();
    let version = change.version.unwrap_or("1.2.3.4");
    let publisher = if change.other_publisher { "CN=Somebody Else, C=US" } else { PUBLISHER };
    let manifest = format!(
        "<?xml version=\"1.0\" encoding=\"utf-8\"?>\r\n<Package xmlns=\"http://schemas.microsoft.com/appx/manifest/foundation/windows10\" xmlns:uap=\"u\">\r\n  <Identity Name=\"{}\" Version=\"{version}\"\r\n    Publisher=\"{publisher}\" ProcessorArchitecture=\"x64\" />\r\n  <uap:Protocol Name=\"testlink\" /><uap3:Protocol Name=\"tel\" Parameters=\"x\"/>\r\n</Package>",
        change.name.unwrap_or("Test.App")
    );
    let mut all: Vec<(String, Vec<u8>)> = files().into_iter().map(|(n, d)| (n.to_string(), d)).collect();
    all.push(("AppxManifest.xml".into(), manifest.into_bytes()));
    let mut map = String::from("<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"no\"?>\r\n<BlockMap xmlns=\"http://schemas.microsoft.com/appx/2010/blockmap\" HashMethod=\"http://www.w3.org/2001/04/xmlenc#sha256\">");
    for (name, data) in &all {
        map += &format!("<File Name=\"{}\" Size=\"{}\" LfhSize=\"54\">", name.replace('/', "\\"), data.len());
        for block in data.chunks(65536) {
            map += &format!("<Block Hash=\"{}\" Size=\"9\"/>", base64(&Sha256::digest(block)));
        }
        map += "</File>";
    }
    map += "</BlockMap>";
    let types = b"<?xml version=\"1.0\"?><Types/>".to_vec();
    let hash = |d: &[u8]| Sha256::digest(d).to_vec();
    let digests = [b"APPX".to_vec(), b"AXPC".to_vec(), vec![1; 32], b"AXCD".to_vec(), vec![2; 32], b"AXCT".to_vec(), hash(&types), b"AXBM".to_vec(), hash(map.as_bytes())].concat();
    if change.other_block_list {
        map = map.replace("LfhSize=\"54\"", "LfhSize=\"55\"");
    }

    let path = dir.join("test.msix");
    let mut zip = zip::ZipWriter::new(fs::File::create(&path).unwrap());
    let deflated = SimpleFileOptions::default().compression_method(zip::CompressionMethod::Deflated);
    let stored = SimpleFileOptions::default().compression_method(zip::CompressionMethod::Stored);
    for (name, data) in &all {
        if change.missing == Some(name.as_str()) {
            continue;
        }
        let mut data = data.clone();
        if change.flip == Some(name.as_str()) {
            let last = data.len() - 1;
            data[last] ^= 1;
        }
        zip.start_file(name.replace(' ', "%20"), if name.ends_with(".png") { stored } else { deflated }).unwrap();
        zip.write_all(&data).unwrap();
    }
    if let Some(extra) = change.extra {
        zip.start_file(extra, deflated).unwrap();
        zip.write_all(b"not in the list").unwrap();
    }
    for (name, data) in [("AppxBlockMap.xml", map.into_bytes()), ("[Content_Types].xml", types)] {
        zip.start_file(name, deflated).unwrap();
        zip.write_all(&data).unwrap();
    }
    if !change.no_signature {
        zip.start_file("AppxSignature.p7x", deflated).unwrap();
        zip.write_all(&signature(&digests, if change.no_code_signing { "mail" } else { "leaf" })).unwrap();
    }
    zip.finish().unwrap();
    path
}
