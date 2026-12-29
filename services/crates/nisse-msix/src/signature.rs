// SPDX-License-Identifier: GPL-2.0-or-later
//! `AppxSignature.p7x`: a PKCS#7 signature over the checksums of a package's lists. Everything it takes for granted is refused when it is otherwise: one signer, RSA, SHA-256.
use std::collections::HashMap;

use ring::signature::{UnparsedPublicKey, RSA_PKCS1_2048_8192_SHA256};
use sha2::{Digest, Sha256};
use x509_parser::prelude::{FromDer, X509Certificate};

const SIGNED_DATA: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x07, 0x02];
/// "SpcIndirectDataContent": the content of a signature over a program or a package
const INDIRECT_DATA: &[u8] = &[0x2b, 0x06, 0x01, 0x04, 0x01, 0x82, 0x37, 0x02, 0x01, 0x04];
const SHA256: &[u8] = &[0x60, 0x86, 0x48, 0x01, 0x65, 0x03, 0x04, 0x02, 0x01];
const CONTENT_TYPE: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x03];
const MESSAGE_DIGEST: &[u8] = &[0x2a, 0x86, 0x48, 0x86, 0xf7, 0x0d, 0x01, 0x09, 0x04];

const SEQUENCE: u8 = 0x30;
const SET: u8 = 0x31;
const OID: u8 = 0x06;
const OCTETS: u8 = 0x04;
const TAG0: u8 = 0xa0;

pub struct Signature {
    /// `AXBM` and the like, and the SHA-256 that was signed for it
    pub digests: HashMap<Vec<u8>, [u8; 32]>,
    /// The certificate's subject as a manifest writes it
    pub publisher: String,
}

/// Reads DER values one after the other.
struct Der<'a>(&'a [u8]);

/// One value: its tag, what is in it, and all its bytes.
struct Value<'a> {
    tag: u8,
    body: &'a [u8],
    whole: &'a [u8],
}

impl<'a> Der<'a> {
    fn next(&mut self) -> Option<Value<'a>> {
        let (&tag, rest) = self.0.split_first()?;
        let (&first, rest) = rest.split_first()?;
        let (len, rest) = if first < 0x80 {
            (usize::from(first), rest)
        } else {
            let n = usize::from(first & 0x7f);
            if n == 0 || n > 4 || rest.len() < n {
                return None;
            }
            (rest[..n].iter().fold(0usize, |a, b| (a << 8) | usize::from(*b)), &rest[n..])
        };
        if rest.len() < len {
            return None;
        }
        let whole = &self.0[..self.0.len() - rest.len() + len];
        self.0 = &rest[len..];
        Some(Value { tag, body: &rest[..len], whole })
    }

    fn take(&mut self, tag: u8) -> Option<Value<'a>> {
        self.next().filter(|v| v.tag == tag)
    }
}

/// The certificate's subject the way a manifest writes it: the last part first, and "S" for a state.
fn publisher(c: &X509Certificate) -> Option<String> {
    let mut parts = Vec::new();
    for rdn in c.subject().iter() {
        for a in rdn.iter() {
            let key = match a.attr_type().to_id_string().as_str() {
                "2.5.4.3" => "CN".to_string(),
                "2.5.4.6" => "C".to_string(),
                "2.5.4.7" => "L".to_string(),
                "2.5.4.8" => "S".to_string(),
                "2.5.4.10" => "O".to_string(),
                "2.5.4.11" => "OU".to_string(),
                "2.5.4.5" => "SERIALNUMBER".to_string(),
                other => format!("OID.{other}"),
            };
            let value = a.as_str().ok()?;
            let quoted = value.contains([',', '+', '"', '\\', '<', '>', ';', '=']);
            parts.push(format!("{key}={}", if quoted { format!("\"{}\"", value.replace('"', "\"\"")) } else { value.to_string() }));
        }
    }
    parts.reverse();
    Some(parts.join(", "))
}

/// Whether the certificates inside lead from `leaf` to the root. One that has run out since is no fault: the package was signed before.
fn leads_to(leaf: &X509Certificate, all: &[X509Certificate], root: &X509Certificate) -> bool {
    let mut at = leaf;
    for _ in 0..6 {
        if at.issuer() == root.subject() && at.verify_signature(Some(root.public_key())).is_ok() {
            return true;
        }
        let next = all.iter().find(|c| c.subject() == at.issuer() && c.subject() != c.issuer() && c.is_ca() && at.verify_signature(Some(c.public_key())).is_ok());
        match next {
            Some(c) => at = c,
            None => return false,
        }
    }
    false
}

/// What the signature vouches for, or why it is not believed.
pub fn verify(p7x: &[u8], root: &[u8]) -> Result<Signature, String> {
    let unreadable = || "its signature cannot be read".to_string();
    let (_, root) = X509Certificate::from_der(root).map_err(|_| unreadable())?;
    let p7 = p7x.strip_prefix(b"PKCX").ok_or_else(unreadable)?;

    // ContentInfo { signedData, [0] SignedData }
    let mut info = Der(Der(p7).take(SEQUENCE).ok_or_else(unreadable)?.body);
    if info.take(OID).ok_or_else(unreadable)?.body != SIGNED_DATA {
        return Err(unreadable());
    }
    let wrapped = info.take(TAG0).ok_or_else(unreadable)?;
    let mut data = Der(Der(wrapped.body).take(SEQUENCE).ok_or_else(unreadable)?.body);
    data.take(0x02).ok_or_else(unreadable)?;
    data.take(SET).ok_or_else(unreadable)?;

    // what was signed
    let mut content = Der(data.take(SEQUENCE).ok_or_else(unreadable)?.body);
    if content.take(OID).ok_or_else(unreadable)?.body != INDIRECT_DATA {
        return Err("its signature is not one of a package".into());
    }
    let signed = Der(content.take(TAG0).ok_or_else(unreadable)?.body).take(SEQUENCE).ok_or_else(unreadable)?;

    let mut raw = Der(data.take(TAG0).ok_or_else(unreadable)?.body);
    let mut certificates = Vec::new();
    while let Some(v) = raw.next() {
        if v.tag == SEQUENCE {
            certificates.push(X509Certificate::from_der(v.whole).map_err(|_| unreadable())?.1);
        }
    }

    // the one signer, behind an optional [1] of revoked certificates
    let signers = std::iter::from_fn(|| data.next()).find(|v| v.tag == SET).ok_or_else(unreadable)?;
    let mut signers = Der(signers.body);
    let mut signer = Der(signers.take(SEQUENCE).ok_or_else(unreadable)?.body);
    if signers.next().is_some() {
        return Err("it was signed more than once".into());
    }
    signer.take(0x02).ok_or_else(unreadable)?;
    let mut id = Der(signer.take(SEQUENCE).ok_or_else(unreadable)?.body);
    let issuer = id.take(SEQUENCE).ok_or_else(unreadable)?;
    let serial = id.take(0x02).ok_or_else(unreadable)?;
    let algorithm = signer.take(SEQUENCE).ok_or_else(unreadable)?;
    if Der(algorithm.body).take(OID).ok_or_else(unreadable)?.body != SHA256 {
        return Err("its signature is of a kind nisse does not know".into());
    }
    let attributes = signer.take(TAG0).ok_or_else(unreadable)?;
    signer.take(SEQUENCE).ok_or_else(unreadable)?;
    let value = signer.take(OCTETS).ok_or_else(unreadable)?;

    let leaf = certificates.iter().find(|c| c.issuer().as_raw() == issuer.whole && c.raw_serial() == serial.body).ok_or("the certificate it was signed with is missing")?;

    // the attributes name the content by its checksum, and are what the signature is over
    let (mut kind, mut digest) = (None, None);
    let mut list = Der(attributes.body);
    while let Some(a) = list.next() {
        let mut a = Der(a.body);
        let (Some(name), Some(values)) = (a.take(OID), a.take(SET)) else { return Err(unreadable()) };
        if name.body == CONTENT_TYPE {
            kind = Der(values.body).take(OID).map(|v| v.body);
        } else if name.body == MESSAGE_DIGEST {
            digest = Der(values.body).take(OCTETS).map(|v| v.body);
        }
    }
    if kind != Some(INDIRECT_DATA) || digest != Some(Sha256::digest(signed.body).as_slice()) {
        return Err("its signature is for something else".into());
    }
    // they were signed as a set, and are written with a tag of their own
    let mut over = attributes.whole.to_vec();
    over[0] = SET;
    let key = UnparsedPublicKey::new(&RSA_PKCS1_2048_8192_SHA256, leaf.public_key().subject_public_key.data.as_ref());
    key.verify(&over, value.body).map_err(|_| "its signature does not match".to_string())?;

    let may_sign = leaf.extended_key_usage().ok().flatten().is_some_and(|u| u.value.code_signing);
    if !may_sign {
        return Err("its certificate is not one for programs".into());
    }
    if !leads_to(leaf, &certificates, &root) {
        return Err("its certificate does not lead to a maker nisse knows".into());
    }

    // SpcIndirectDataContent { data, DigestInfo { algorithm, "APPX" and pairs of a name and a checksum } }
    let mut parts = Der(signed.body);
    parts.take(SEQUENCE).ok_or_else(unreadable)?;
    let mut info = Der(parts.take(SEQUENCE).ok_or_else(unreadable)?.body);
    info.take(SEQUENCE).ok_or_else(unreadable)?;
    let pairs = info.take(OCTETS).ok_or_else(unreadable)?.body.strip_prefix(b"APPX").ok_or_else(unreadable)?;
    if pairs.len() % 36 != 0 {
        return Err(unreadable());
    }
    let digests = pairs.chunks(36).filter_map(|p| Some((p[..4].to_vec(), p[4..].try_into().ok()?))).collect();
    Ok(Signature { digests, publisher: publisher(leaf).ok_or_else(unreadable)? })
}
