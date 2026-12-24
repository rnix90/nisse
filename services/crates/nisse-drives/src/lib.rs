// SPDX-License-Identifier: GPL-2.0-or-later
//! Drive letters as a view (N-924 decision 2, N-925b): C: is the system disk, then one letter per disk in the order they were first seen, remembered
//! across restarts. The real mount points and the btrfs layout never change; the letters live in a This PC folder of links and in Dolphin's Places.

use std::collections::BTreeMap;
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::Command;

use serde::{Deserialize, Serialize};

pub mod places;
pub mod this_pc;

/// A mounted file system the person may want to open as a drive.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Fs {
    /// The file system's UUID: what a letter is remembered by.
    pub uuid: String,
    pub label: Option<String>,
    pub mount: PathBuf,
    pub removable: bool,
}

/// Mounts the person would call a drive: the root, and what is mounted for them to use. Boot partitions, swap, `/var`, `/home` of the system itself and the like are not drives.
fn is_drive_mount(mount: &Path) -> bool {
    mount == Path::new("/") || ["/run/media/", "/media/", "/mnt/"].iter().any(|p| mount.to_string_lossy().starts_with(p))
}

fn text(v: &serde_json::Value, key: &str) -> Option<String> {
    v.get(key).and_then(|x| x.as_str()).filter(|s| !s.is_empty()).map(String::from)
}

fn flag(v: &serde_json::Value, key: &str) -> bool {
    match v.get(key) {
        Some(serde_json::Value::Bool(b)) => *b,
        Some(serde_json::Value::String(s)) => s == "1" || s == "true",
        Some(serde_json::Value::Number(n)) => n.as_i64() == Some(1),
        _ => false,
    }
}

fn collect(node: &serde_json::Value, out: &mut Vec<Fs>) {
    let fstype = text(node, "fstype");
    let uuid = text(node, "uuid");
    if let (Some(fstype), Some(uuid)) = (fstype, uuid) {
        if fstype != "swap" && fstype != "crypto_LUKS" {
            let mut mounts: Vec<String> = match node.get("mountpoints") {
                Some(serde_json::Value::Array(a)) => a.iter().filter_map(|m| m.as_str().map(String::from)).collect(),
                _ => Vec::new(),
            };
            if mounts.is_empty() {
                mounts.extend(text(node, "mountpoint"));
            }
            // the first mount that is a drive's own place; "/" wins when a file system is mounted in several (btrfs: "/" and "/home")
            let chosen = mounts.iter().find(|m| m.as_str() == "/").or_else(|| mounts.iter().find(|m| is_drive_mount(Path::new(m))));
            if let Some(mount) = chosen {
                let mount = PathBuf::from(mount);
                if is_drive_mount(&mount) && !out.iter().any(|f| f.uuid == uuid) {
                    out.push(Fs { uuid, label: text(node, "label"), mount, removable: flag(node, "rm") });
                }
            }
        }
    }
    if let Some(children) = node.get("children").and_then(|c| c.as_array()) {
        for child in children {
            collect(child, out);
        }
    }
}

/// The drives in `lsblk --json` output: each mounted file system once, in the order lsblk lists them. An unreadable listing is an error, never an empty list.
pub fn parse_lsblk(json: &str) -> Result<Vec<Fs>, String> {
    let value: serde_json::Value = serde_json::from_str(json).map_err(|e| format!("lsblk did not print JSON: {e}"))?;
    let devices = value.get("blockdevices").and_then(|d| d.as_array()).ok_or("lsblk printed no list of devices")?;
    let mut out = Vec::new();
    for device in devices {
        collect(device, &mut out);
    }
    Ok(out)
}

/// The drives of this computer, from the real `lsblk`.
pub fn read_drives() -> Result<Vec<Fs>, String> {
    let out = Command::new("lsblk")
        .args(["--json", "--output", "NAME,TYPE,FSTYPE,UUID,LABEL,MOUNTPOINTS,RM,SIZE"])
        .output()
        .map_err(|e| format!("lsblk could not start: {e}"))?;
    if !out.status.success() {
        return Err(format!("lsblk failed: {}", String::from_utf8_lossy(&out.stderr).trim()));
    }
    parse_lsblk(&String::from_utf8_lossy(&out.stdout))
}

/// A share mapped with nisse-mounts, as a drive of this computer.
#[derive(Debug, Clone)]
pub struct NetworkDrive {
    pub fs: Fs,
    /// The letter it was mapped to.
    pub letter: Option<char>,
}

/// The mapped network drives under this root (`/` for real). Each is mounted on first use, so the entry is always there whether the server is or not.
/// The title the person sees is the way Windows says it: `Photos (\\server\Photos)`.
pub fn network_drives(root: &Path) -> Vec<NetworkDrive> {
    nisse_mounts::Mounts::at(root)
        .list()
        .into_iter()
        .map(|m| {
            let last = m.share.rsplit('/').next().unwrap_or(&m.share).to_string();
            let label = match m.kind {
                nisse_mounts::Kind::Smb => format!("{last} (\\\\{}\\{})", m.server, m.share.replace('/', "\\")),
                nisse_mounts::Kind::Nfs => format!("{last} ({}:{})", m.server, m.share),
            };
            NetworkDrive { fs: Fs { uuid: format!("net-{}", m.name), label: Some(label), mount: m.mount_point(), removable: false }, letter: m.letter }
        })
        .collect()
}

/// A and B stay unused, as on Windows.
const FIRST: u8 = b'C';
const LAST: u8 = b'Z';

#[derive(Serialize, Deserialize, Default)]
struct LettersFile {
    version: u32,
    letters: BTreeMap<String, String>,
}

/// The letters remembered for each disk (by file system UUID). A letter stays reserved for a disk that is not plugged in now.
pub struct Letters {
    path: PathBuf,
    map: BTreeMap<String, char>,
}

impl Letters {
    /// A missing or damaged file is an empty one.
    pub fn open(path: &Path) -> Letters {
        let file: LettersFile = fs::read_to_string(path).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
        let map = file
            .letters
            .into_iter()
            .filter_map(|(k, v)| {
                let c = v.chars().next()?;
                (v.len() == 1 && (FIRST..=LAST).contains(&(c as u8)) && c.is_ascii_uppercase()).then_some((k, c))
            })
            .collect();
        Letters { path: path.to_path_buf(), map }
    }

    fn taken(&self) -> Vec<char> {
        self.map.values().copied().collect()
    }

    fn free(&self) -> Option<char> {
        let taken = self.taken();
        (FIRST..=LAST).map(|b| b as char).find(|c| !taken.contains(c))
    }

    /// The letter of this disk: the one remembered, else the next free one (None after Z). The system disk is always C: whatever the file says.
    pub fn letter(&mut self, uuid: &str, system: bool) -> Option<char> {
        if system {
            self.map.retain(|k, c| *c != 'C' || k == uuid);
            self.map.insert(uuid.to_string(), 'C');
            return Some('C');
        }
        if let Some(c) = self.map.get(uuid).copied() {
            if c != 'C' {
                return Some(c);
            }
            self.map.remove(uuid); // C: is the system's
        }
        let c = self.free()?;
        self.map.insert(uuid.to_string(), c);
        Some(c)
    }

    /// The letter of a network drive: the one it was mapped to when that is free or already its own, else what `letter` would give. A letter a local disk holds is
    /// never taken from it.
    pub fn letter_wanted(&mut self, uuid: &str, wanted: char) -> Option<char> {
        let wanted = wanted.to_ascii_uppercase();
        if self.map.get(uuid) == Some(&wanted) {
            return Some(wanted);
        }
        if wanted != 'C' && (FIRST..=LAST).contains(&(wanted as u8)) && !self.map.iter().any(|(k, c)| *c == wanted && k != uuid) {
            self.map.insert(uuid.to_string(), wanted);
            return Some(wanted);
        }
        self.letter(uuid, false)
    }

    pub fn save(&self) -> std::io::Result<()> {
        let file = LettersFile { version: 1, letters: self.map.iter().map(|(k, v)| (k.clone(), v.to_string())).collect() };
        let body = serde_json::to_string_pretty(&file).map_err(std::io::Error::other)? + "\n";
        write_atomic(&self.path, body.as_bytes())
    }
}

/// A whole file at once: a temporary file beside it, then a rename.
pub(crate) fn write_atomic(path: &Path, bytes: &[u8]) -> std::io::Result<()> {
    if let Some(dir) = path.parent() {
        fs::create_dir_all(dir)?;
    }
    let tmp = path.with_extension(format!("tmp{}", std::process::id()));
    let result = (|| {
        let mut f = fs::File::create(&tmp)?;
        f.write_all(bytes)?;
        f.sync_all()?;
        fs::rename(&tmp, path)
    })();
    if result.is_err() {
        let _ = fs::remove_file(&tmp);
    }
    result
}

/// One drive as the person sees it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Entry {
    pub letter: char,
    pub uuid: String,
    pub title: String,
    pub target: PathBuf,
    pub removable: bool,
    /// A share on another computer.
    pub network: bool,
}

/// The drives of one moment, with their letters, C: first.
#[derive(Debug, Default)]
pub struct Plan {
    pub entries: Vec<Entry>,
}

impl Plan {
    pub fn build(drives: &[Fs], letters: &mut Letters) -> Plan {
        Plan::build_with(drives, letters, &BTreeMap::new())
    }

    /// With the letters some drives (the mapped network ones, by uuid) ask for.
    pub fn build_with(drives: &[Fs], letters: &mut Letters, wanted: &BTreeMap<String, char>) -> Plan {
        let mut entries = Vec::new();
        // the system disk first, so that nothing else can take C:
        let ordered = drives.iter().filter(|d| d.mount == Path::new("/")).chain(drives.iter().filter(|d| d.mount != Path::new("/")));
        for d in ordered {
            let system = d.mount == Path::new("/");
            let asked = wanted.get(&d.uuid).and_then(|w| letters.letter_wanted(&d.uuid, *w));
            let Some(letter) = asked.or_else(|| letters.letter(&d.uuid, system)) else {
                continue; // after Z: left out
            };
            let name = if system {
                "Local Disk".to_string()
            } else if let Some(label) = d.label.clone() {
                label
            } else if d.removable {
                "Removable Disk".to_string()
            } else {
                "Local Disk".to_string()
            };
            entries.push(Entry { letter, uuid: d.uuid.clone(), title: format!("{name} ({letter}:)"), target: d.mount.clone(), removable: d.removable, network: d.uuid.starts_with("net-") });
        }
        entries.sort_by_key(|e| e.letter);
        Plan { entries }
    }

    pub fn letter_of(&self, uuid: &str) -> Option<char> {
        self.entries.iter().find(|e| e.uuid == uuid).map(|e| e.letter)
    }
}
