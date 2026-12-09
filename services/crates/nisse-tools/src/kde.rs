// SPDX-License-Identifier: GPL-2.0-or-later
//! KDE settings (N-608), through KDE's own config tools (structured, design 6.6). A change records the old value first, in the
//! person's state folder, so `restore_kde_setting` puts the last one back (and again for the one before). Free: they change
//! only the person's own settings and are undone that way.

use std::fs;
use std::io::Write as _;
use std::path::PathBuf;

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{ok, plain, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Get), Box::new(Set), Box::new(Restore)]
}

fn log_file() -> PathBuf {
    let base = std::env::var("XDG_STATE_HOME")
        .map(PathBuf::from)
        .unwrap_or_else(|_| PathBuf::from(std::env::var("HOME").unwrap_or_default()).join(".local/state"));
    base.join("nisse/kde-settings-undo.jsonl")
}

/// file, group, key from the input, checked: the file is a name in the config folder, never a path.
fn place(input: &Value) -> Result<(String, String, String), String> {
    let file = text(input, "file")?;
    if !plain(file) {
        return Err(format!("{file:?} is not a config file name (like kdeglobals or kwinrc)."));
    }
    let group = text(input, "group")?;
    let key = text(input, "key")?;
    if group.is_empty() || key.is_empty() {
        return Err("group and key must not be empty.".into());
    }
    Ok((file.into(), group.into(), key.into()))
}

fn read(run: &mut dyn Runner, file: &str, group: &str, key: &str) -> Result<String, String> {
    let out = ok("kreadconfig6", run.run(&strings(&["kreadconfig6", "--file", file, "--group", group, "--key", key]), None)?)?;
    Ok(out.stdout.trim_end_matches('\n').to_string())
}

fn write(run: &mut dyn Runner, file: &str, group: &str, key: &str, value: Option<&str>) -> Result<(), String> {
    let mut argv = strings(&["kwriteconfig6", "--file", file, "--group", group, "--key", key]);
    match value {
        Some(v) => argv.extend(["--".into(), v.to_string()]),
        None => argv.push("--delete".into()),
    }
    ok("kwriteconfig6", run.run(&argv, None)?)?;
    Ok(())
}

struct Get;
impl Tool for Get {
    fn name(&self) -> &'static str {
        "get_kde_setting"
    }
    fn description(&self) -> &'static str {
        "Reads one KDE setting: a config file (kdeglobals, kwinrc ...), a group and a key."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"file": {"type": "string"}, "group": {"type": "string"}, "key": {"type": "string"}}, "required": ["file", "group", "key"]})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let (file, group, key) = place(input)?;
        Ok(json!({ "value": read(run, &file, &group, &key)? }))
    }
}

struct Set;
impl Tool for Set {
    fn name(&self) -> &'static str {
        "set_kde_setting"
    }
    fn description(&self) -> &'static str {
        "Changes one KDE setting and remembers the old value, so restore_kde_setting can put it back. Some settings take \
         effect only after the program reloads them (for KWin, set reload to kwin)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {
            "file": {"type": "string"}, "group": {"type": "string"}, "key": {"type": "string"}, "value": {"type": "string"},
            "reload": {"type": "string", "enum": ["kwin"]}
        }, "required": ["file", "group", "key", "value"]})
    }
    fn undo(&self) -> &'static str {
        "restore_kde_setting puts back the value it had before."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let (file, group, key) = place(input)?;
        let value = text(input, "value")?;
        let old = read(run, &file, &group, &key)?;
        let path = log_file();
        if let Some(dir) = path.parent() {
            fs::create_dir_all(dir).map_err(|e| format!("Could not keep the old value: {e}."))?;
        }
        let record = json!({ "file": file, "group": group, "key": key, "old": old });
        let mut f = fs::OpenOptions::new()
            .create(true)
            .append(true)
            .open(&path)
            .map_err(|e| format!("Could not keep the old value: {e}."))?;
        writeln!(f, "{record}").map_err(|e| format!("Could not keep the old value: {e}."))?;
        write(run, &file, &group, &key, Some(value))?;
        if input["reload"].as_str() == Some("kwin") {
            let argv = strings(&["dbus-send", "--session", "--dest=org.kde.KWin", "--type=method_call", "/KWin", "org.kde.KWin.reconfigure"]);
            ok("KWin reconfigure", run.run(&argv, None)?)?;
        }
        Ok(json!({ "file": file, "group": group, "key": key, "old": old, "new": value }))
    }
}

struct Restore;
impl Tool for Restore {
    fn name(&self) -> &'static str {
        "restore_kde_setting"
    }
    fn description(&self) -> &'static str {
        "Puts back the KDE setting changed last by set_kde_setting (call again for the one before)."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "set_kde_setting with the value it had."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let path = log_file();
        let text = fs::read_to_string(&path).map_err(|_| "No KDE setting change is recorded.".to_string())?;
        let mut lines: Vec<&str> = text.lines().filter(|l| !l.trim().is_empty()).collect();
        let last = lines.pop().ok_or("No KDE setting change is recorded.")?;
        let r: Value = serde_json::from_str(last).map_err(|e| format!("The record is damaged: {e}."))?;
        let (file, group, key) = place(&r)?;
        let old = r["old"].as_str().unwrap_or("");
        write(run, &file, &group, &key, if old.is_empty() { None } else { Some(old) })?;
        let rest: String = lines.iter().map(|l| format!("{l}\n")).collect();
        fs::write(&path, rest).map_err(|e| format!("Restored, but the record could not be updated: {e}."))?;
        Ok(json!({ "file": file, "group": group, "key": key, "restored": old }))
    }
}
