// SPDX-License-Identifier: GPL-2.0-or-later
//! What Windows programs put into the menu (N-927k). Wine writes an entry that calls the Wine on the path, which is Fedora's; the program was perhaps installed with another
//! engine, and that one would then open its folder. `adopt` makes such an entry call `nisse-win-run --in FOLDER -- ...`, which knows whose folder it is.
use std::fs;
use std::io;
use std::path::{Path, PathBuf};

/// Whether this can be the name of a program's folder (`nisse_prefix::Store::program_id`, with `@ENGINE` behind it for a copy).
pub fn is_folder_name(name: &str) -> bool {
    !name.is_empty() && name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'@')
}

/// `Exec=` of an entry Wine wrote for a program in `prefixes`, as nisse wants it; None for any other.
fn ours(line: &str, prefixes: &str) -> Option<String> {
    let rest = line.strip_prefix("Exec=env ")?;
    // the quote is before the name of the variable since Wine 10, and was behind the = before
    let rest = rest.strip_prefix("\"WINEPREFIX=").or_else(|| rest.strip_prefix("WINEPREFIX=\""))?;
    let (folder, call) = rest.split_once("\" ")?;
    let name = folder.strip_prefix(prefixes)?.strip_prefix('/')?;
    let args = call.strip_prefix("wine ").or_else(|| call.split_once("/bin/wine ").map(|(_, a)| a))?;
    is_folder_name(name).then(|| format!("Exec=/usr/bin/nisse-win-run --in {name} -- {args}"))
}

/// Goes through the menu entries under `apps` and changes the ones of programs in `prefixes`. Gives back which.
pub fn adopt(apps: &Path, prefixes: &Path) -> io::Result<Vec<PathBuf>> {
    let prefixes_text = prefixes.display().to_string();
    let mut out = Vec::new();
    let mut folders = vec![apps.to_path_buf()];
    while let Some(dir) = folders.pop() {
        let Ok(list) = fs::read_dir(&dir) else { continue };
        for e in list.filter_map(|e| e.ok()) {
            let path = e.path();
            let Ok(kind) = e.file_type() else { continue };
            if kind.is_dir() {
                folders.push(path);
            } else if kind.is_file() && path.extension().is_some_and(|x| x == "desktop") {
                let Ok(text) = fs::read_to_string(&path) else { continue };
                let mut changed = false;
                let new: Vec<String> = text
                    .lines()
                    .map(|l| match ours(l, &prefixes_text) {
                        Some(better) => {
                            changed = true;
                            better
                        }
                        None => l.to_string(),
                    })
                    .collect();
                if changed {
                    let tmp = path.with_extension("desktop.nisse-tmp");
                    fs::write(&tmp, new.join("\n") + "\n")?;
                    fs::set_permissions(&tmp, fs::metadata(&path)?.permissions())?;
                    fs::rename(&tmp, &path)?;
                    out.push(path);
                }
            }
        }
    }
    Ok(out)
}
