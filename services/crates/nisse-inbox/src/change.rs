// SPDX-License-Identifier: GPL-2.0-or-later
//! "Change This" (N-940), level 1: the AI changes one section's folder (the widgets) in a staged copy; the person sees it live for a few seconds and answers Keep? Yes or
//! No; no answer, No, or a shell that cannot load the copy puts the old version back. The folders:
//!
//! ```text
//! <root>/<section>          the live folder the shell reads
//! <root>/.staged/<section>  the copy the AI works in (the only place its session may write)
//! <root>/.saved/<section>   the version before the last change: one step of undo
//! <root>/.older/<section>   that step while the next change is a preview: a No puts it back, a Yes drops it
//! <root>/.preview           the section whose change is live and not yet answered (read at the next start)
//! ```
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

fn bad(why: &str) -> io::Error {
    io::Error::new(io::ErrorKind::InvalidInput, why.to_string())
}

fn valid_section(name: &str) -> bool {
    !name.is_empty() && name.len() <= 64 && !name.starts_with('.') && name.chars().all(|c| c.is_ascii_alphanumeric() || c == '-' || c == '_')
}

/// Copies a folder with its files (symbolic links are not followed or copied: a staged copy holds plain files only).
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

/// Moves a folder where it is one, and does nothing where there is none.
fn put_aside(from: &Path, to: &Path) -> io::Result<()> {
    if !from.is_dir() {
        return Ok(());
    }
    fs::create_dir_all(to.parent().unwrap_or(Path::new(".")))?;
    remove_dir(to)?;
    fs::rename(from, to)
}

#[derive(Debug, Clone)]
pub struct Change {
    pub section: String,
    pub live: PathBuf,
    pub staged: PathBuf,
    pub saved: PathBuf,
    older: PathBuf,
    marker: PathBuf,
}

impl Change {
    /// Copies the section's live folder to its staged folder (an empty one when the section has no folder yet). A section name that is not a plain word is refused.
    pub fn begin(sections_root: &Path, section: &str) -> io::Result<Change> {
        if !valid_section(section) {
            return Err(bad("that is not a section name"));
        }
        let change = Change {
            section: section.to_string(),
            live: sections_root.join(section),
            staged: sections_root.join(".staged").join(section),
            saved: sections_root.join(".saved").join(section),
            older: sections_root.join(".older").join(section),
            marker: sections_root.join(".preview"),
        };
        remove_dir(&change.staged)?;
        if change.live.is_dir() {
            copy_dir(&change.live, &change.staged)?;
        } else {
            fs::create_dir_all(&change.staged)?;
        }
        Ok(change)
    }

    /// Shows the staged version: the live folder becomes the saved one (an older saved version waits aside for the answer) and the staged copy becomes live. Recorded as a preview until
    /// `keep` or `revert`, so a daemon that stops meanwhile puts the old version back at the next start.
    pub fn commit(&self) -> io::Result<()> {
        fs::create_dir_all(self.saved.parent().unwrap_or(Path::new(".")))?;
        remove_dir(&self.older)?;
        put_aside(&self.saved, &self.older)?;
        let had_live = self.live.is_dir();
        if had_live {
            fs::rename(&self.live, &self.saved)?;
        } else {
            fs::create_dir_all(&self.saved)?; // there was nothing: reverting leaves an empty folder
        }
        if let Err(e) = fs::rename(&self.staged, &self.live) {
            if had_live {
                let _ = fs::rename(&self.saved, &self.live);
            }
            let _ = put_aside(&self.older, &self.saved);
            return Err(e);
        }
        fs::write(&self.marker, &self.section)
    }

    /// The answer Yes: the new version stays; the old one is kept as the one step of undo.
    pub fn keep(&self) -> io::Result<()> {
        remove_dir(&self.older)?;
        match fs::remove_file(&self.marker) {
            Err(e) if e.kind() != io::ErrorKind::NotFound => Err(e),
            _ => Ok(()),
        }
    }

    /// The answer No (or the countdown, or a load failure): after a commit the saved version is live again; before one the staged copy is dropped.
    pub fn revert(&self) -> io::Result<()> {
        if self.marker_names(&self.section) && self.saved.is_dir() {
            remove_dir(&self.live)?;
            fs::rename(&self.saved, &self.live)?;
            put_aside(&self.older, &self.saved)?;
        } else {
            remove_dir(&self.staged)?;
        }
        self.keep()
    }

    fn marker_names(&self, section: &str) -> bool {
        fs::read_to_string(&self.marker).map(|t| t.trim() == section).unwrap_or(false)
    }

    /// Goes back one step to the version before the last kept change. False when there is none (a second undo finds nothing).
    pub fn undo_once(sections_root: &Path, section: &str) -> io::Result<bool> {
        if !valid_section(section) {
            return Err(bad("that is not a section name"));
        }
        let saved = sections_root.join(".saved").join(section);
        if !saved.is_dir() {
            return Ok(false);
        }
        let live = sections_root.join(section);
        remove_dir(&live)?;
        fs::rename(&saved, &live)?;
        Ok(true)
    }

    /// At start: a preview that was live when the daemon stopped is put back as it was (the saved version is loaded again). Returns the sections it undid.
    pub fn recover(sections_root: &Path) -> io::Result<Vec<String>> {
        let marker = sections_root.join(".preview");
        let Ok(section) = fs::read_to_string(&marker) else { return Ok(Vec::new()) };
        let section = section.trim().to_string();
        let mut undone = Vec::new();
        if valid_section(&section) {
            let live = sections_root.join(&section);
            let saved = sections_root.join(".saved").join(&section);
            if saved.is_dir() {
                remove_dir(&live)?;
                fs::rename(&saved, &live)?;
                put_aside(&sections_root.join(".older").join(&section), &saved)?;
                undone.push(section);
            }
        }
        fs::remove_file(&marker)?;
        Ok(undone)
    }
}

struct Open {
    change: Change,
    /// Set once the staged version is live: when the countdown ends.
    deadline_ms: Option<u64>,
}

/// One change at a time, with the countdown. The clock is passed in, so a test needs no waiting.
pub struct ChangeManager {
    root: PathBuf,
    open: Option<Open>,
}

impl ChangeManager {
    pub fn new(sections_root: &Path) -> ChangeManager {
        ChangeManager { root: sections_root.to_path_buf(), open: None }
    }

    pub fn root(&self) -> &Path {
        &self.root
    }

    pub fn is_open(&self) -> bool {
        self.open.is_some()
    }

    pub fn section(&self) -> Option<&str> {
        self.open.as_ref().map(|o| o.change.section.as_str())
    }

    /// Stages a section and returns the staged folder (where the AI's session works). Refused while another change is open.
    pub fn begin(&mut self, section: &str) -> io::Result<PathBuf> {
        if self.open.is_some() {
            return Err(io::Error::new(io::ErrorKind::AlreadyExists, "another change is waiting for an answer"));
        }
        let change = Change::begin(&self.root, section)?;
        let staged = change.staged.clone();
        self.open = Some(Open { change, deadline_ms: None });
        Ok(staged)
    }

    /// The AI is done: show the staged version live and start the countdown.
    pub fn present(&mut self, now_ms: u64, countdown_ms: u64) -> io::Result<()> {
        let open = self.open.as_mut().ok_or_else(|| bad("no change is open"))?;
        open.change.commit()?;
        open.deadline_ms = Some(now_ms + countdown_ms);
        Ok(())
    }

    /// Starts the countdown again: a change that takes a while to come up (the whole desktop) is not over before the person has seen it.
    pub fn wait_until(&mut self, deadline_ms: u64) {
        if let Some(open) = self.open.as_mut().filter(|o| o.deadline_ms.is_some()) {
            open.deadline_ms = Some(deadline_ms);
        }
    }

    /// Keep? Yes (true) or No (false).
    pub fn answer(&mut self, keep: bool) -> io::Result<()> {
        let Some(open) = self.open.take() else { return Ok(()) };
        if keep && open.deadline_ms.is_some() {
            open.change.keep()
        } else {
            open.change.revert()
        }
    }

    /// Whole seconds left on the countdown (rounded up), or None when there is none running.
    pub fn seconds_left(&self, now_ms: u64) -> Option<u64> {
        let deadline = self.open.as_ref()?.deadline_ms?;
        Some(deadline.saturating_sub(now_ms).div_ceil(1000))
    }

    /// Reverts when the countdown has run out; returns the section it reverted.
    pub fn tick(&mut self, now_ms: u64) -> io::Result<Option<String>> {
        let due = self.open.as_ref().and_then(|o| o.deadline_ms).is_some_and(|d| now_ms >= d);
        if !due {
            return Ok(None);
        }
        let section = self.open.as_ref().map(|o| o.change.section.clone());
        self.answer(false)?;
        Ok(section)
    }

    /// The shell could not load the staged version: back at once. False when no change is open.
    pub fn load_failed(&mut self) -> io::Result<bool> {
        if self.open.is_none() {
            return Ok(false);
        }
        self.answer(false)?;
        Ok(true)
    }
}
