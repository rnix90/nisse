// SPDX-License-Identifier: GPL-2.0-or-later
//! The part of the AI Native desktop's setup that a paired phone shares (N-940d): which apps are watched and which widgets show, one yes or no each with the time the person
//! chose it. The later choice wins, on both sides. Kept in `setup.json` in the inbox folder.
use serde::{Deserialize, Serialize};
use std::collections::BTreeMap;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

pub const WATCH: &str = "watch:";
pub const WIDGET: &str = "widget:";
const MAX_ENTRIES: usize = 1000;

#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
pub struct Choice {
    pub on: bool,
    pub decided_ms: u64,
}

pub type Choices = BTreeMap<String, Choice>;

pub struct SharedSetup {
    file: PathBuf,
    choices: Choices,
}

/// `watch:` and an application id, or `widget:` and a widget id.
fn valid(key: &str) -> bool {
    let Some(name) = key.strip_prefix(WATCH).or_else(|| key.strip_prefix(WIDGET)) else { return false };
    !name.is_empty() && name.len() <= 128 && name.bytes().all(|c| c.is_ascii_alphanumeric() || matches!(c, b'.' | b'-' | b'_' | b'+'))
}

impl SharedSetup {
    /// A missing or damaged file is an empty setup.
    pub fn open(dir: &Path) -> io::Result<SharedSetup> {
        fs::create_dir_all(dir)?;
        let file = dir.join("setup.json");
        let mut choices: Choices = fs::read_to_string(&file).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
        choices.retain(|k, _| valid(k));
        Ok(SharedSetup { file, choices })
    }

    fn save(&self) -> io::Result<()> {
        let tmp = self.file.with_extension("json.tmp");
        fs::write(&tmp, serde_json::to_string(&self.choices).map_err(io::Error::other)?)?;
        fs::rename(&tmp, &self.file)
    }

    pub fn choices(&self) -> &Choices {
        &self.choices
    }

    /// The choices that start with `prefix`, without it.
    pub fn with_prefix(&self, prefix: &str) -> BTreeMap<String, bool> {
        self.choices.iter().filter_map(|(k, c)| Some((k.strip_prefix(prefix)?.to_string(), c.on))).collect()
    }

    /// The person chose, now. False when nothing changed or the key is not one.
    pub fn choose(&mut self, key: &str, on: bool, now_ms: u64) -> bool {
        let old = self.choices.get(key).copied();
        if !valid(key) || old.is_some_and(|c| c.on == on) {
            return false;
        }
        let decided_ms = now_ms.max(old.map_or(0, |c| c.decided_ms + 1));
        self.choices.insert(key.to_string(), Choice { on, decided_ms });
        self.save().is_ok()
    }

    /// Something that was on before this file existed (a watch list from an earlier version): known, but not a choice made now.
    pub fn found_on(&mut self, key: &str) {
        if valid(key) && !self.choices.contains_key(key) {
            self.choices.insert(key.to_string(), Choice { on: true, decided_ms: 0 });
            let _ = self.save();
        }
    }

    /// Takes in another device's choices; returns the keys whose yes or no is different now.
    pub fn merge(&mut self, theirs: Choices, now_ms: u64) -> Vec<(String, bool)> {
        let mut changed = Vec::new();
        for (key, c) in theirs {
            let c = Choice { decided_ms: c.decided_ms.min(now_ms), ..c };
            let old = self.choices.get(&key).copied();
            // at the same moment "on" stands, so both sides agree
            let wins = old.is_none_or(|o| (c.decided_ms, c.on) > (o.decided_ms, o.on));
            if !valid(&key) || !wins || (old.is_none() && self.choices.len() >= MAX_ENTRIES) {
                continue;
            }
            self.choices.insert(key.clone(), c);
            if old.is_none_or(|o| o.on != c.on) {
                changed.push((key, c.on));
            }
        }
        let _ = self.save();
        changed
    }
}
