// SPDX-License-Identifier: GPL-2.0-or-later
//! A Windows package (`.msix`) that proves where it comes from (N-927m): its signature leads to a root that comes with nisse, and every file is what was signed. Nothing of a package that
//! does not pass is left on the disk. What is checked, and in which order, is what Microsoft's own reader does (github.com/microsoft/msix-packaging, MIT license).
mod blockmap;
mod signature;

use std::collections::HashSet;
use std::fmt;
use std::fs::{self, File};
use std::io::{self, BufReader, Read, Write};
use std::path::{Path, PathBuf};

use sha2::{Digest, Sha256};
use zip::ZipArchive;

/// "Microsoft Root Certificate Authority 2011", from Microsoft's address.
pub const MICROSOFT_ROOT: &[u8] = include_bytes!("microsoft-root-2011.der");

const BLOCK_LIST: &str = "AppxBlockMap.xml";
const MANIFEST: &str = "AppxManifest.xml";
const SIGNATURE: &str = "AppxSignature.p7x";
const CONTENT_TYPES: &str = "[Content_Types].xml";
const CATALOG: &str = "AppxMetadata/CodeIntegrity.cat";
/// The lists of a package are read whole; Teams' block list has 2.4 MB.
const MAX_LIST: u64 = 64 * 1024 * 1024;

#[derive(Debug)]
pub enum MsixError {
    NotAPackage,
    /// Who made it cannot be proven.
    Signature(String),
    /// Something in it is not what was signed.
    Changed(String),
    Io(io::Error),
}

impl fmt::Display for MsixError {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        match self {
            MsixError::NotAPackage => write!(f, "The file is not a Windows package."),
            MsixError::Signature(why) => write!(f, "The package cannot prove who made it: {why}."),
            MsixError::Changed(what) => write!(f, "The package was changed or damaged on its way: {what}."),
            MsixError::Io(e) => write!(f, "The package could not be read or written: {}.", e.to_string().trim_end_matches('.')),
        }
    }
}

impl std::error::Error for MsixError {}

impl From<io::Error> for MsixError {
    fn from(e: io::Error) -> MsixError {
        MsixError::Io(e)
    }
}

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Identity {
    pub name: String,
    pub version: [u16; 4],
    pub publisher: String,
    pub arch: String,
}

impl Identity {
    /// The name of its folder under `WindowsApps`: the package's full name.
    pub fn folder(&self) -> String {
        format!("{}_{}_{}__{}", self.name, self.version_text(), self.arch, publisher_id(&self.publisher))
    }

    pub fn version_text(&self) -> String {
        self.version.map(|n| n.to_string()).join(".")
    }
}

/// The short name Windows gives a publisher: 65 bits, the last of them zero, of the SHA-256 of its line, in letters that are not mistaken for one another.
pub fn publisher_id(publisher: &str) -> String {
    const LETTERS: &[u8] = b"0123456789abcdefghjkmnpqrstvwxyz";
    let wide: Vec<u8> = publisher.encode_utf16().flat_map(u16::to_le_bytes).collect();
    let mut bits = 0u128;
    for b in &Sha256::digest(&wide)[..8] {
        bits = (bits << 8) | u128::from(*b);
    }
    bits <<= 1;
    (0..13).rev().map(|i| LETTERS[(bits >> (5 * i)) as usize & 31] as char).collect()
}

pub struct Package {
    zip: ZipArchive<BufReader<File>>,
    identity: Identity,
    protocols: Vec<String>,
    files: blockmap::Files,
}

/// The file name inside a package as programs see it: a zip entry has some of its letters as `%20`.
fn plain_name(entry: &str) -> Option<String> {
    let bytes = entry.as_bytes();
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'%' {
            let hex = std::str::from_utf8(bytes.get(i + 1..i + 3)?).ok()?;
            out.push(u8::from_str_radix(hex, 16).ok()?);
            i += 3;
        } else {
            out.push(bytes[i]);
            i += 1;
        }
    }
    String::from_utf8(out).ok()
}

/// Whether a name stays inside the folder it is unpacked into, on Linux and as Wine sees it.
fn stays_inside(name: &str) -> bool {
    !name.is_empty() && !name.contains(['\\', ':', '\0']) && name.split('/').all(|part| !part.is_empty() && part != "." && part != "..")
}

fn zip_error(e: zip::result::ZipError) -> MsixError {
    match e {
        zip::result::ZipError::Io(e) if e.kind() != io::ErrorKind::InvalidData && e.kind() != io::ErrorKind::UnexpectedEof => MsixError::Io(e),
        e => MsixError::Changed(format!("it cannot be unpacked ({e})")),
    }
}

/// One of the lists, whole; None when the package has none.
fn list(zip: &mut ZipArchive<BufReader<File>>, name: &str) -> Result<Option<Vec<u8>>, MsixError> {
    let Ok(file) = zip.by_name(name) else { return Ok(None) };
    if file.size() > MAX_LIST {
        return Err(MsixError::Changed(format!("{name} is far too large")));
    }
    let mut out = Vec::new();
    file.take(MAX_LIST).read_to_end(&mut out).map_err(|_| MsixError::Changed(format!("{name} cannot be read")))?;
    Ok(Some(out))
}

/// Who a package says it is and which links it opens, unchecked.
fn read_manifest(bytes: &[u8]) -> Option<(Identity, Vec<String>)> {
    let text = std::str::from_utf8(bytes).ok()?;
    let tag = blockmap::tags(text, "Identity").next()?;
    let mut version = [0u16; 4];
    let given = blockmap::attribute(tag, "Version")?;
    let mut parts = given.split('.');
    for v in &mut version {
        *v = parts.next()?.parse().ok()?;
    }
    let word = |t: String| (!t.is_empty() && t.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'.' || b == b'-')).then_some(t);
    let identity = Identity {
        name: word(blockmap::attribute(tag, "Name")?)?,
        version,
        publisher: blockmap::attribute(tag, "Publisher")?,
        arch: word(blockmap::attribute(tag, "ProcessorArchitecture").unwrap_or_else(|| "neutral".into()))?,
    };
    let mut protocols: Vec<String> = Vec::new();
    for tag in blockmap::tags(text, "Protocol") {
        if let Some(name) = blockmap::attribute(tag, "Name").filter(|n| !protocols.contains(n)) {
            protocols.push(name);
        }
    }
    Some((identity, protocols))
}

/// Who a package says it is, unchecked: to find out whether nisse knows it. `Package::open` proves it.
pub fn peek(path: &Path) -> Option<Identity> {
    let mut zip = ZipArchive::new(BufReader::new(File::open(path).ok()?)).ok()?;
    read_manifest(&list(&mut zip, MANIFEST).ok()??).map(|(identity, _)| identity)
}

impl Package {
    /// Opens a package of Microsoft's: everything is checked but the files themselves, which `unpack` compares while it writes them.
    pub fn open(path: &Path) -> Result<Package, MsixError> {
        Package::open_with_root(path, MICROSOFT_ROOT)
    }

    pub fn open_with_root(path: &Path, root: &[u8]) -> Result<Package, MsixError> {
        let mut zip = ZipArchive::new(BufReader::new(File::open(path)?)).map_err(|_| MsixError::NotAPackage)?;
        let signed = list(&mut zip, SIGNATURE)?.ok_or_else(|| MsixError::Signature("it has no signature".into()))?;
        let signature = signature::verify(&signed, root).map_err(MsixError::Signature)?;

        // the signature speaks of the lists, and the lists of the files
        let map = list(&mut zip, BLOCK_LIST)?.ok_or(MsixError::NotAPackage)?;
        for (tag, name) in [(b"AXBM", BLOCK_LIST), (b"AXCT", CONTENT_TYPES), (b"AXCI", CATALOG)] {
            let there = list(&mut zip, name)?;
            match (signature.digests.get(tag.as_slice()), there) {
                (Some(want), Some(data)) if want.as_slice() == Sha256::digest(&data).as_slice() => {}
                (None, None) if name == CATALOG => {}
                _ => return Err(MsixError::Signature(format!("{name} is not the one that was signed"))),
            }
        }
        let files = blockmap::read(&map).ok_or_else(|| MsixError::Changed("its list of files cannot be read".into()))?;

        let manifest = list(&mut zip, MANIFEST)?.ok_or(MsixError::NotAPackage)?;
        if !files.get(MANIFEST).is_some_and(|f| f.matches(&manifest)) {
            return Err(MsixError::Changed(format!("{MANIFEST} is not what was signed")));
        }
        let (identity, protocols) = read_manifest(&manifest).ok_or(MsixError::NotAPackage)?;
        if identity.publisher != signature.publisher {
            return Err(MsixError::Signature(format!("it names \"{}\" and was signed by \"{}\"", identity.publisher, signature.publisher)));
        }
        Ok(Package { zip, identity, protocols, files })
    }

    pub fn identity(&self) -> &Identity {
        &self.identity
    }

    /// The kinds of links it opens (`msteams`), as its manifest names them.
    pub fn protocols(&self) -> &[String] {
        &self.protocols
    }

    /// Unpacks it into a folder of its own under `into` and gives that back. One that is there already is replaced.
    pub fn unpack(&mut self, into: &Path) -> Result<PathBuf, MsixError> {
        let name = self.identity.folder();
        let (partial, done) = (into.join(format!("{name}.partial")), into.join(&name));
        let _ = fs::remove_dir_all(&partial);
        fs::create_dir_all(&partial)?;
        let written = self.write_all(&partial);
        if let Err(e) = written {
            let _ = fs::remove_dir_all(&partial);
            return Err(e);
        }
        if done.exists() {
            fs::remove_dir_all(&done)?;
        }
        fs::rename(&partial, &done)?;
        Ok(done)
    }

    fn write_all(&mut self, dir: &Path) -> Result<(), MsixError> {
        let mut seen = HashSet::new();
        for i in 0..self.zip.len() {
            let mut entry = self.zip.by_index(i).map_err(zip_error)?;
            let name = plain_name(entry.name()).ok_or_else(|| MsixError::Changed("it has a file with an impossible name".into()))?;
            if [BLOCK_LIST, SIGNATURE, CONTENT_TYPES, CATALOG].contains(&name.as_str()) {
                continue;
            }
            if !stays_inside(&name) {
                return Err(MsixError::Changed(format!("the name \"{name}\" leads out of its folder")));
            }
            let Some(expected) = self.files.get(&name) else { return Err(MsixError::Changed(format!("{name} is not in its list of files"))) };
            // Windows does not tell capitals apart, so neither may two entries
            if !seen.insert(name.to_lowercase()) {
                return Err(MsixError::Changed(format!("{name} is in it twice")));
            }
            let to = dir.join(&name);
            fs::create_dir_all(to.parent().unwrap_or(dir))?;
            let mut out = File::create(&to)?;
            let mut size = 0u64;
            let mut block = vec![0u8; blockmap::BLOCK];
            for hash in &expected.blocks {
                let mut have = 0;
                while have < block.len() {
                    match entry.read(&mut block[have..]) {
                        Ok(0) => break,
                        Ok(n) => have += n,
                        Err(e) if e.kind() == io::ErrorKind::Interrupted => {}
                        Err(_) => return Err(MsixError::Changed(format!("{name} cannot be unpacked"))),
                    }
                }
                if Sha256::digest(&block[..have]).as_slice() != hash.as_slice() {
                    return Err(MsixError::Changed(format!("{name} is not what was signed")));
                }
                out.write_all(&block[..have])?;
                size += have as u64;
            }
            // anything behind the last block would be more than was signed
            if size != expected.size || entry.read(&mut block).unwrap_or(1) != 0 {
                return Err(MsixError::Changed(format!("{name} is not what was signed")));
            }
        }
        match self.files.names().find(|n| !seen.contains(&n.to_lowercase())) {
            Some(missing) => Err(MsixError::Changed(format!("{missing} is missing"))),
            None => Ok(()),
        }
    }
}
