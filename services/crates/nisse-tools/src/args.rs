// SPDX-License-Identifier: GPL-2.0-or-later
//! Reading and checking a tool's arguments, and turning a failed command into a sentence.

use nisse_mcp_core::Output;
use serde_json::Value;

/// A required string argument.
pub fn text<'a>(input: &'a Value, key: &str) -> Result<&'a str, String> {
    input[key].as_str().ok_or_else(|| format!("The argument {key} is missing."))
}

/// A required list of strings.
pub fn list(input: &Value, key: &str) -> Result<Vec<String>, String> {
    let items = input[key].as_array().ok_or_else(|| format!("The argument {key} must be a list."))?;
    items
        .iter()
        .map(|v| v.as_str().map(str::to_string).ok_or_else(|| format!("Every item of {key} must be text.")))
        .collect()
}

/// A word a command can take as one argument and never as an option: letters, digits and . _ + - @ : , not starting with -
/// or ., and no path separators.
pub fn plain(word: &str) -> bool {
    !word.is_empty()
        && !word.starts_with('-')
        && !word.starts_with('.')
        && word.chars().all(|c| c.is_ascii_alphanumeric() || "._+-@:".contains(c))
}

/// Ok with the output when the command succeeded, else a sentence with what it said.
pub fn ok(what: &str, out: Output) -> Result<Output, String> {
    if out.status == 0 {
        return Ok(out);
    }
    let said = if out.stderr.trim().is_empty() { out.stdout.trim() } else { out.stderr.trim() };
    Err(format!("{what} failed (exit {}): {}", out.status, last_lines(said, 6)))
}

pub fn last_lines(text: &str, n: usize) -> String {
    let lines: Vec<&str> = text.lines().collect();
    lines[lines.len().saturating_sub(n)..].join("\n")
}

pub fn strings(items: &[&str]) -> Vec<String> {
    items.iter().map(|s| s.to_string()).collect()
}
