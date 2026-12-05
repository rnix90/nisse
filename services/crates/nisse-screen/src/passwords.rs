// SPDX-License-Identifier: GPL-2.0-or-later
//! Saved passwords (design section 7): one root-only file per name, in a folder for each account. The AI uses them by
//! name. They are not a secret from it: it can read what it types.

use std::io::{self, Write};
use std::os::unix::fs::{DirBuilderExt, OpenOptionsExt, PermissionsExt};
use std::path::{Path, PathBuf};

use crate::proto::{ErrorKind, Secret, WireError};

const MAX_NAME: usize = 40;
const MAX_VALUE: usize = 200;

/// `[a-z0-9-]{1,40}`: nothing that could name a file outside the account's folder.
pub fn valid_name(name: &str) -> bool {
    (1..=MAX_NAME).contains(&name.len())
        && name
            .bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-')
}

fn invalid(message: &str) -> WireError {
    WireError::new(ErrorKind::Invalid, message)
}

fn failed(error: io::Error) -> WireError {
    WireError::new(ErrorKind::Failed, format!("The saved passwords: {error}."))
}

fn none_such() -> WireError {
    invalid("There is no saved password with that name.")
}

pub struct Store {
    root: PathBuf,
}

impl Store {
    pub fn new(root: PathBuf) -> Store {
        Store { root }
    }

    fn folder(&self, uid: u32) -> PathBuf {
        self.root.join(uid.to_string())
    }

    fn path(&self, uid: u32, name: &str) -> Result<PathBuf, WireError> {
        if !valid_name(name) {
            return Err(invalid("A name is 1 to 40 of the letters a to z, digits and hyphens."));
        }
        Ok(self.folder(uid).join(name))
    }

    /// Makes sure the folder of `uid` is the one of the account called `account`. Numbers are used again after an account
    /// is deleted, so a folder saved under another name, or under none, goes with everything in it.
    pub fn claim(&self, uid: u32, account: &str) -> Result<(), WireError> {
        let folder = self.folder(uid);
        // A name cannot start with a dot, so this is never mistaken for a password.
        let owner = folder.join(".owner");
        match std::fs::read_to_string(&owner) {
            Ok(name) if name == account => return Ok(()),
            Ok(_) => {}
            Err(error) if error.kind() == io::ErrorKind::NotFound => {}
            Err(error) => return Err(failed(error)),
        }
        match std::fs::remove_dir_all(&folder) {
            Ok(()) => {}
            Err(error) if error.kind() == io::ErrorKind::NotFound => {}
            Err(error) => return Err(failed(error)),
        }
        self.make(&folder)?;
        std::fs::write(owner, account).map_err(failed)
    }

    /// The folder and the one above it, for root alone.
    fn make(&self, folder: &Path) -> Result<(), WireError> {
        let mut folders = std::fs::DirBuilder::new();
        folders.recursive(true).mode(0o700).create(folder).map_err(failed)?;
        for dir in [self.root.as_path(), folder] {
            std::fs::set_permissions(dir, std::fs::Permissions::from_mode(0o700)).map_err(failed)?;
        }
        Ok(())
    }

    pub fn set(&self, uid: u32, name: &str, value: &Secret) -> Result<(), WireError> {
        let path = self.path(uid, name)?;
        let text = value.reveal();
        // A line break would press Return in the middle of it and type the rest somewhere else.
        if text.is_empty() || text.chars().count() > MAX_VALUE || text.chars().any(char::is_control) {
            return Err(invalid(
                "A password is 1 to 200 characters, with no line breaks or other control characters.",
            ));
        }
        let folder = self.folder(uid);
        self.make(&folder)?;
        // Written beside it and renamed over, so a name never holds half a value. A name cannot start with a dot.
        let new = folder.join(format!(".{name}.new"));
        let _ = std::fs::remove_file(&new);
        let mut file = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .mode(0o600)
            .open(&new)
            .map_err(failed)?;
        file.write_all(text.as_bytes()).map_err(failed)?;
        file.sync_all().map_err(failed)?;
        std::fs::rename(new, path).map_err(failed)
    }

    pub fn get(&self, uid: u32, name: &str) -> Result<Secret, WireError> {
        match std::fs::read_to_string(self.path(uid, name)?) {
            Ok(text) => Ok(Secret::new(text)),
            Err(error) if error.kind() == io::ErrorKind::NotFound => Err(none_such()),
            Err(error) => Err(failed(error)),
        }
    }

    /// The names, in order. Never the values.
    pub fn list(&self, uid: u32) -> Result<Vec<String>, WireError> {
        let entries = match std::fs::read_dir(self.folder(uid)) {
            Ok(entries) => entries,
            Err(error) if error.kind() == io::ErrorKind::NotFound => return Ok(Vec::new()),
            Err(error) => return Err(failed(error)),
        };
        let mut names: Vec<String> = entries
            .filter_map(|entry| entry.ok()?.file_name().into_string().ok())
            .filter(|name| valid_name(name))
            .collect();
        names.sort();
        Ok(names)
    }

    pub fn remove(&self, uid: u32, name: &str) -> Result<(), WireError> {
        match std::fs::remove_file(self.path(uid, name)?) {
            Ok(()) => Ok(()),
            Err(error) if error.kind() == io::ErrorKind::NotFound => Err(none_such()),
            Err(error) => Err(failed(error)),
        }
    }
}
