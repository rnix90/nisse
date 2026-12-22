// SPDX-License-Identifier: GPL-2.0-or-later
//! `nisse-win-run FILE...`: what a double-click on a Windows program starts (N-927c). It asks nothing; a problem is said in one sentence, on the standard error and as
//! a desktop notice (a double-click has no terminal).
use std::path::PathBuf;
use std::process::{Command, Stdio};

use nisse_prefix::Store;
use nisse_winrun::Launcher;

fn tell(title: &str, message: &str) {
    eprintln!("nisse-win-run: {message}");
    let _ = Command::new("notify-send")
        .args(["--app-name=nisse", "--icon=nisse", title, message])
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();
}

fn main() {
    let files: Vec<PathBuf> = std::env::args_os().skip(1).map(PathBuf::from).collect();
    if files.is_empty() {
        eprintln!("usage: nisse-win-run FILE...");
        std::process::exit(2);
    }
    let launcher = Launcher::new(Store::in_home());
    let mut failed = false;
    for file in files {
        match launcher.run(&file) {
            Ok(out) if !out.ok => {
                // the program ended with an error: the doctor (N-927e) reads the log; a protection that explains it is said plainly
                match out.notice {
                    Some(notice) => tell("May Not Work Here", &notice),
                    None => tell("Windows Program Stopped", nisse_winrun::GENERAL_FAILURE_NOTICE),
                }
                failed = true;
            }
            Ok(_) => {}
            Err(e) => {
                let title = match &e {
                    nisse_winrun::LaunchError::CannotWork { title, .. } => title.clone(),
                    _ => "Windows Program".to_string(),
                };
                tell(&title, &e.to_string());
                failed = true;
            }
        }
    }
    std::process::exit(if failed { 1 } else { 0 });
}
