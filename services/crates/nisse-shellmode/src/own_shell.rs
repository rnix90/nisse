// SPDX-License-Identifier: GPL-2.0-or-later
//! The person's own version of the AI Native desktop (N-940g, level 3 of "Change This"): the containment that puts the columns on the screen, as the AI changed it on request.
//! Plasma takes a package from the person's data folder before the system's, so their version is a copy there and going back is taking that copy away. Three things bring the
//! shipped desktop back: a change that does not load, `restore` (the recovery key runs it, and needs neither the daemon nor the panel), and an update of nisse that changed the
//! shipped one, because a version made for the old one may not work with the new.
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

const PACKAGE: &str = "org.nisse.columns";
const MAIN: &str = "contents/ui/main.qml";
/// In the person's version: the fingerprint of the shipped one it was made from.
const MADE_FROM: &str = ".made-from";
/// In the copy Plasma reads: it is ours, and may be taken away.
const OURS: &str = ".nisse-own-shell";

#[derive(Debug, Clone)]
pub struct OwnShell {
    /// nisse's own version.
    pub shipped: PathBuf,
    /// The person's version, the folder "Change This" works on (`shell` in the sections folder).
    pub section: PathBuf,
    /// Where Plasma looks first.
    pub installed: PathBuf,
    pub systemctl: String,
    pub journalctl: String,
}

fn copy_dir(from: &Path, to: &Path) -> io::Result<()> {
    fs::create_dir_all(to)?;
    for entry in fs::read_dir(from)? {
        let entry = entry?;
        let kind = entry.file_type()?;
        let target = to.join(entry.file_name());
        if kind.is_dir() {
            copy_dir(&entry.path(), &target)?;
        } else if kind.is_file() {
            fs::copy(entry.path(), target)?;
        }
    }
    Ok(())
}

fn remove_dir(p: &Path) -> io::Result<()> {
    match fs::remove_dir_all(p) {
        Err(e) if e.kind() != io::ErrorKind::NotFound => Err(e),
        _ => Ok(()),
    }
}

/// Every file under a folder with its path in it, sorted.
fn files(root: &Path, at: &Path, out: &mut Vec<PathBuf>) {
    let Ok(entries) = fs::read_dir(at) else { return };
    for entry in entries.flatten() {
        let path = entry.path();
        if path.is_dir() {
            files(root, &path, out);
        } else if let Ok(inside) = path.strip_prefix(root) {
            out.push(inside.to_path_buf());
        }
    }
    out.sort();
}

impl OwnShell {
    /// For this person: `data_home` is `~/.local/share`.
    pub fn new(data_home: &Path) -> OwnShell {
        OwnShell {
            shipped: Path::new("/usr/share/plasma/plasmoids").join(PACKAGE),
            section: data_home.join("nisse/shell/sections/shell"),
            installed: data_home.join("plasma/plasmoids").join(PACKAGE),
            systemctl: "systemctl".into(),
            journalctl: "journalctl".into(),
        }
    }

    pub fn from_env() -> OwnShell {
        let set = |name: &str| std::env::var_os(name).filter(|v| !v.is_empty()).map(PathBuf::from);
        OwnShell::new(&set("XDG_DATA_HOME").or_else(|| set("HOME").map(|h| h.join(".local/share"))).unwrap_or_else(|| PathBuf::from(".local/share")))
    }

    /// What the shipped version is, as a short text that changes with any of its files.
    pub fn shipped_fingerprint(&self) -> String {
        let mut all = Vec::new();
        files(&self.shipped, &self.shipped, &mut all);
        let mut h: u64 = 0xcbf2_9ce4_8422_2325;
        for name in all {
            for b in name.to_string_lossy().bytes().chain([0xff]).chain(fs::read(self.shipped.join(&name)).unwrap_or_default()).chain([0xff]) {
                h ^= u64::from(b);
                h = h.wrapping_mul(0x0000_0100_0000_01b3);
            }
        }
        format!("{h:016x}")
    }

    /// Puts the shipped version in a staged folder that has none yet, so the AI has something to change.
    pub fn seed(&self, staged: &Path) -> io::Result<()> {
        if !staged.join(MAIN).is_file() {
            copy_dir(&self.shipped, staged)?;
        }
        fs::write(staged.join(MADE_FROM), self.shipped_fingerprint())
    }

    /// Whether the person has a version of their own that fits the shipped one.
    pub fn usable(&self) -> bool {
        self.section.join(MAIN).is_file() && fs::read_to_string(self.section.join(MADE_FROM)).is_ok_and(|f| f.trim() == self.shipped_fingerprint())
    }

    /// Whether Plasma reads the person's version.
    pub fn installed(&self) -> bool {
        self.installed.join(OURS).is_file()
    }

    /// Makes what Plasma reads agree with the person's version: their copy in place, or none. A folder there that is not ours is left alone. True when something changed.
    pub fn sync(&self) -> io::Result<bool> {
        if self.installed.exists() && !self.installed() {
            return Err(io::Error::new(io::ErrorKind::AlreadyExists, format!("{} is somebody else's", self.installed.display())));
        }
        if !self.usable() {
            let was = self.installed();
            remove_dir(&self.installed)?;
            return Ok(was);
        }
        // made beside and renamed, so Plasma never finds half of it
        let beside = self.installed.with_extension("nisse-new");
        remove_dir(&beside)?;
        copy_dir(&self.section, &beside)?;
        // what the package is stays nisse's word: a changed id or type would leave the desktop empty
        fs::copy(self.shipped.join("metadata.json"), beside.join("metadata.json"))?;
        fs::write(beside.join(OURS), "")?;
        remove_dir(&self.installed)?;
        fs::rename(&beside, &self.installed)?;
        Ok(true)
    }

    /// At the start of a session: an own version that no longer fits (nisse was updated) is not used any more. True when that happened.
    pub fn set_aside_if_outdated(&self) -> bool {
        self.installed() && !self.usable() && self.sync().unwrap_or(false)
    }

    /// Back to the shipped desktop. The person's version stays in its folder's one step of undo.
    pub fn restore(&self) -> io::Result<bool> {
        if let (Some(sections), true) = (self.section.parent(), self.section.is_dir()) {
            let saved = sections.join(".saved").join("shell");
            fs::create_dir_all(sections.join(".saved"))?;
            remove_dir(&saved)?;
            fs::rename(&self.section, &saved)?;
        }
        self.sync()
    }

    /// Starts Plasma's shell again through its own unit, so it is nobody's child.
    pub fn restart_plasma(&self) -> bool {
        // the unit may start three times a minute, and a change that is shown and taken back is two: more must not leave a person without a desktop
        let _ = Command::new(&self.systemctl).args(["--user", "reset-failed", "plasma-plasmashell.service"]).stdout(Stdio::null()).stderr(Stdio::null()).status();
        Command::new(&self.systemctl)
            .args(["--user", "restart", "plasma-plasmashell.service"])
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .status()
            .is_ok_and(|s| s.success())
    }

    /// Restarts Plasma and watches for `patience` whether it takes the person's version. Err says what went wrong: an error QML reports about one of its files, or a shell that
    /// does not stay up.
    pub fn restart_and_watch(&self, patience: Duration) -> Result<(), String> {
        let since = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
        if !self.restart_plasma() {
            return Err("the desktop did not start again".into());
        }
        let place = self.installed.to_string_lossy().into_owned();
        let end = Instant::now() + patience;
        loop {
            let said = Command::new(&self.journalctl)
                .args(["--user", "--unit", "plasma-plasmashell.service", "--since", &format!("@{since}"), "--output", "cat", "--no-pager"])
                .output()
                .map(|o| String::from_utf8_lossy(&o.stdout).into_owned())
                .unwrap_or_default();
            if let Some(line) = first_error(&said, &place) {
                return Err(line);
            }
            let up = Command::new(&self.systemctl).args(["--user", "--quiet", "is-active", "plasma-plasmashell.service"]).status().is_ok_and(|s| s.success());
            if !up {
                return Err("the desktop did not stay up".into());
            }
            if Instant::now() >= end {
                return Ok(());
            }
            std::thread::sleep(Duration::from_secs(1));
        }
    }
}

/// The first line in which QML refuses to load a file of the person's version. Warnings about a binding are not that: the shipped desktop has some too.
pub fn first_error(log: &str, place: &str) -> Option<String> {
    const FATAL: [&str; 9] = [
        "is not a type",
        "is not installed",
        "Syntax error",
        "Expected token",
        "Unexpected token",
        "Cannot assign to non-existent property",
        "unavailable",
        "Invalid property assignment",
        "error when loading",
    ];
    log.lines()
        .find(|l| l.contains(place) && FATAL.iter().any(|f| l.to_lowercase().contains(&f.to_lowercase())))
        .map(|l| l.replace(&format!("file://{place}/"), "").replace(&format!("{place}/"), "").trim().chars().take(200).collect())
}
