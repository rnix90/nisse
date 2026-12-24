// SPDX-License-Identifier: GPL-2.0-or-later
//! The watch list (N-940): the apps the person asked the AI to read the windows of, and nothing else. An app is on the list because the person put it there (the "Watch an
//! app" button, the title-bar icon, or by asking the AI), never by the AI's own choice, and `read_watched` is the only way the window reader is called: an app that is not
//! listed is never asked for.
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

/// Reads the text of an app's windows. The real one uses the screen tools (a later task); tests use a fake that counts what it was asked.
pub trait WindowReader {
    /// What the app's windows show right now as plain text, or None when it has no window or nothing could be read.
    fn read(&self, app_id: &str) -> Option<String>;
}

/// The listed apps, kept in `watched.json` (a sorted JSON array of app ids) in the inbox folder.
#[derive(Clone)]
pub struct WatchList {
    file: PathBuf,
    apps: Vec<String>,
}

/// The one spelling of an application id: a desktop file's name without its ending. The title bar, the widget and the AI name an app either way, and the window reader
/// matches on the id's last word.
pub fn plain_id(app_id: &str) -> &str {
    app_id.strip_suffix(".desktop").unwrap_or(app_id)
}

fn valid(app_id: &str) -> bool {
    !app_id.is_empty() && app_id.len() <= 128 && app_id.chars().all(|c| c.is_ascii_alphanumeric() || matches!(c, '.' | '-' | '_' | '+'))
}

impl WatchList {
    /// Opens the list in `dir`. A missing or damaged file is an empty list (the next change writes a good one).
    pub fn open(dir: &Path) -> io::Result<WatchList> {
        fs::create_dir_all(dir)?;
        let file = dir.join("watched.json");
        let mut apps: Vec<String> = fs::read_to_string(&file).ok().and_then(|t| serde_json::from_str(&t).ok()).unwrap_or_default();
        apps.iter_mut().for_each(|a| *a = plain_id(a).to_string()); // the title bar of 2026-12-24 wrote the ending
        apps.retain(|a| valid(a));
        apps.sort();
        apps.dedup();
        Ok(WatchList { file, apps })
    }

    fn save(&self) -> io::Result<()> {
        let text = serde_json::to_string(&self.apps).map_err(io::Error::other)?;
        // written beside, then renamed over, so a crash never leaves half a list
        let tmp = self.file.with_extension("json.tmp");
        fs::write(&tmp, text)?;
        fs::rename(&tmp, &self.file)
    }

    /// Puts an app on the list (a second add changes nothing). An id that is not a plain app id (letters, digits, dot, dash, underscore, plus) is refused.
    pub fn add(&mut self, app_id: &str) -> io::Result<()> {
        let app_id = plain_id(app_id);
        if !valid(app_id) {
            return Err(io::Error::new(io::ErrorKind::InvalidInput, "that is not an application id"));
        }
        if !self.apps.iter().any(|a| a == app_id) {
            self.apps.push(app_id.to_string());
            self.apps.sort();
            self.save()?;
        }
        Ok(())
    }

    /// Takes an app off the list (nothing happens for one that is not on it).
    pub fn remove(&mut self, app_id: &str) -> io::Result<()> {
        let app_id = plain_id(app_id);
        let before = self.apps.len();
        self.apps.retain(|a| a != app_id);
        if self.apps.len() != before {
            self.save()?;
        }
        Ok(())
    }

    pub fn contains(&self, app_id: &str) -> bool {
        self.apps.iter().any(|a| a == plain_id(app_id))
    }

    /// The listed apps, sorted.
    pub fn list(&self) -> Vec<String> {
        self.apps.clone()
    }
}

/// Reads the windows of every listed app, and only those. Apps that gave no text are left out.
pub fn read_watched(list: &WatchList, reader: &dyn WindowReader) -> Vec<(String, String)> {
    list.apps.iter().filter_map(|app| reader.read(app).map(|text| (app.clone(), text))).collect()
}
