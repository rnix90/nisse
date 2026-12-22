// SPDX-License-Identifier: GPL-2.0-or-later
//! The This PC folder: a link per drive and one to each of the person's folders. Only a folder nisse made (it has the marker file) is ever rewritten or removed.

use std::fs;
use std::io;
use std::os::unix::fs::symlink;
use std::path::Path;

use crate::Plan;

pub const MARKER: &str = ".nisse-this-pc";
/// The person's folders that are linked when they exist.
pub const FOLDERS: [&str; 6] = ["Desktop", "Documents", "Downloads", "Music", "Pictures", "Videos"];

fn ours(folder: &Path) -> bool {
    folder.join(MARKER).is_file()
}

fn clear_links(folder: &Path) -> io::Result<()> {
    for e in fs::read_dir(folder)? {
        let e = e?;
        if e.file_name() == MARKER {
            continue;
        }
        if e.file_type()?.is_symlink() {
            fs::remove_file(e.path())?;
        }
    }
    Ok(())
}

/// Makes (or remakes) the folder: the marker, a link per drive of `plan`, a link per existing folder of `home`. Refuses a folder that is not nisse's own.
pub fn write(folder: &Path, plan: &Plan, home: &Path) -> io::Result<()> {
    if folder.exists() && !ours(folder) {
        return Err(io::Error::new(io::ErrorKind::AlreadyExists, format!("{} exists and is not nisse's", folder.display())));
    }
    fs::create_dir_all(folder)?;
    fs::write(folder.join(MARKER), "nisse made this folder: drive letters as links. It is rewritten at every login.\n")?;
    clear_links(folder)?;
    for e in &plan.entries {
        symlink(&e.target, folder.join(&e.title))?;
    }
    for name in FOLDERS {
        let target = home.join(name);
        if target.is_dir() {
            symlink(&target, folder.join(name))?;
        }
    }
    Ok(())
}

/// Removes the folder if it is nisse's; a folder of the person's own with that name is left exactly as it is. Nothing there is an error.
pub fn remove(folder: &Path) -> io::Result<()> {
    if !folder.exists() || !ours(folder) {
        return Ok(());
    }
    clear_links(folder)?;
    fs::remove_file(folder.join(MARKER))?;
    // anything else in it is not ours: leave the folder then
    match fs::remove_dir(folder) {
        Ok(()) => Ok(()),
        Err(e) if e.kind() == io::ErrorKind::DirectoryNotEmpty || e.raw_os_error() == Some(39) => Ok(()),
        Err(e) => Err(e),
    }
}
