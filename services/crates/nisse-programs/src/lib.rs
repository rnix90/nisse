// SPDX-License-Identifier: GPL-2.0-or-later
//! Installed Programs (N-924, N-925c): the programs a person can start, where each came from, and what removing it means.
//!
//! The rule that keeps the desktop safe: only what the person installed AFTER nisse was put on the computer can be removed. What came with nisse is recorded at the first
//! install (`/var/lib/nisse/system-packages`, written by the package's `%posttrans`); with no record nothing is offered for removal. A program that something from nisse needs stays
//! too. A program of the extras menu is removed by unticking it (the choices engine owns that list and would put it back otherwise); a flatpak is removed with flatpak.

use std::collections::HashSet;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

use serde_json::json;

/// Where a program came from.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Source {
    Rpm { package: String },
    Flatpak { app_id: String, system: bool },
    Unknown,
}

/// A program a person can start.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Program {
    /// The desktop file's name, e.g. `org.kde.kate.desktop`.
    pub id: String,
    pub name: String,
    pub comment: String,
    pub icon: String,
    pub source: Source,
}

/// Why a program cannot be removed from here.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Keep {
    PartOfNisse,
    NeededByNisse,
    /// There is no record of what came with nisse, so what is the person's cannot be told.
    NoRecord,
    /// Nothing is known to own it: it was not installed through a package or flatpak.
    NotOurs,
}

impl Keep {
    pub fn sentence(&self) -> &'static str {
        match self {
            Keep::PartOfNisse => "This came with nisse, so it stays.",
            Keep::NeededByNisse => "Something that came with nisse needs this, so it stays.",
            Keep::NoRecord => "nisse cannot tell whether you installed this, so it stays.",
            Keep::NotOurs => "This was not installed as a package, so it cannot be removed here.",
        }
    }
}

/// A program of the extras menu, with the packages it installs.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Extra {
    pub id: String,
    pub packages: Vec<String>,
}

/// What removing a program does.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Removal {
    Dnf { package: String },
    /// Untick the item: the choices engine is given the extras that stay.
    Extra { item: String, remaining: Vec<String> },
    Flatpak { app_id: String, system: bool },
}

impl Removal {
    /// The command, program first.
    pub fn argv(&self) -> Vec<String> {
        let v = |s: &[&str]| s.iter().map(|x| x.to_string()).collect::<Vec<_>>();
        match self {
            Removal::Dnf { package } => {
                let mut a = v(&["dnf", "remove", "-y"]);
                a.push(package.clone());
                a
            }
            Removal::Extra { remaining, .. } => {
                let mut a = v(&["nisse-choices", "change", "extras"]);
                a.push(remaining.join(","));
                a
            }
            Removal::Flatpak { app_id, system } => {
                let mut a = v(&["flatpak", "uninstall", "-y", "--noninteractive", if *system { "--system" } else { "--user" }]);
                a.push(app_id.clone());
                a
            }
        }
    }

    /// Whether the command must run as root (a flatpak asks the system's own box itself).
    pub fn needs_root(&self) -> bool {
        !matches!(self, Removal::Flatpak { .. })
    }
}

/// Who owns a file, and who needs a package (rpm, in the real one).
pub trait Owners {
    fn owner(&self, file: &Path) -> Option<String>;
    /// Packages that need `package` (a direct requirement).
    fn dependents(&self, _package: &str) -> Vec<String> {
        Vec::new()
    }
}

/// The real thing: `rpm`.
pub struct Rpm;

impl Owners for Rpm {
    fn owner(&self, file: &Path) -> Option<String> {
        let out = Command::new("rpm").args(["-qf", "--qf", "%{NAME}\n"]).arg(file).output().ok()?;
        out.status.success().then(|| String::from_utf8_lossy(&out.stdout).lines().next().map(String::from)).flatten().filter(|s| !s.is_empty())
    }

    fn dependents(&self, package: &str) -> Vec<String> {
        Command::new("rpm")
            .args(["-q", "--whatrequires", "--qf", "%{NAME}\n", package])
            .output()
            .map(|o| String::from_utf8_lossy(&o.stdout).lines().filter(|l| !l.is_empty() && !l.starts_with("no package")).map(String::from).collect())
            .unwrap_or_default()
    }
}

pub struct Scanner {
    /// The folders of desktop files, the first one that has an id wins.
    pub dirs: Vec<PathBuf>,
    /// Which of them are flatpak exports (a subset of `dirs`), and whether each is the system's (true) or the person's own (false); a file there is named by the app id.
    pub flatpak_dirs: Vec<(PathBuf, bool)>,
    pub owners: Box<dyn Owners>,
    /// What came with nisse; None when there is no record.
    pub system: Option<HashSet<String>>,
    pub extras: Vec<Extra>,
    /// The extras that are ticked now.
    pub selected: Vec<String>,
}

/// The file's `[Desktop Entry]` keys (unlocalized).
fn entry(text: &str) -> Vec<(String, String)> {
    let mut in_entry = false;
    let mut out = Vec::new();
    for line in text.lines() {
        let line = line.trim();
        if line.starts_with('[') {
            in_entry = line == "[Desktop Entry]";
            continue;
        }
        if in_entry {
            if let Some((k, v)) = line.split_once('=') {
                if !k.contains('[') {
                    out.push((k.trim().to_string(), v.trim().to_string()));
                }
            }
        }
    }
    out
}

fn get<'a>(e: &'a [(String, String)], key: &str) -> Option<&'a str> {
    e.iter().find(|(k, _)| k == key).map(|(_, v)| v.as_str())
}

fn list_has(value: &str, word: &str) -> bool {
    value.split(';').any(|w| w == word)
}

impl Scanner {
    /// The real scanner for this person: the system's, the flatpaks' and the person's own application folders, rpm, the record of the image and the extras catalog.
    pub fn real(extras: Vec<Extra>, selected: Vec<String>) -> Scanner {
        let home = std::env::var_os("HOME").map(PathBuf::from).unwrap_or_default();
        let data = std::env::var_os("XDG_DATA_HOME").map(PathBuf::from).unwrap_or_else(|| home.join(".local/share"));
        let fp_user = data.join("flatpak/exports/share/applications");
        let fp_sys = PathBuf::from("/var/lib/flatpak/exports/share/applications");
        let record = std::env::var_os("NISSE_SYSTEM_PACKAGES").map(PathBuf::from).unwrap_or_else(|| PathBuf::from("/var/lib/nisse/system-packages"));
        Scanner {
            dirs: vec![data.join("applications"), fp_user.clone(), fp_sys.clone(), PathBuf::from("/usr/share/applications")],
            flatpak_dirs: vec![(fp_user, false), (fp_sys, true)],
            owners: Box::new(Rpm),
            system: fs::read_to_string(record).ok().map(|t| t.lines().map(str::trim).filter(|l| !l.is_empty()).map(String::from).collect()),
            extras,
            selected,
        }
    }

    pub fn list(&self) -> Vec<Program> {
        let mut seen: HashSet<String> = HashSet::new();
        let mut out = Vec::new();
        for dir in &self.dirs {
            let Ok(rd) = fs::read_dir(dir) else { continue };
            let mut files: Vec<PathBuf> = rd.filter_map(|e| e.ok()).map(|e| e.path()).filter(|p| p.extension().is_some_and(|x| x == "desktop")).collect();
            files.sort();
            for path in files {
                let id = path.file_name().unwrap().to_string_lossy().to_string();
                if !seen.insert(id.clone()) {
                    continue; // an earlier folder has this id
                }
                let Ok(text) = fs::read_to_string(&path) else { continue };
                let e = entry(&text);
                if get(&e, "Type") != Some("Application") || get(&e, "Exec").is_none() {
                    continue;
                }
                if get(&e, "NoDisplay") == Some("true") || get(&e, "Hidden") == Some("true") {
                    continue;
                }
                if get(&e, "OnlyShowIn").is_some_and(|v| !list_has(v, "KDE")) || get(&e, "NotShowIn").is_some_and(|v| list_has(v, "KDE")) {
                    continue;
                }
                let name = get(&e, "Name").unwrap_or(&id).to_string();
                let source = if let Some((_, system)) = self.flatpak_dirs.iter().find(|(d, _)| path.starts_with(d)) {
                    Source::Flatpak { app_id: id.trim_end_matches(".desktop").to_string(), system: *system }
                } else {
                    // a person's own copy of a desktop file has no package: it keeps the owner of the one it hides (the same id in a later folder)
                    let owner = self.owners.owner(&path).or_else(|| self.dirs.iter().skip_while(|d| !path.starts_with(d)).skip(1).find_map(|d| self.owners.owner(&d.join(&id))));
                    match owner {
                        Some(package) => Source::Rpm { package },
                        None => Source::Unknown,
                    }
                };
                out.push(Program { id, name, comment: get(&e, "Comment").unwrap_or("").to_string(), icon: get(&e, "Icon").unwrap_or("").to_string(), source });
            }
        }
        out.sort_by(|a, b| a.name.to_lowercase().cmp(&b.name.to_lowercase()).then_with(|| a.id.cmp(&b.id)));
        out
    }

    /// What removing this program means, or why it stays.
    pub fn removal(&self, p: &Program) -> Result<Removal, Keep> {
        match &p.source {
            Source::Unknown => Err(Keep::NotOurs),
            Source::Flatpak { app_id, system } => Ok(Removal::Flatpak { app_id: app_id.clone(), system: *system }),
            Source::Rpm { package } => {
                let Some(system) = &self.system else { return Err(Keep::NoRecord) };
                if package.starts_with("nisse-") || system.contains(package) {
                    return Err(Keep::PartOfNisse);
                }
                if self.owners.dependents(package).iter().any(|d| d.starts_with("nisse-") || system.contains(d)) {
                    return Err(Keep::NeededByNisse);
                }
                if let Some(extra) = self.extras.iter().find(|x| x.packages.iter().any(|q| q == package) && self.selected.contains(&x.id)) {
                    let remaining = self.selected.iter().filter(|s| **s != extra.id).cloned().collect();
                    return Ok(Removal::Extra { item: extra.id.clone(), remaining });
                }
                Ok(Removal::Dnf { package: package.clone() })
            }
        }
    }

    /// The list as JSON for the window.
    pub fn json(&self) -> String {
        let programs: Vec<serde_json::Value> = self
            .list()
            .iter()
            .map(|p| {
                let removal = self.removal(p);
                let (source, package) = match &p.source {
                    Source::Rpm { package } => ("rpm", package.as_str()),
                    Source::Flatpak { app_id, .. } => ("flatpak", app_id.as_str()),
                    Source::Unknown => ("unknown", ""),
                };
                json!({
                    "id": p.id, "name": p.name, "comment": p.comment, "icon": p.icon, "source": source, "package": package,
                    "removable": removal.is_ok(),
                    "why_not": removal.as_ref().err().map(|k| k.sentence()),
                })
            })
            .collect();
        serde_json::to_string_pretty(&json!({ "programs": programs })).unwrap_or_default()
    }
}
