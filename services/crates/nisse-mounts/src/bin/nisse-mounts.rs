// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-mounts: network drives (N-901q part 2, N-929).
//!   nisse-mounts list                      the drives as JSON (no secret in it), with whether each is mounted now
//!   nisse-mounts add --kind smb|nfs --server S --share X [--name N] [--letter L] [--read-only] [--username U --password-stdin]
//!                                          adds a drive; the password is read from standard input, never from the command line
//!   nisse-mounts remove NAME               takes a drive away (its files and units; whatever is on the server is not touched)
//!   nisse-mounts apply                     makes the units again from the mount files (after an import)
//!   nisse-mounts export                    every drive with its login as JSON, for an answers file (root; nisse-transfer encrypts it)
//!   nisse-mounts import [--uid U --gid G]  makes the drives of an export (JSON on standard input) for that person (default: whoever runs it)
//! Changing anything needs root: a person's own run asks for the password through pkexec. NISSE_MOUNTS_ROOT points the files at a scratch folder (tests); with it
//! set nothing is mounted, no systemctl is called and nothing is escalated.
use std::io::{Read, Write};
use std::path::PathBuf;
use std::process::{Command, ExitCode, Stdio};

use nisse_mounts::{Exported, Kind, Mount, Mounts, NewMount};

const USAGE: &str = "usage: nisse-mounts list | add --kind smb|nfs --server S --share X [--name N] [--letter L] [--read-only] [--username U --password-stdin] | remove NAME | apply | export | import [--uid U --gid G]";

extern "C" {
    fn geteuid() -> u32;
}

fn fail(text: &str) -> ExitCode {
    eprintln!("nisse-mounts: {text}");
    ExitCode::from(1)
}

fn is_root() -> bool {
    // SAFETY: geteuid has no preconditions
    unsafe { geteuid() == 0 }
}

/// The group of a user, from /etc/passwd.
fn gid_of(uid: u32) -> u32 {
    let passwd = std::fs::read_to_string("/etc/passwd").unwrap_or_default();
    passwd
        .lines()
        .filter_map(|l| {
            let f: Vec<&str> = l.split(':').collect();
            (f.len() > 3 && f[2].parse() == Ok(uid)).then(|| f[3].parse().ok()).flatten()
        })
        .next()
        .unwrap_or(uid)
}

/// Whose files the drive's files look like: the person who asked (pkexec and sudo say who that is), else this user.
fn owner() -> u32 {
    ["PKEXEC_UID", "SUDO_UID"].iter().find_map(|k| std::env::var(k).ok().and_then(|v| v.parse().ok())).unwrap_or_else(|| {
        // SAFETY: geteuid has no preconditions
        unsafe { geteuid() }
    })
}

fn systemctl(args: &[&str]) {
    let _ = Command::new("systemctl").args(args).stdout(Stdio::null()).status();
}

fn audit(line: &str) {
    let _ = Command::new("logger").args(["-t", "nisse-mounts", line]).status();
}

/// Whether the drive is mounted right now: the automount is always there, the real file system only after first use.
fn connected(m: &Mount) -> bool {
    let want = m.mount_point();
    std::fs::read_to_string("/proc/self/mountinfo")
        .map(|t| {
            t.lines().any(|l| {
                let f: Vec<&str> = l.split(' ').collect();
                let at = f.iter().position(|x| *x == "-").unwrap_or(0);
                f.get(4).map(|p| PathBuf::from(p.replace("\\040", " "))) == Some(want.clone()) && f.get(at + 1).is_some_and(|t| *t == "cifs" || t.starts_with("nfs"))
            })
        })
        .unwrap_or(false)
}

fn root_dir() -> (PathBuf, bool) {
    match std::env::var("NISSE_MOUNTS_ROOT") {
        Ok(r) if !r.is_empty() => (PathBuf::from(r), false),
        _ => (PathBuf::from("/"), true),
    }
}

/// Runs this same command as root through pkexec, passing standard input on.
fn escalate(args: &[String], stdin: Option<String>) -> ExitCode {
    let me = std::env::current_exe().map(|p| p.to_string_lossy().into_owned()).unwrap_or_else(|_| "nisse-mounts".into());
    let mut child = match Command::new("pkexec").arg(&me).args(args).stdin(if stdin.is_some() { Stdio::piped() } else { Stdio::null() }).spawn() {
        Ok(c) => c,
        Err(e) => return fail(&format!("could not ask for the password: {e}")),
    };
    if let (Some(text), Some(mut pipe)) = (stdin, child.stdin.take()) {
        let _ = pipe.write_all(text.as_bytes());
    }
    match child.wait() {
        Ok(s) if s.success() => ExitCode::SUCCESS,
        Ok(s) if matches!(s.code(), Some(126) | Some(127)) => fail("the password was not given, so nothing was changed."),
        Ok(_) => ExitCode::from(1),
        Err(e) => fail(&e.to_string()),
    }
}

fn flag<'a>(args: &'a [String], name: &str) -> Option<&'a str> {
    args.iter().position(|a| a == name).and_then(|i| args.get(i + 1)).map(String::as_str)
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let (root, real) = root_dir();
    let mounts = Mounts::at(&root);
    match args.first().map(String::as_str) {
        Some("list") => {
            let list: Vec<serde_json::Value> = mounts
                .list()
                .into_iter()
                .map(|m| {
                    serde_json::json!({
                        "name": m.name, "kind": m.kind, "server": m.server, "share": m.share, "mount_point": m.mount_point(),
                        "letter": m.letter.map(|c| c.to_string()), "read_only": m.read_only, "username": m.username,
                        "connected": real && connected(&m),
                    })
                })
                .collect();
            println!("{}", serde_json::Value::Array(list));
            ExitCode::SUCCESS
        }
        Some("add") => {
            let kind = match flag(&args, "--kind") {
                Some("smb") => Kind::Smb,
                Some("nfs") => Kind::Nfs,
                _ => return fail("--kind is smb or nfs."),
            };
            let (Some(server), Some(share)) = (flag(&args, "--server"), flag(&args, "--share")) else { return fail("--server and --share are needed.") };
            let password_stdin = args.iter().any(|a| a == "--password-stdin");
            // the password is read here, before anything is escalated, and handed on the same way
            let mut password = None;
            if password_stdin {
                let mut text = String::new();
                if std::io::stdin().read_to_string(&mut text).is_err() {
                    return fail("could not read the password.");
                }
                password = Some(text.trim_end_matches(['\n', '\r']).to_string());
            }
            if real && !is_root() {
                return escalate(&args, password.map(|p| format!("{p}\n")));
            }
            let new = NewMount {
                kind,
                server: server.into(),
                share: share.into(),
                name: flag(&args, "--name").map(String::from),
                letter: flag(&args, "--letter").and_then(|l| l.chars().next()),
                read_only: args.iter().any(|a| a == "--read-only"),
                username: flag(&args, "--username").map(String::from),
                password,
                uid: owner(),
                gid: gid_of(owner()),
            };
            match mounts.add(new) {
                Ok(m) => {
                    if real {
                        let _ = std::fs::create_dir_all(m.mount_point());
                        systemctl(&["daemon-reload"]);
                        systemctl(&["enable", "--now", &m.automount_unit()]);
                        audit(&format!("added network drive {} ({:?} {}/{})", m.name, m.kind, m.server, m.share));
                    }
                    println!("{}", serde_json::json!({"name": m.name, "letter": m.letter.map(|c| c.to_string()), "mount_point": m.mount_point()}));
                    ExitCode::SUCCESS
                }
                Err(e) => fail(&e.to_string()),
            }
        }
        Some("remove") => {
            let Some(name) = args.get(1) else { return fail(USAGE) };
            if real && !is_root() {
                return escalate(&args, None);
            }
            if real {
                systemctl(&["disable", "--now", &format!("mnt-nisse-{name}.automount")]);
                systemctl(&["stop", &format!("mnt-nisse-{name}.mount")]);
            }
            match mounts.remove(name) {
                Ok(m) => {
                    if real {
                        systemctl(&["daemon-reload"]);
                        audit(&format!("removed network drive {}", m.name));
                    }
                    println!("{} was removed.", m.name);
                    ExitCode::SUCCESS
                }
                Err(e) => fail(&e.to_string()),
            }
        }
        Some("apply") => {
            if real && !is_root() {
                return escalate(&args, None);
            }
            match mounts.apply() {
                Ok(all) => {
                    if real {
                        systemctl(&["daemon-reload"]);
                        for m in &all {
                            let _ = std::fs::create_dir_all(m.mount_point());
                            systemctl(&["enable", "--now", &m.automount_unit()]);
                        }
                    }
                    println!("{} network drives are set up.", all.len());
                    ExitCode::SUCCESS
                }
                Err(e) => fail(&e.to_string()),
            }
        }
        Some("export") => {
            if real && !is_root() {
                return escalate(&args, None);
            }
            match mounts.export() {
                Ok(all) => {
                    println!("{}", serde_json::to_string(&all).unwrap_or_else(|_| "[]".into()));
                    ExitCode::SUCCESS
                }
                Err(e) => fail(&e.to_string()),
            }
        }
        Some("import") => {
            let mut text = String::new();
            if std::io::stdin().read_to_string(&mut text).is_err() {
                return fail("could not read the drives.");
            }
            if real && !is_root() {
                return escalate(&args, Some(text));
            }
            let items: Vec<Exported> = match serde_json::from_str(&text) {
                Ok(v) => v,
                Err(e) => return fail(&format!("that is not a list of drives: {e}")),
            };
            let uid = flag(&args, "--uid").and_then(|v| v.parse().ok()).unwrap_or_else(owner);
            let gid = flag(&args, "--gid").and_then(|v| v.parse().ok()).unwrap_or_else(|| gid_of(uid));
            let report = mounts.import(items, uid, gid);
            if real {
                if let Ok(all) = mounts.apply() {
                    systemctl(&["daemon-reload"]);
                    for m in &all {
                        let _ = std::fs::create_dir_all(m.mount_point());
                        systemctl(&["enable", "--now", &m.automount_unit()]);
                    }
                }
                audit(&format!("imported network drives: {} made, {} already there, {} failed", report.imported.len(), report.skipped.len(), report.failed.len()));
            }
            println!(
                "{}",
                serde_json::json!({"imported": report.imported, "skipped": report.skipped, "failed": report.failed.iter().map(|(n, why)| serde_json::json!({"name": n, "why": why})).collect::<Vec<_>>()})
            );
            ExitCode::SUCCESS
        }
        _ => {
            eprintln!("{USAGE}");
            ExitCode::from(2)
        }
    }
}
