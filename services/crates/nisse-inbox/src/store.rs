// SPDX-License-Identifier: GPL-2.0-or-later
use crate::item::{Item, State};
use std::collections::HashMap;
use std::fs::{self, OpenOptions};
use std::io::{self, Write};
use std::path::{Path, PathBuf};

#[derive(Debug, thiserror::Error)]
pub enum StoreError {
    #[error("no such item")]
    NotFound,
    #[error("the store could not be written: {0}")]
    Io(#[from] io::Error),
}

/// The items, kept in one append-only line file (`items.jsonl`): every change appends the item's whole new form, and the last line for an id wins. A line that does not parse
/// is skipped. Undo is kept for this run only.
pub struct Store {
    file: PathBuf,
    items: Vec<Item>,
    index: HashMap<String, usize>,
    undo: Vec<(String, State)>,
}

impl Store {
    pub fn open(dir: &Path) -> io::Result<Store> {
        fs::create_dir_all(dir)?;
        let file = dir.join("items.jsonl");
        let mut store = Store { file, items: Vec::new(), index: HashMap::new(), undo: Vec::new() };
        if let Ok(text) = fs::read_to_string(&store.file) {
            for line in text.lines() {
                if let Ok(item) = serde_json::from_str::<Item>(line) {
                    store.put(item);
                }
            }
        }
        Ok(store)
    }

    fn put(&mut self, item: Item) {
        match self.index.get(&item.id) {
            Some(&i) => self.items[i] = item,
            None => {
                self.index.insert(item.id.clone(), self.items.len());
                self.items.push(item);
            }
        }
    }

    fn append(&self, item: &Item) -> io::Result<()> {
        let mut f = OpenOptions::new().create(true).append(true).open(&self.file)?;
        let mut line = serde_json::to_string(item).map_err(io::Error::other)?;
        line.push('\n');
        f.write_all(line.as_bytes())
    }

    /// Adds an item; false when one with the same id is already there (the same notification twice) or it could not be written.
    pub fn add(&mut self, item: Item) -> bool {
        if self.index.contains_key(&item.id) || self.append(&item).is_err() {
            return false;
        }
        self.put(item);
        true
    }

    pub fn get(&self, id: &str) -> Option<&Item> {
        self.index.get(id).map(|&i| &self.items[i])
    }

    pub fn set_state(&mut self, id: &str, state: State) -> Result<(), StoreError> {
        let i = *self.index.get(id).ok_or(StoreError::NotFound)?;
        let previous = self.items[i].state;
        if previous == state {
            return Ok(());
        }
        let mut changed = self.items[i].clone();
        changed.state = state;
        self.append(&changed)?;
        self.items[i] = changed;
        self.undo.push((id.to_string(), previous));
        Ok(())
    }

    /// The items in any of `states`, newest first.
    pub fn list(&self, states: &[State]) -> Vec<Item> {
        let mut out: Vec<Item> = self.items.iter().filter(|i| states.contains(&i.state)).cloned().collect();
        out.sort_by(|a, b| b.at_ms.cmp(&a.at_ms));
        out
    }

    /// Reverts the last state change made in this run; returns the item's id.
    pub fn undo_last(&mut self) -> Option<String> {
        let (id, previous) = self.undo.pop()?;
        let i = *self.index.get(&id)?;
        let mut restored = self.items[i].clone();
        restored.state = previous;
        if self.append(&restored).is_err() {
            return None;
        }
        self.items[i] = restored;
        Some(id)
    }
}
