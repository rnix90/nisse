// SPDX-License-Identifier: GPL-2.0-or-later
//! The block list of a package: every file with the SHA-256 of each 64 KB of it. Its two kinds of tags have only attributes, so they are read without an XML library.
use std::collections::HashMap;

use sha2::{Digest, Sha256};

pub const BLOCK: usize = 64 * 1024;
const SHA256: &str = "http://www.w3.org/2001/04/xmlenc#sha256";

pub struct Expected {
    pub size: u64,
    pub blocks: Vec<[u8; 32]>,
}

impl Expected {
    pub fn matches(&self, data: &[u8]) -> bool {
        data.len() as u64 == self.size && data.chunks(BLOCK).count() == self.blocks.len() && data.chunks(BLOCK).zip(&self.blocks).all(|(d, h)| Sha256::digest(d).as_slice() == h.as_slice())
    }
}

#[derive(Default)]
pub struct Files(HashMap<String, Expected>);

impl Files {
    pub fn get(&self, name: &str) -> Option<&Expected> {
        self.0.get(name)
    }

    pub fn names(&self) -> impl Iterator<Item = &String> {
        self.0.keys()
    }
}

/// The start tags called `name`, whatever their prefix, each from behind its name to its end.
pub fn tags<'a>(text: &'a str, name: &'a str) -> impl Iterator<Item = &'a str> + 'a {
    text.split('<').skip(1).filter_map(move |t| {
        let end = t.find(|c: char| c.is_ascii_whitespace() || c == '>' || c == '/')?;
        let called = t[..end].rsplit(':').next()?;
        (called == name).then(|| &t[end..t.find('>').unwrap_or(t.len())])
    })
}

/// An attribute of a tag, with what XML writes for a few letters turned back.
pub fn attribute(tag: &str, name: &str) -> Option<String> {
    let mut rest = tag;
    loop {
        let (key, behind) = rest.split_once('=')?;
        let behind = behind.trim_start();
        let quote = behind.chars().next().filter(|c| *c == '"' || *c == '\'')?;
        let (value, after) = behind[1..].split_once(quote)?;
        if key.trim() == name {
            return Some(value.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", "\"").replace("&apos;", "'").replace("&amp;", "&"));
        }
        rest = after;
    }
}

fn hash(text: &str) -> Option<[u8; 32]> {
    let mut bits = 0u32;
    let (mut have, mut out) = (0, Vec::with_capacity(33));
    for c in text.trim_end_matches('=').bytes() {
        let v = match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            _ => return None,
        };
        bits = (bits << 6) | u32::from(v);
        have += 6;
        if have >= 8 {
            have -= 8;
            out.push((bits >> have) as u8);
            bits &= (1 << have) - 1;
        }
    }
    out.try_into().ok()
}

/// None for a list that cannot be read, names a file twice, or has another kind of checksum.
pub fn read(bytes: &[u8]) -> Option<Files> {
    let text = std::str::from_utf8(bytes).ok()?;
    if attribute(tags(text, "BlockMap").next()?, "HashMethod")? != SHA256 {
        return None;
    }
    let mut files = HashMap::new();
    let mut current: Option<(String, Expected)> = None;
    let mut keep = |file: Option<(String, Expected)>| match file {
        Some((name, e)) => (e.size.div_ceil(BLOCK as u64) == e.blocks.len() as u64 && files.insert(name, e).is_none()).then_some(()),
        None => Some(()),
    };
    for t in text.split('<').skip(1) {
        let end = t.find(|c: char| c.is_ascii_whitespace() || c == '>' || c == '/').unwrap_or(t.len());
        let tag = &t[end..t.find('>').unwrap_or(t.len())];
        match &t[..end] {
            "File" => {
                keep(current.take())?;
                let name = attribute(tag, "Name")?.replace('\\', "/");
                current = Some((name, Expected { size: attribute(tag, "Size")?.parse().ok()?, blocks: Vec::new() }));
            }
            "Block" => current.as_mut()?.1.blocks.push(hash(&attribute(tag, "Hash")?)?),
            _ => {}
        }
    }
    keep(current.take())?;
    Some(Files(files))
}
