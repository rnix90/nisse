// SPDX-License-Identifier: GPL-2.0-or-later
//! Network drives (N-901q part 2, N-929): SMB shares and NFS exports that a person maps to a drive letter (Windows-like) or a folder (Unix-like).
//!
//! A mount is a small file, `/etc/nisse/mounts.d/NAME.toml` (no secret in it), plus, for a share that needs a login, `NAME.cred` (mode 0600, read by root when
//! the mount happens), and from them a pair of systemd units: `mnt-nisse-NAME.mount` and `mnt-nisse-NAME.automount`. Only the automount is enabled, so the share
//! is mounted on first use and a server that is away never holds the boot up (spike 2026-12-23: with the server down the first access fails in under a second,
//! the automount stays active and the share is there again when the server is). The files look like the person's own (uid and gid of the person who added the
//! share) and the server decides what is allowed (`noperm`), the way Windows treats a mapped drive.
//!
//! Everything is relative to a root (`/` for real), so the tests run against a scratch directory and call no systemctl.
use std::collections::BTreeSet;
use std::fmt;
use std::fs;
use std::io::Write;
use std::os::unix::fs::OpenOptionsExt;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

const MOUNT_POINTS: &str = "/mnt/nisse";

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum Kind {
    Smb,
    Nfs,
}

/// What a person asked for.
#[derive(Debug, Clone)]
pub struct NewMount {
    pub kind: Kind,
    /// A host name or IPv4 address.
    pub server: String,
    /// The SMB share (`Photos`, or `Photos/2026`), or the NFS export (`/srv/media`).
    pub share: String,
    /// The folder name under /mnt/nisse; made from the share when absent.
    pub name: Option<String>,
    /// D to Z; the first free letter from Z down when absent.
    pub letter: Option<char>,
    pub read_only: bool,
    /// SMB only: without one the share is mounted as a guest.
    pub username: Option<String>,
    /// Goes to the credentials file and nowhere else.
    pub password: Option<String>,
    pub uid: u32,
    pub gid: u32,
}

/// What is kept in the mount file (no secret).
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Mount {
    #[serde(skip)]
    pub name: String,
    pub kind: Kind,
    pub server: String,
    pub share: String,
    pub uid: u32,
    pub gid: u32,
    #[serde(default, skip_serializing_if = "Option::is_none", with = "letter_text")]
    pub letter: Option<char>,
    #[serde(default)]
    pub read_only: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub username: Option<String>,
}

/// One drive as it travels in an answers file (nisse-transfer, N-929): the mount file's content, its name and its password. The whole file is encrypted by
/// nisse-transfer; the owner (uid, gid) is not carried, an import gives the drive to the person who is importing.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Exported {
    pub mount: Mount,
    pub password: Option<String>,
}

#[derive(Serialize, Deserialize)]
struct ExportedWire {
    name: String,
    kind: Kind,
    server: String,
    share: String,
    #[serde(default, skip_serializing_if = "Option::is_none", with = "letter_text")]
    letter: Option<char>,
    #[serde(default)]
    read_only: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    username: Option<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    password: Option<String>,
}

impl Serialize for Exported {
    fn serialize<S: serde::Serializer>(&self, s: S) -> Result<S::Ok, S::Error> {
        let m = &self.mount;
        ExportedWire {
            name: m.name.clone(),
            kind: m.kind,
            server: m.server.clone(),
            share: m.share.clone(),
            letter: m.letter,
            read_only: m.read_only,
            username: m.username.clone(),
            password: self.password.clone(),
        }
        .serialize(s)
    }
}

impl<'de> Deserialize<'de> for Exported {
    fn deserialize<D: serde::Deserializer<'de>>(d: D) -> Result<Self, D::Error> {
        let w = ExportedWire::deserialize(d)?;
        Ok(Exported {
            mount: Mount { name: w.name, kind: w.kind, server: w.server, share: w.share, uid: 0, gid: 0, letter: w.letter, read_only: w.read_only, username: w.username },
            password: w.password,
        })
    }
}

/// What an import did, by drive name; a failure comes with the reason in words.
#[derive(Debug, Default, Clone, PartialEq, Eq)]
pub struct ImportReport {
    pub imported: Vec<String>,
    pub skipped: Vec<String>,
    pub failed: Vec<(String, String)>,
}

mod letter_text {
    use serde::{Deserialize, Deserializer, Serializer};
    pub fn serialize<S: Serializer>(v: &Option<char>, s: S) -> Result<S::Ok, S::Error> {
        match v {
            Some(c) => s.serialize_str(&c.to_string()),
            None => s.serialize_none(),
        }
    }
    pub fn deserialize<'de, D: Deserializer<'de>>(d: D) -> Result<Option<char>, D::Error> {
        let text: Option<String> = Option::deserialize(d)?;
        Ok(text.and_then(|t| t.chars().next()).map(|c| c.to_ascii_uppercase()))
    }
}

impl Mount {
    pub fn mount_point(&self) -> PathBuf {
        PathBuf::from(MOUNT_POINTS).join(&self.name)
    }

    pub fn mount_unit(&self) -> String {
        format!("mnt-nisse-{}.mount", self.name)
    }

    pub fn automount_unit(&self) -> String {
        format!("mnt-nisse-{}.automount", self.name)
    }

    fn credentials_path(&self) -> String {
        format!("/etc/nisse/mounts.d/{}.cred", self.name)
    }

    /// The text of the `.mount` unit.
    pub fn render_mount(&self) -> String {
        let (what, kind, options) = match self.kind {
            Kind::Smb => {
                let login = if self.username.is_some() { format!("credentials={}", self.credentials_path()) } else { "guest".to_string() };
                (
                    format!("//{}/{}", self.server, self.share),
                    "cifs",
                    format!("{login},uid={},gid={},file_mode=0755,dir_mode=0755,noperm,{},nofail,_netdev", self.uid, self.gid, if self.read_only { "ro" } else { "rw" }),
                )
            }
            Kind::Nfs => (format!("{}:{}", self.server, self.share), "nfs", format!("{},nofail,_netdev,soft,timeo=50,retrans=2", if self.read_only { "ro" } else { "rw" })),
        };
        format!(
            "# SPDX-License-Identifier: GPL-2.0-or-later\n# Made by nisse-mounts from /etc/nisse/mounts.d/{n}.toml: change the drive there or in the Map Network Drive window, not here.\n\
[Unit]\nDescription=Network drive {n}\nWants=network-online.target\nAfter=network-online.target\n\n\
[Mount]\nWhat={what}\nWhere={where_}\nType={kind}\nOptions={options}\nTimeoutSec=15\n",
            n = self.name,
            where_ = self.mount_point().display()
        )
    }

    /// The text of the `.automount` unit: the only one that is enabled.
    pub fn render_automount(&self) -> String {
        format!(
            "# SPDX-License-Identifier: GPL-2.0-or-later\n# Made by nisse-mounts: the drive is mounted the first time something uses it, so a server that is away never holds the boot up.\n\
[Unit]\nDescription=Network drive {n} (on first use)\n\n[Automount]\nWhere={where_}\n\n[Install]\nWantedBy=multi-user.target\n",
            n = self.name,
            where_ = self.mount_point().display()
        )
    }
}

#[derive(Debug)]
pub struct MountError(pub String);

impl fmt::Display for MountError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.write_str(&self.0)
    }
}

impl std::error::Error for MountError {}

fn err<T>(text: impl Into<String>) -> Result<T, MountError> {
    Err(MountError(text.into()))
}

fn valid_name(name: &str) -> bool {
    let b = name.as_bytes();
    !b.is_empty() && b.len() <= 32 && b.iter().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || *c == b'-') && b[0] != b'-' && b[b.len() - 1] != b'-'
}

fn valid_host(server: &str) -> bool {
    !server.is_empty()
        && server.len() <= 253
        && !server.starts_with(['-', '.'])
        && server.bytes().all(|c| c.is_ascii_alphanumeric() || c == b'.' || c == b'-')
}

fn valid_segment(seg: &str) -> bool {
    !seg.is_empty()
        && seg != ".."
        && seg != "."
        && !seg.starts_with(' ')
        && !seg.ends_with(' ')
        && seg.bytes().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'.' | b'_' | b'-' | b'$' | b' '))
}

fn valid_share(kind: Kind, share: &str) -> bool {
    match kind {
        Kind::Smb => !share.starts_with('/') && share.split('/').all(valid_segment),
        Kind::Nfs => share.starts_with('/') && share.len() > 1 && share[1..].split('/').all(valid_segment),
    }
}

fn valid_login(text: &str, max: usize) -> bool {
    !text.is_empty() && text.chars().count() <= max && !text.chars().any(|c| c.is_control())
}

fn valid_letter(c: char) -> bool {
    ('D'..='Z').contains(&c)
}

fn validate(m: &Mount) -> Result<(), MountError> {
    if !valid_name(&m.name) {
        return err(format!("{:?} is not a name a drive can have (lowercase letters, digits and dashes).", m.name));
    }
    if !valid_host(&m.server) {
        return err(format!("{:?} is not a server name or address.", m.server));
    }
    if !valid_share(m.kind, &m.share) {
        return err(match m.kind {
            Kind::Smb => format!("{:?} is not a share name.", m.share),
            Kind::Nfs => format!("{:?} is not an export path (it starts with a slash).", m.share),
        });
    }
    if let Some(c) = m.letter {
        if !valid_letter(c) {
            return err(format!("{c}: cannot be used for a network drive (D: to Z: can; C: is the system disk)."));
        }
    }
    if let Some(u) = &m.username {
        if m.kind == Kind::Nfs || !valid_login(u, 128) {
            return err("That user name cannot be used.");
        }
    }
    Ok(())
}

/// The mount files under one root.
pub struct Mounts {
    conf: PathBuf,
    units: PathBuf,
}

impl Mounts {
    pub fn at(root: &Path) -> Mounts {
        Mounts { conf: root.join("etc/nisse/mounts.d"), units: root.join("etc/systemd/system") }
    }

    fn toml_path(&self, name: &str) -> PathBuf {
        self.conf.join(format!("{name}.toml"))
    }

    fn cred_path(&self, name: &str) -> PathBuf {
        self.conf.join(format!("{name}.cred"))
    }

    fn write(path: &Path, text: &str, mode: u32) -> Result<(), MountError> {
        if let Some(dir) = path.parent() {
            fs::create_dir_all(dir).map_err(|e| MountError(format!("cannot make {}: {e}", dir.display())))?;
        }
        let tmp = path.with_extension("tmp");
        let _ = fs::remove_file(&tmp);
        let mut f = fs::OpenOptions::new().write(true).create_new(true).mode(mode).open(&tmp).map_err(|e| MountError(format!("cannot write {}: {e}", path.display())))?;
        f.write_all(text.as_bytes()).map_err(|e| MountError(format!("cannot write {}: {e}", path.display())))?;
        drop(f);
        fs::rename(&tmp, path).map_err(|e| MountError(format!("cannot write {}: {e}", path.display())))
    }

    /// Every valid mount, by letter and then name. A file that does not parse or does not pass the checks is left out (a hand edit is not trusted).
    pub fn list(&self) -> Vec<Mount> {
        let mut out = Vec::new();
        let Ok(dir) = fs::read_dir(&self.conf) else { return out };
        for entry in dir.flatten() {
            let path = entry.path();
            if path.extension().and_then(|e| e.to_str()) != Some("toml") {
                continue;
            }
            let Some(name) = path.file_stem().and_then(|s| s.to_str()).map(String::from) else { continue };
            let Ok(text) = fs::read_to_string(&path) else { continue };
            let Ok(mut m) = toml::from_str::<Mount>(&text) else { continue };
            m.name = name;
            if validate(&m).is_ok() {
                out.push(m);
            }
        }
        out.sort_by(|a, b| (a.letter.unwrap_or('~'), &a.name).cmp(&(b.letter.unwrap_or('~'), &b.name)));
        out
    }

    fn name_for(&self, wanted: Option<&str>, share: &str, taken: &BTreeSet<String>) -> Result<String, MountError> {
        if let Some(n) = wanted {
            if !valid_name(n) {
                return err(format!("{n:?} is not a name a drive can have (lowercase letters, digits and dashes)."));
            }
            if taken.contains(n) {
                return err(format!("There is already a drive called {n}."));
            }
            return Ok(n.to_string());
        }
        let last = share.rsplit('/').next().unwrap_or("");
        let mut base: String = last.to_ascii_lowercase().chars().map(|c| if c.is_ascii_alphanumeric() { c } else { '-' }).collect();
        base = base.trim_matches('-').to_string();
        base.truncate(28);
        let base = base.trim_matches('-').to_string();
        let base = if base.is_empty() { "drive".to_string() } else { base };
        let mut n = base.clone();
        let mut i = 2;
        while taken.contains(&n) {
            n = format!("{base}-{i}");
            i += 1;
        }
        Ok(n)
    }

    /// Adds a mount: the mount file, the credentials file when there is a login, and the two units. Nothing is left behind when it is refused.
    pub fn add(&self, new: NewMount) -> Result<Mount, MountError> {
        let existing = self.list();
        let taken: BTreeSet<String> = existing.iter().map(|m| m.name.clone()).collect();
        let name = self.name_for(new.name.as_deref(), &new.share, &taken)?;
        let used: BTreeSet<char> = existing.iter().filter_map(|m| m.letter).collect();
        let letter = match new.letter.map(|c| c.to_ascii_uppercase()) {
            Some(c) => {
                if !valid_letter(c) {
                    return err(format!("{c}: cannot be used for a network drive (D: to Z: can; C: is the system disk)."));
                }
                if used.contains(&c) {
                    return err(format!("{c}: is already a network drive."));
                }
                Some(c)
            }
            None => ('D'..='Z').rev().find(|c| !used.contains(c)),
        };
        if new.username.is_some() != new.password.is_some() {
            return err("A login needs both a user name and a password.");
        }
        if let Some(p) = &new.password {
            if p.is_empty() || p.len() > 256 || p.contains(['\n', '\r', '\0']) {
                return err("That password cannot be used.");
            }
        }
        let m = Mount { name, kind: new.kind, server: new.server, share: new.share, uid: new.uid, gid: new.gid, letter, read_only: new.read_only, username: new.username };
        validate(&m)?;
        if let (Some(user), Some(password)) = (&m.username, &new.password) {
            Self::write(&self.cred_path(&m.name), &format!("username={user}\npassword={password}\n"), 0o600)?;
        }
        let text = toml::to_string(&m).map_err(|e| MountError(e.to_string()))?;
        Self::write(&self.toml_path(&m.name), &text, 0o644)?;
        self.write_units(&m)?;
        Ok(m)
    }

    /// Every drive with its login, for an answers file. Needs root to read the credentials files; a login whose file is gone goes out without a password.
    pub fn export(&self) -> Result<Vec<Exported>, MountError> {
        Ok(self
            .list()
            .into_iter()
            .map(|m| {
                let password = m.username.as_ref().and_then(|_| fs::read_to_string(self.cred_path(&m.name)).ok()).and_then(|t| t.lines().find_map(|l| l.strip_prefix("password=").map(String::from)));
                Exported { mount: m, password }
            })
            .collect())
    }

    /// Makes the exported drives here for the person with this uid and gid. A drive already here (same kind, server and share) is skipped; one that cannot be
    /// made is named with the reason and the rest still go in. A letter or name that is taken here is not an error: the drive gets the next free letter and a new name.
    pub fn import(&self, items: Vec<Exported>, uid: u32, gid: u32) -> ImportReport {
        let mut report = ImportReport::default();
        for e in items {
            let m = e.mount;
            let here = self.list();
            if here.iter().any(|x| x.kind == m.kind && x.server == m.server && x.share == m.share) {
                report.skipped.push(m.name);
                continue;
            }
            let letter = m.letter.filter(|c| !here.iter().any(|x| x.letter == Some(*c)));
            let name = Some(m.name.clone()).filter(|n| !here.iter().any(|x| &x.name == n));
            let has_login = m.username.is_some() && e.password.is_some();
            let new = NewMount {
                kind: m.kind,
                server: m.server,
                share: m.share,
                name,
                letter,
                read_only: m.read_only,
                username: m.username.filter(|_| has_login),
                password: e.password.filter(|_| has_login),
                uid,
                gid,
            };
            match self.add(new) {
                Ok(done) => report.imported.push(done.name),
                Err(err) => report.failed.push((m.name, err.to_string())),
            }
        }
        report
    }

    fn write_units(&self, m: &Mount) -> Result<(), MountError> {
        Self::write(&self.units.join(m.mount_unit()), &m.render_mount(), 0o644)?;
        Self::write(&self.units.join(m.automount_unit()), &m.render_automount(), 0o644)
    }

    /// Makes the units again from the mount files (after an import, or an update of nisse-mounts that changes them).
    pub fn apply(&self) -> Result<Vec<Mount>, MountError> {
        let all = self.list();
        for m in &all {
            self.write_units(m)?;
        }
        Ok(all)
    }

    pub fn remove(&self, name: &str) -> Result<Mount, MountError> {
        if !valid_name(name) {
            return err(format!("{name:?} is not a drive of this computer."));
        }
        let Some(m) = self.list().into_iter().find(|m| m.name == name) else {
            return err(format!("There is no network drive called {name}."));
        };
        for path in [self.units.join(m.automount_unit()), self.units.join(m.mount_unit()), self.cred_path(name), self.toml_path(name)] {
            match fs::remove_file(&path) {
                Ok(()) => {}
                Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
                Err(e) => return err(format!("cannot remove {}: {e}", path.display())),
            }
        }
        Ok(m)
    }
}
