// SPDX-License-Identifier: GPL-2.0-or-later
//! Dolphin's Places (and the file dialog's sidebar) read `user-places.xbel`. nisse adds one line for This PC and one per drive, each with an ID that starts with
//! `nisse-`, and takes them out again by that ID. It edits the file only as text, leaves every other line as it was, and never makes the file: Dolphin does that,
//! with its own defaults, the first time it runs.

use std::fs;
use std::io;
use std::path::Path;

use crate::{write_atomic, Plan};

#[derive(Debug, PartialEq, Eq)]
pub enum Done {
    Written,
    /// There is no file yet: nothing was written (the This PC folder still works).
    NoPlacesFileYet,
}

fn escape(s: &str) -> String {
    s.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;").replace('"', "&quot;")
}

fn url(path: &Path) -> String {
    let mut out = String::from("file://");
    for b in path.to_string_lossy().bytes() {
        match b {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' | b'/' => out.push(b as char),
            _ => out.push_str(&format!("%{b:02X}")),
        }
    }
    escape(&out)
}

fn block(id: &str, title: &str, target: &Path, icon: &str) -> String {
    format!(
        " <bookmark href=\"{}\">\n  <title>{}</title>\n  <info>\n   <metadata owner=\"http://freedesktop.org\">\n    <bookmark:icon name=\"{}\"/>\n   </metadata>\n   <metadata owner=\"http://www.kde.org\">\n    <ID>{}</ID>\n    <isSystemItem>false</isSystemItem>\n   </metadata>\n  </info>\n </bookmark>\n",
        url(target),
        escape(title),
        icon,
        escape(id)
    )
}

/// The file's lines without any block nisse made.
fn without_ours(text: &str) -> String {
    let mut out = String::new();
    let mut held = String::new();
    let mut inside = false;
    for line in text.split_inclusive('\n') {
        if !inside && line.trim_start().starts_with("<bookmark ") && !line.contains("</bookmark>") {
            inside = true;
            held.clear();
        }
        if inside {
            held.push_str(line);
            if line.contains("</bookmark>") {
                inside = false;
                if !held.contains("<ID>nisse-") {
                    out.push_str(&held);
                }
            }
        } else {
            out.push_str(line);
        }
    }
    if inside {
        out.push_str(&held); // an unfinished block is not ours to judge: keep it
    }
    out
}

fn looks_like_places(text: &str) -> bool {
    text.contains("<xbel") && text.trim_end().ends_with("</xbel>")
}

/// Puts This PC and the drives of `plan` into the file (after taking out what an earlier run put there).
pub fn write(file: &Path, plan: &Plan, this_pc: &Path) -> io::Result<Done> {
    let Ok(text) = fs::read_to_string(file) else {
        return Ok(Done::NoPlacesFileYet);
    };
    if !looks_like_places(&text) {
        return Err(io::Error::new(io::ErrorKind::InvalidData, format!("{} is not a places file", file.display())));
    }
    let clean = without_ours(&text);
    let cut = clean.rfind("</xbel>").ok_or_else(|| io::Error::new(io::ErrorKind::InvalidData, "no end of the places file"))?;
    let mut ours = block("nisse-this-pc", "This PC", this_pc, "computer");
    for e in &plan.entries {
        ours.push_str(&block(&format!("nisse-drive-{}", e.letter), &e.title, &e.target, if e.network { "network-server" } else if e.removable { "drive-removable-media" } else { "drive-harddisk" }));
    }
    let out = format!("{}{}{}", &clean[..cut], ours, &clean[cut..]);
    write_atomic(file, out.as_bytes())?;
    Ok(Done::Written)
}

/// Takes nisse's lines out; the file is then as it was. No file, or none of ours, is fine.
pub fn remove(file: &Path) -> io::Result<()> {
    let Ok(text) = fs::read_to_string(file) else {
        return Ok(());
    };
    if !looks_like_places(&text) || !text.contains("<ID>nisse-") {
        return Ok(());
    }
    write_atomic(file, without_ours(&text).as_bytes())
}
