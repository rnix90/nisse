// SPDX-License-Identifier: GPL-2.0-or-later
//! Files (N-605) and the secret guard on them (N-616a). The guardrail follows where a path is (rulings):
//! - the person's home is not in the snapshots (N-312): writing over an existing file there, or deleting for good, is held;
//! - deleting goes to the trash by default, which can be brought back: free;
//! - /tmp and /var/tmp are scratch; system files are in the turn's snapshot pair (N-306): free;
//! - a secret (private SSH keys, ~/.gnupg, the KDE wallet, nisse's saved passwords, browser login stores) is held to read,
//!   copy, move or delete (Bert, 2026-12-09: "Guard secrets with an approval box").

use std::path::Path;

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{ok, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Read), Box::new(Write), Box::new(Move), Box::new(Delete)]
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum PathClass {
    Secret,
    Home,
    Scratch,
    System,
}

fn under(path: &str, dir: &str) -> bool {
    let dir = dir.trim_end_matches(['/', '\\']);
    !dir.is_empty() && (path == dir || path.starts_with(&format!("{dir}/")) || path.starts_with(&format!("{dir}\\")))
}

/// The path as the machine will reach it (Milestone 2 review): a relative path is read from the folder the tool runs in
/// (the person's home, for the MCP server), and a link is followed, so a link to ~/.ssh is judged as ~/.ssh. The parts are
/// taken in the kernel's order (review N-812d): each part that exists is made real before the next, so a `..` after a link
/// leaves the link's target, not the link. The part of the path that does not exist yet is kept as written. A colon makes
/// no path absolute (it did, and such a path was never looked at).
pub fn real(path: &str) -> String {
    let path = path.trim();
    let abs = if path.starts_with('/') {
        path.to_string()
    } else {
        match std::env::current_dir() {
            Ok(cwd) => format!("{}/{}", cwd.display(), path),
            Err(_) => return path.to_string(),
        }
    };
    let mut at = String::from("/");
    for part in abs.split('/') {
        match part {
            "" | "." => {}
            ".." => {
                // `at` is real wherever it exists, so its parent is where the kernel goes
                match at.trim_end_matches('/').rfind('/') {
                    Some(0) | None => at = "/".to_string(),
                    Some(i) => at.truncate(i),
                }
            }
            name => {
                let next = format!("{}/{}", at.trim_end_matches('/'), name);
                at = match std::fs::canonicalize(&next) {
                    Ok(found) => found.to_string_lossy().to_string(),
                    Err(_) => next,
                };
            }
        }
    }
    at
}

/// Where a path is, for the guardrail.
pub fn classify(path: &str, home: &str) -> PathClass {
    let path = real(path);
    let home = &real(home);
    let file = path.rsplit(['/', '\\']).next().unwrap_or("");
    let in_home = |rel: &str| under(&path, &format!("{home}/{rel}"));
    // a glob over the key folder, or the folder itself (tar, cp -r, zip), reaches the keys
    let ssh_dir = path == format!("{home}/.ssh") || (in_home(".ssh") && file.contains(['*', '?', '[']));
    let secret = ssh_dir
        || (in_home(".ssh") && file.starts_with("id_") && !file.ends_with(".pub"))
        || in_home(".gnupg")
        || in_home(".local/share/kwalletd")
        || under(&path, "/var/lib/nisse-screen/passwords")
        || ((in_home(".config/chromium") || in_home(".config/google-chrome"))
            && ["Login Data", "Login Data-journal", "Cookies"].contains(&file))
        || (in_home(".mozilla/firefox") && ["logins.json", "key4.db", "cookies.sqlite"].contains(&file));
    if secret {
        PathClass::Secret
    } else if !home.is_empty() && under(&path, home) {
        PathClass::Home
    } else if under(&path, "/tmp") || under(&path, "/var/tmp") {
        PathClass::Scratch
    } else {
        PathClass::System
    }
}

fn home() -> String {
    std::env::var("HOME").unwrap_or_default()
}

/// nisse's state (the kill switch, the settings, the jobs) and the person's own units: read again later by nisse or systemd, so a
/// change to them is the person's to make (review N-812d; the guard holds the shell and the built-in editors the same way).
fn nisse_state(path: &str, home: &str) -> bool {
    let path = real(path);
    let home = real(home);
    !home.is_empty()
        && [".config/nisse", ".local/state/nisse", ".config/systemd/user"].iter().any(|d| under(&path, &format!("{home}/{d}")))
}

fn state_hold(path: &str, what: &str) -> Guard {
    Guard::Held { class: "protected", reason: format!("would {what} {path}, which holds what only the person may change") }
}

fn secret_hold(path: &str, what: &str) -> Guard {
    Guard::Held { class: "secret", reason: format!("would {what} {path}, a secret") }
}

/// The guard of writing `path` when the home is `home`: held when it would replace an existing file in the home.
pub fn write_guard(path: &str, home: &str) -> Guard {
    if nisse_state(path, home) {
        return state_hold(path, "write");
    }
    match classify(path, home) {
        PathClass::Secret => secret_hold(path, "write"),
        PathClass::Home if Path::new(path).exists() => {
            Guard::Held { class: "overwrite", reason: format!("would replace {path}, which no snapshot keeps") }
        }
        _ => Guard::Free,
    }
}

struct Read;
impl Tool for Read {
    fn name(&self) -> &'static str {
        "read_file"
    }
    fn description(&self) -> &'static str {
        "Reads a text file (at most max_bytes, 1 MB by default). Reading a secret asks the person first."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"path": {"type": "string"}, "max_bytes": {"type": "integer"}}, "required": ["path"]})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, input: &Value) -> Guard {
        let path = input["path"].as_str().unwrap_or("");
        match classify(path, &home()) {
            PathClass::Secret => secret_hold(path, "read"),
            _ => Guard::Free,
        }
    }
    fn call(&self, input: &Value, _run: &mut dyn Runner) -> Result<Value, String> {
        let path = text(input, "path")?;
        let max = input["max_bytes"].as_u64().unwrap_or(1 << 20) as usize;
        // review N-812d: a device never ends (/dev/zero filled the memory) and a pipe waits for a writer (the server hung): only
        // a regular file is read, and no more of it than is returned
        let meta = std::fs::metadata(path).map_err(|e| format!("Could not read {path}: {e}."))?;
        if !meta.is_file() {
            return Err(format!("{path} is not a regular file, so it was not read."));
        }
        let file = std::fs::File::open(path).map_err(|e| format!("Could not read {path}: {e}."))?;
        let mut bytes = Vec::new();
        use std::io::Read as _;
        file.take(max as u64 + 1).read_to_end(&mut bytes).map_err(|e| format!("Could not read {path}: {e}."))?;
        let cut = bytes.len() > max;
        Ok(json!({ "path": path, "text": String::from_utf8_lossy(&bytes[..bytes.len().min(max)]), "cut_off": cut }))
    }
}

struct Write;
impl Tool for Write {
    fn name(&self) -> &'static str {
        "write_file"
    }
    fn description(&self) -> &'static str {
        "Writes a text file. Replacing an existing file in the home asks the person first (no snapshot keeps it). With \
         as_root it writes a system file through sudo."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"path": {"type": "string"}, "content": {"type": "string"}, "as_root": {"type": "boolean"}}, "required": ["path", "content"]})
    }
    fn undo(&self) -> &'static str {
        "A system file: Undo System Changes in Settings (the turn's snapshot). A new file in the home: delete it."
    }
    fn guard(&self, input: &Value) -> Guard {
        write_guard(input["path"].as_str().unwrap_or(""), &home())
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let path = text(input, "path")?;
        let content = text(input, "content")?;
        if input["as_root"].as_bool() == Some(true) {
            ok("sudo tee", run.run(&strings(&["sudo", "tee", "--", path]), Some(content.as_bytes()))?)?;
        } else {
            std::fs::write(path, content).map_err(|e| format!("Could not write {path}: {e}."))?;
        }
        Ok(json!({ "path": path, "bytes": content.len() }))
    }
}

struct Move;
impl Tool for Move {
    fn name(&self) -> &'static str {
        "move_path"
    }
    fn description(&self) -> &'static str {
        "Moves or renames a file or folder. Moving a secret, or onto an existing file in the home, asks the person first."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"from": {"type": "string"}, "to": {"type": "string"}}, "required": ["from", "to"]})
    }
    fn undo(&self) -> &'static str {
        "Move it back."
    }
    fn guard(&self, input: &Value) -> Guard {
        let from = input["from"].as_str().unwrap_or("");
        let to = input["to"].as_str().unwrap_or("");
        let h = home();
        if classify(from, &h) == PathClass::Secret {
            return secret_hold(from, "move");
        }
        if nisse_state(from, &h) {
            return state_hold(from, "move");
        }
        // review N-812d: out of the home it is as good as deleted (the scratch folders are emptied at every start, and deleting
        // there is free), so it is held as a delete is
        if classify(from, &h) == PathClass::Home && classify(to, &h) != PathClass::Home {
            return Guard::Held {
                class: "delete",
                reason: format!("would move {from} out of the home to {to}, where no snapshot or trash keeps it"),
            };
        }
        write_guard(to, &h)
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let from = text(input, "from")?;
        let to = text(input, "to")?;
        ok("mv", run.run(&strings(&["mv", "--no-target-directory", "--", from, to]), None)?)?;
        Ok(json!({ "from": from, "to": to }))
    }
}

struct Delete;
impl Tool for Delete {
    fn name(&self) -> &'static str {
        "delete_path"
    }
    fn description(&self) -> &'static str {
        "Moves a file or folder to the trash, where it can be brought back. With permanent it deletes for good, which asks \
         the person first unless it is scratch or a system file (the turn's snapshot keeps those)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"path": {"type": "string"}, "permanent": {"type": "boolean"}}, "required": ["path"]})
    }
    fn undo(&self) -> &'static str {
        "From the trash: restore it in Dolphin. Deleted for good: only a system file comes back, by Undo System Changes in Settings."
    }
    fn guard(&self, input: &Value) -> Guard {
        let path = input["path"].as_str().unwrap_or("");
        if nisse_state(path, &home()) {
            return state_hold(path, "delete");
        }
        match classify(path, &home()) {
            PathClass::Secret => secret_hold(path, "delete"),
            PathClass::Home if input["permanent"].as_bool() == Some(true) => {
                Guard::Held { class: "delete", reason: format!("would delete {path} for good; no snapshot keeps it") }
            }
            _ => Guard::Free,
        }
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let path = text(input, "path")?;
        if input["permanent"].as_bool() == Some(true) {
            ok("rm", run.run(&strings(&["rm", "-rf", "--", path]), None)?)?;
            Ok(json!({ "path": path, "deleted": "for good" }))
        } else {
            ok("gio trash", run.run(&strings(&["gio", "trash", "--", path]), None)?)?;
            Ok(json!({ "path": path, "deleted": "to the trash" }))
        }
    }
}
