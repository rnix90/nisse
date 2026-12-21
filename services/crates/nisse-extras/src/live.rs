// SPDX-License-Identifier: GPL-2.0-or-later
//! What can be told about an install while it runs (ledger N-901l, docs/install-progress.md): dnf5's progress lines, whether anything is
//! moving, and the events a watcher of a running command gets.

use std::fs;

/// What a watcher is told while a command runs.
pub enum Event<'a> {
    /// One line the command printed (stdout or stderr).
    Line(&'a str),
    /// Once a second: the I/O of the command's process group so far (see `group_io`).
    Tick { activity: u64 },
}

/// The watcher's answer: go on, or stop the command (its whole process group) now.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Verdict {
    Continue,
    Cancel,
}

/// A size as dnf5 prints it: "16.5 KiB", "1.0 MiB", "53 MiB", "12 B", "1.0   B" (the unit last, spaces between allowed).
pub fn parse_size(text: &str) -> Option<u64> {
    let mut parts = text.split_whitespace();
    let number: f64 = parts.next()?.parse().ok()?;
    let unit = parts.next().unwrap_or("B");
    if parts.next().is_some() {
        return None;
    }
    let scale: f64 = match unit {
        "B" => 1.0,
        "KiB" => 1024.0,
        "MiB" => 1024.0 * 1024.0,
        "GiB" => 1024.0 * 1024.0 * 1024.0,
        "TiB" => 1024.0 * 1024.0 * 1024.0 * 1024.0,
        _ => return None,
    };
    Some((number * scale).round() as u64)
}

/// The lines of dnf5's output that say how far it is.
#[derive(Debug, PartialEq, Eq)]
pub enum DnfEvent {
    /// "Total size of inbound packages is X. Need to download Y.": the bytes still to fetch.
    Download { bytes: u64 },
    /// "[ n/N] name 100% | rate | size | time" while downloading: one package fetched.
    Package { n: u32, total: u32, bytes: u64 },
    /// "Running transaction": fetching is over, installing begins.
    Transaction,
    /// "[n/N] Installing name ..." (and Verify package files, Prepare transaction): a step of the install.
    Step { n: u32, total: u32 },
}

fn counter(line: &str) -> Option<(u32, u32, &str)> {
    let rest = line.trim_start().strip_prefix('[')?;
    let (inside, after) = rest.split_once(']')?;
    let (n, total) = inside.split_once('/')?;
    Some((n.trim().parse().ok()?, total.trim().parse().ok()?, after.trim_start()))
}

pub fn parse_dnf_line(line: &str) -> Option<DnfEvent> {
    let line = line.trim_end();
    if let Some(rest) = line.strip_prefix("Total size of inbound packages is ") {
        let need = rest.split_once("Need to download ")?.1.trim_end_matches('.');
        return Some(DnfEvent::Download { bytes: parse_size(need)? });
    }
    if line == "Running transaction" {
        return Some(DnfEvent::Transaction);
    }
    let (n, total, after) = counter(line)?;
    if after.starts_with("Total ") {
        return None;
    }
    // "name  100% | rate | size | time": the size is the third column
    let columns: Vec<&str> = after.split('|').map(str::trim).collect();
    let installing = ["Installing ", "Upgrading ", "Reinstalling ", "Verify package files", "Prepare transaction", "Removing ", "Erasing ", "Cleanup "]
        .iter()
        .any(|v| after.starts_with(v));
    if installing {
        return Some(DnfEvent::Step { n, total });
    }
    if columns.len() >= 3 && columns[0].ends_with('%') {
        return Some(DnfEvent::Package { n, total, bytes: parse_size(columns[2])? });
    }
    None
}

/// What one item shows while it is worked on.
#[derive(Debug, Clone, PartialEq)]
pub struct Live {
    pub phase: &'static str,
    pub total_bytes: Option<u64>,
    pub done_bytes: u64,
    pub step: Option<(u32, u32)>,
}

impl Live {
    pub fn new() -> Self {
        Live { phase: "working", total_bytes: None, done_bytes: 0, step: None }
    }

    /// Takes one line of a command's output; lines that are not dnf's progress change nothing.
    pub fn feed(&mut self, line: &str) {
        match parse_dnf_line(line) {
            Some(DnfEvent::Download { bytes }) => {
                self.total_bytes = Some(bytes);
                self.phase = if bytes == 0 { "installing" } else { "downloading" };
            }
            Some(DnfEvent::Package { n, total, bytes }) => {
                self.phase = "downloading";
                self.done_bytes += bytes;
                self.step = Some((n, total));
            }
            Some(DnfEvent::Transaction) => self.phase = "installing",
            Some(DnfEvent::Step { n, total }) => {
                self.phase = "installing";
                self.step = Some((n, total));
            }
            None => {}
        }
    }
}

impl Default for Live {
    fn default() -> Self {
        Self::new()
    }
}

/// When something last moved: the I/O counter of the running command's group grew by at least a kilobyte since the last look.
pub struct Movement {
    last: u64,
    /// Unix seconds of the last time it moved (the time it started until it first does).
    pub moved: u64,
}

impl Movement {
    pub fn new(now: u64) -> Self {
        Movement { last: 0, moved: now }
    }

    /// Something was printed: that is movement too.
    pub fn touch(&mut self, now: u64) {
        self.moved = now;
    }

    pub fn observe(&mut self, activity: u64, now: u64) {
        if activity >= self.last + 1024 {
            self.moved = now;
        }
        // a counter that went down is a command that ended: the next one counts from its own start
        self.last = activity;
    }
}

/// The bytes read and written (`rchar` plus `wchar` of /proc/PID/io) by the processes whose process group is `pgid`. 0 when there are none.
pub fn group_io(pgid: u32) -> u64 {
    let mut total = 0u64;
    let Ok(dir) = fs::read_dir("/proc") else { return 0 };
    for entry in dir.flatten() {
        let name = entry.file_name();
        let Some(pid) = name.to_str().filter(|n| n.bytes().all(|b| b.is_ascii_digit())) else { continue };
        let Ok(stat) = fs::read_to_string(format!("/proc/{pid}/stat")) else { continue };
        // "pid (comm) S ppid pgrp ...": comm may hold spaces and parentheses, so count from the last ')'
        let Some(after) = stat.rsplit_once(')').map(|(_, a)| a) else { continue };
        let mut fields = after.split_whitespace();
        let (_state, _ppid, pgrp) = (fields.next(), fields.next(), fields.next());
        if pgrp.and_then(|g| g.parse::<u32>().ok()) != Some(pgid) {
            continue;
        }
        let Ok(io) = fs::read_to_string(format!("/proc/{pid}/io")) else { continue };
        for line in io.lines() {
            if let Some(v) = line.strip_prefix("rchar: ").or_else(|| line.strip_prefix("wchar: ")) {
                total += v.trim().parse::<u64>().unwrap_or(0);
            }
        }
    }
    total
}
