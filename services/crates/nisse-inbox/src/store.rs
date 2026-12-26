// SPDX-License-Identifier: GPL-2.0-or-later
use crate::item::{Item, State};
use crate::twin::{twins, CLOSE_MS};
use serde::{Deserialize, Serialize};
use std::collections::hash_map::RandomState;
use std::collections::HashMap;
use std::fs::{self, OpenOptions};
use std::hash::{BuildHasher, Hasher};
use std::io::{self, Write};
use std::path::{Path, PathBuf};

/// The version of the line format, shared with the Android launcher. A line of another version is skipped, never guessed at.
pub const VERSION: u32 = 1;
/// The same line from the same sender counts as a new message only when it comes at least this long after the last one: a phone can show a notification minutes late.
const AGAIN_MS: u64 = 10 * 60 * 1000;

/// How long an item is kept after the person archived or answered it (Bert, 2026-12-24); the launcher has the same rule.
pub const KEPT_MS: u64 = 7 * 86_400_000;

/// Whether an item was dealt with more than seven days ago. One an app took back carries no time of its own: the day it came counts.
pub(crate) fn is_old(item: &Item, now_ms: u64) -> bool {
    let at = if item.decided_ms > 0 { item.decided_ms } else { item.at_ms };
    matches!(item.state, State::Archived | State::Answered) && at.saturating_add(KEPT_MS) <= now_ms
}

#[derive(Debug, thiserror::Error)]
pub enum StoreError {
    #[error("no such item")]
    NotFound,
    #[error("the store could not be written: {0}")]
    Io(#[from] io::Error),
}

fn version() -> u32 {
    VERSION
}

#[derive(Serialize, Deserialize)]
struct Line {
    #[serde(default = "version")]
    v: u32,
    #[serde(flatten)]
    item: Item,
    /// Absent in lines from before N-940d, which are numbered as they are read.
    #[serde(default)]
    rev: u64,
}

/// The items, kept in one append-only line file (`items.jsonl`): every change appends the item's whole new form with the next revision number, and the last line for an id
/// wins. A line that does not parse is skipped. Undo is kept for this run only.
pub struct Store {
    file: PathBuf,
    book: String,
    items: Vec<Item>,
    revs: Vec<u64>,
    last_rev: u64,
    index: HashMap<String, usize>,
    /// One entry for each thing the person did: the item and, for a message seen on two devices, its other copy.
    undo: Vec<Vec<(String, State)>>,
}

pub(crate) fn new_book_name() -> String {
    // the standard library's hasher keys are random per instance; a name that differs from other books is all that is needed
    let word = || format!("{:016x}", RandomState::new().build_hasher().finish());
    word() + &word()
}

/// The name of this set of items: a device remembers how far it got in a book, so a new book (a reinstall) must not look like the old one.
fn open_book(dir: &Path) -> io::Result<String> {
    let file = dir.join("book");
    if let Ok(text) = fs::read_to_string(&file) {
        let name = text.trim();
        if name.len() == 32 && name.chars().all(|c| c.is_ascii_hexdigit()) {
            return Ok(name.to_string());
        }
    }
    let name = new_book_name();
    fs::write(&file, format!("{name}\n"))?;
    Ok(name)
}

impl Store {
    pub fn open(dir: &Path) -> io::Result<Store> {
        fs::create_dir_all(dir)?;
        let file = dir.join("items.jsonl");
        let book = open_book(dir)?;
        let mut store = Store { file, book, items: Vec::new(), revs: Vec::new(), last_rev: 0, index: HashMap::new(), undo: Vec::new() };
        // lines that were removed took their numbers with them; a device that got as far as those must still hear of the next change
        store.last_rev = fs::read_to_string(dir.join("last-rev")).ok().and_then(|t| t.trim().parse().ok()).unwrap_or(0);
        let highest = store.last_rev;
        store.last_rev = 0;
        if let Ok(bytes) = fs::read(&store.file) {
            for line in String::from_utf8_lossy(&bytes).lines() {
                let Ok(line) = serde_json::from_str::<Line>(line) else { continue };
                if line.v != VERSION {
                    continue;
                }
                let rev = line.rev.max(store.last_rev + 1);
                store.put(line.item, rev);
            }
            if bytes.last().is_some_and(|b| *b != b'\n') {
                // a crash cut the last line short: close it, so the next change is a line of its own
                OpenOptions::new().append(true).open(&store.file)?.write_all(b"\n")?;
            }
        }
        store.last_rev = store.last_rev.max(highest);
        Ok(store)
    }

    pub fn book(&self) -> &str {
        &self.book
    }

    fn put(&mut self, item: Item, rev: u64) {
        self.last_rev = rev;
        match self.index.get(&item.id) {
            Some(&i) => {
                self.items[i] = item;
                self.revs[i] = rev;
            }
            None => {
                self.index.insert(item.id.clone(), self.items.len());
                self.items.push(item);
                self.revs.push(rev);
            }
        }
    }

    /// Writes the item's new form with the next revision and then keeps it.
    pub(crate) fn write(&mut self, item: Item) -> io::Result<()> {
        let rev = self.last_rev + 1;
        let mut line = serde_json::to_string(&Line { v: VERSION, item: item.clone(), rev }).map_err(io::Error::other)?;
        line.push('\n');
        OpenOptions::new().create(true).append(true).open(&self.file)?.write_all(line.as_bytes())?;
        self.put(item, rev);
        Ok(())
    }

    /// Adds an item; false when one with the same id is already there (the same notification twice) or it could not be written.
    pub fn add(&mut self, item: Item) -> bool {
        !self.index.contains_key(&item.id) && self.write(item).is_ok()
    }

    /// A message arrived. Like `add`, except that a line the person already archived or answered comes back when the same person sends it again later that day (the id is the
    /// same all day, and a second "are you there?" must not be lost). True when New Messages has something new.
    pub fn arrived(&mut self, item: Item) -> bool {
        let Some(old) = self.get(&item.id) else {
            let item = self.like_its_twin(item);
            let new = item.state == State::New;
            return self.add(item) && new;
        };
        if !matches!(old.state, State::Archived | State::Answered) || item.at_ms < old.at_ms.saturating_add(AGAIN_MS) {
            return false;
        }
        let decided_ms = item.at_ms.max(old.decided_ms + 1); // the arrival is the later word, on every device
        self.write(Item { state: State::New, decided_ms, ..item }).is_ok()
    }

    /// An untouched message whose copy from the other device the person has already dealt with, in the last ten minutes: dealt with too. One they brought back (it carries a
    /// time) is left alone.
    pub(crate) fn like_its_twin(&self, item: Item) -> Item {
        if item.decided() {
            return item;
        }
        let done = self.items.iter().find(|i| i.state != State::New && i.decided_ms > 0 && i.at_ms.abs_diff(item.at_ms) <= CLOSE_MS && twins(i, &item));
        match done {
            Some(twin) => Item { state: twin.state, decided_ms: twin.decided_ms, ..item },
            None => item,
        }
    }

    /// An app updated its notification, so this item is out of date: it is archived if the person has not touched it. Not their decision, so it carries no time.
    pub fn replaced(&mut self, id: &str) {
        if let Some(old) = self.get(id).filter(|i| !i.decided()).cloned() {
            let _ = self.write(Item { state: State::Archived, ..old });
        }
    }

    /// Removes for good what was archived or answered more than seven days ago, from the file too; returns how many.
    pub fn forget_old(&mut self, now_ms: u64) -> io::Result<usize> {
        let kept: Vec<(u64, Item)> = self.revs.iter().copied().zip(self.items.iter().cloned()).filter(|(_, i)| !is_old(i, now_ms)).collect();
        let gone = self.items.len() - kept.len();
        if gone == 0 {
            return Ok(0);
        }
        let mut in_order: Vec<&(u64, Item)> = kept.iter().collect();
        in_order.sort_by_key(|(rev, _)| *rev);
        let mut text = String::new();
        for (rev, item) in in_order {
            text += &serde_json::to_string(&Line { v: VERSION, item: item.clone(), rev: *rev }).map_err(io::Error::other)?;
            text.push('\n');
        }
        // the highest number first: a stop between the two leaves too much, never a number used twice
        fs::write(self.file.with_file_name("last-rev"), format!("{}\n", self.last_rev))?;
        let new = self.file.with_extension("new");
        let mut out = fs::File::create(&new)?;
        out.write_all(text.as_bytes())?;
        out.sync_all()?;
        fs::rename(&new, &self.file)?;
        (self.revs, self.items) = kept.into_iter().unzip();
        self.index = self.items.iter().enumerate().map(|(i, item)| (item.id.clone(), i)).collect();
        self.undo.retain(|step| step.iter().all(|(id, _)| self.index.contains_key(id)));
        Ok(gone)
    }

    pub fn get(&self, id: &str) -> Option<&Item> {
        self.index.get(id).map(|&i| &self.items[i])
    }

    /// The person moved an item, now. The copy another device saw of the same message goes with it.
    pub fn set_state(&mut self, id: &str, state: State, now_ms: u64) -> Result<(), StoreError> {
        let old = self.get(id).ok_or(StoreError::NotFound)?.clone();
        if old.state == state {
            return Ok(());
        }
        let copies: Vec<Item> = self.items.iter().filter(|i| i.state == old.state && twins(i, &old)).cloned().collect();
        let mut step = Vec::new();
        for item in std::iter::once(old).chain(copies) {
            step.push((item.id.clone(), item.state));
            self.write(Item { state, decided_ms: now_ms.max(item.decided_ms + 1), ..item })?;
        }
        self.undo.push(step);
        Ok(())
    }

    /// The items in any of `states`, newest first. A message two devices saw is there once, as this computer's own copy.
    pub fn list(&self, states: &[State]) -> Vec<Item> {
        let (own, theirs): (Vec<&Item>, Vec<&Item>) = self.items.iter().filter(|i| states.contains(&i.state)).partition(|i| i.label.is_none());
        let once = theirs.into_iter().filter(|t| !own.iter().any(|o| twins(o, t)));
        let mut out: Vec<Item> = own.iter().copied().chain(once).cloned().collect();
        out.sort_by(|a, b| b.at_ms.cmp(&a.at_ms));
        out
    }

    /// The items whose last change is after `rev`, in the order of those changes.
    pub(crate) fn changed_after(&self, rev: u64) -> Vec<(u64, &Item)> {
        let mut out: Vec<(u64, &Item)> = self.revs.iter().copied().zip(&self.items).filter(|(r, _)| *r > rev).collect();
        out.sort_by_key(|(r, _)| *r);
        out
    }

    /// Reverts the last state change made here in this run (a paired device's changes are not among them); returns the item's id.
    pub fn undo_last(&mut self, now_ms: u64) -> Option<String> {
        let step = self.undo.pop()?;
        let id = step.first()?.0.clone();
        for (id, previous) in step {
            let old = self.get(&id)?.clone();
            let decided_ms = now_ms.max(old.decided_ms + 1);
            self.write(Item { state: previous, decided_ms, ..old }).ok()?;
        }
        Some(id)
    }
}
