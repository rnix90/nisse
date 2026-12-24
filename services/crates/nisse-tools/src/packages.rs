// SPDX-License-Identifier: GPL-2.0-or-later
//! Packages (N-603): search, install, remove, update. None is held: they are local, every dnf transaction gets its own snapshot
//! pair from the dnf hook (N-305), and an update goes through safe-apply (N-308: snapshot, health check, automatic rollback).

use nisse_mcp_core::{Guard, Runner, Tool};
use serde_json::{json, Value};

use crate::args::{list, ok, plain, strings, text};

pub fn tools() -> Vec<Box<dyn Tool>> {
    vec![Box::new(Search), Box::new(Install), Box::new(Remove), Box::new(Update)]
}

fn names(input: &Value) -> Result<Vec<String>, String> {
    let names = list(input, "names")?;
    if names.is_empty() {
        return Err("Name at least one package.".into());
    }
    for n in &names {
        if !plain(n) {
            return Err(format!("{n:?} is not a package name."));
        }
    }
    Ok(names)
}

fn names_schema(what: &str) -> Value {
    json!({
        "type": "object",
        "properties": { "names": { "type": "array", "items": { "type": "string" }, "description": what } },
        "required": ["names"]
    })
}

struct Search;
impl Tool for Search {
    fn name(&self) -> &'static str {
        "search_packages"
    }
    fn description(&self) -> &'static str {
        "Searches the package repositories by name and summary."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {"query": {"type": "string"}}, "required": ["query"]})
    }
    fn undo(&self) -> &'static str {
        "Nothing to undo: it only reads."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let query = text(input, "query")?;
        // no "--": the image's dnf5 refuses it (seen on a real machine), so a query that could be an option is refused instead
        if query.is_empty() || query.starts_with('-') {
            return Err(format!("{query:?} is not a search word."));
        }
        let out = ok("dnf search", run.run(&strings(&["dnf", "search", "--quiet", query]), None)?)?;
        // dnf5's result lines are indented, with a tab between the name and the summary: " htop.x86_64\tInteractive process
        // viewer"; the "Matched fields: ..." headings are not indented
        let packages: Vec<Value> = out
            .stdout
            .lines()
            .filter(|l| l.starts_with(' '))
            .filter_map(|l| {
                let (left, summary) = l.trim().split_once('\t')?;
                let name = left.rsplit_once('.').map(|(n, _)| n).unwrap_or(left);
                (!left.contains(' ')).then(|| json!({ "name": name, "summary": summary.trim() }))
            })
            .collect();
        Ok(json!({ "packages": packages }))
    }
}

struct Install;
impl Tool for Install {
    fn name(&self) -> &'static str {
        "install_packages"
    }
    fn description(&self) -> &'static str {
        "Installs packages with dnf. The change gets its own snapshot pair, so it can be undone under Undo System Changes in Settings."
    }
    fn schema(&self) -> Value {
        names_schema("Package names, as dnf knows them.")
    }
    fn undo(&self) -> &'static str {
        "Undo System Changes in Settings (the dnf transaction's snapshot pair), or remove_packages."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let names = names(input)?;
        let mut argv = strings(&["sudo", "dnf", "install", "-y"]);
        argv.extend(names.iter().cloned());
        ok("dnf install", run.run(&argv, None)?)?;
        Ok(json!({ "installed": names }))
    }
}

struct Remove;
impl Tool for Remove {
    fn name(&self) -> &'static str {
        "remove_packages"
    }
    fn description(&self) -> &'static str {
        "Removes packages with dnf. The change gets its own snapshot pair, so it can be undone under Undo System Changes in Settings."
    }
    fn schema(&self) -> Value {
        names_schema("Package names to remove.")
    }
    fn undo(&self) -> &'static str {
        "Undo System Changes in Settings (the dnf transaction's snapshot pair), or install_packages."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let names = names(input)?;
        let mut argv = strings(&["sudo", "dnf", "remove", "-y"]);
        argv.extend(names.iter().cloned());
        ok("dnf remove", run.run(&argv, None)?)?;
        Ok(json!({ "removed": names }))
    }
}

struct Update;
impl Tool for Update {
    fn name(&self) -> &'static str {
        "update_packages"
    }
    fn description(&self) -> &'static str {
        "Updates the system through nisse's safe-apply: a snapshot first, then the update, then a health check after the next \
         restart, which undoes the update by itself if the system is not healthy."
    }
    fn schema(&self) -> Value {
        json!({"type": "object", "properties": {}})
    }
    fn undo(&self) -> &'static str {
        "Undone by itself when the health check after the restart fails; otherwise Undo System Changes in Settings."
    }
    fn guard(&self, _input: &Value) -> Guard {
        Guard::Free
    }
    fn call(&self, _input: &Value, run: &mut dyn Runner) -> Result<Value, String> {
        let out = ok("nisse-apply-updates", run.run(&strings(&["sudo", "nisse-apply-updates", "run"]), None)?)?;
        Ok(json!({
            "said": out.stdout.trim(),
            "note": "The update is in place and waits for its health check: it is verified after the next restart."
        }))
    }
}
