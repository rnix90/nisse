// SPDX-License-Identifier: GPL-2.0-or-later
//! `nisse-win-run FILE...`: what a double-click on a Windows program starts (N-927c). `nisse-win-run --in FOLDER -- ARGS...` is what the program's menu entries start (N-927k), and `nisse-win-run --app NAME [LINK]` is a program that came as a package (N-927m). It asks nothing; a problem is said in one sentence, on the standard error and as
//! a desktop notice (a double-click has no terminal).
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use nisse_prefix::Store;
use nisse_winrun::{local_proposer_from, ClaudeProposer, KdialogConsent, Launcher};

fn tell(title: &str, message: &str) {
    eprintln!("nisse-win-run: {message}");
    let _ = Command::new("notify-send")
        .args(nisse_winrun::notice_args(title, message))
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();
}

/// Whether a program is on the path (a cloud AI is only offered when its command is there).
fn on_path(name: &str) -> bool {
    std::env::var_os("PATH").is_some_and(|p| std::env::split_paths(&p).any(|d| d.join(name).is_file()))
}

/// The doctor's models (N-927i): the Local Model of `backends.toml` first, and the Claude CLI as the cloud AI, which is only ever reached after the person's yes.
fn with_models(launcher: Launcher) -> Launcher {
    let mut launcher = launcher;
    if let Some(local) = local_proposer_from(&nisse_config::default_config_path(), Path::new(nisse_config::SYSTEM_CONFIG)) {
        launcher = launcher.with_local_proposer(Box::new(local));
    }
    if on_path("claude") {
        launcher = launcher.with_cloud_proposer(Box::new(ClaudeProposer::new())).with_consent(Box::new(KdialogConsent::new()));
    }
    launcher
}

/// Where a person's menu entries and desktop icons are.
fn entry_folders() -> Vec<PathBuf> {
    let home = std::env::var_os("HOME").map(PathBuf::from).unwrap_or_default();
    let data = std::env::var_os("XDG_DATA_HOME").filter(|v| !v.is_empty()).map(PathBuf::from).unwrap_or_else(|| home.join(".local/share"));
    let desktop = Command::new("xdg-user-dir").arg("DESKTOP").output().ok().map(|o| PathBuf::from(String::from_utf8_lossy(&o.stdout).trim())).filter(|d| d.is_absolute() && *d != home);
    [Some(data.join("applications")), desktop].into_iter().flatten().collect()
}

/// The entries Wine wrote in the meantime call nisse from now on.
fn adopt_entries(launcher: &Launcher) {
    for folder in entry_folders() {
        if let Err(e) = nisse_winrun::menu::adopt(&folder, &launcher.store().folders()) {
            eprintln!("nisse-win-run: the menu entries could not be changed: {e}");
        }
    }
}

fn main() {
    let args: Vec<std::ffi::OsString> = std::env::args_os().skip(1).collect();
    if args.first().is_some_and(|a| a == "--in") {
        let (Some(folder), Some(dashes)) = (args.get(1), args.get(2)) else {
            eprintln!("usage: nisse-win-run --in FOLDER -- ARGS...");
            std::process::exit(2);
        };
        if dashes != "--" {
            eprintln!("usage: nisse-win-run --in FOLDER -- ARGS...");
            std::process::exit(2);
        }
        let launcher = Launcher::new(Store::in_home());
        let done = launcher.run_in(&folder.to_string_lossy(), &args[3..]);
        adopt_entries(&launcher);
        match done {
            // how it ended is the program's own business: it was used
            Ok(out) => std::process::exit(out.exit_code.unwrap_or(1)),
            Err(e) => {
                tell("Windows Program", &e.to_string());
                std::process::exit(1);
            }
        }
    }
    if args.first().is_some_and(|a| a == "--app") {
        let Some(name) = args.get(1) else {
            eprintln!("usage: nisse-win-run --app NAME [LINK]");
            std::process::exit(2);
        };
        // a menu entry started without a link has nothing in its place, or an empty word
        let rest: Vec<std::ffi::OsString> = args[2..].iter().filter(|a| !a.is_empty()).cloned().collect();
        match Launcher::new(Store::in_home()).run_app(&name.to_string_lossy(), &rest) {
            Ok(out) => std::process::exit(out.exit_code.unwrap_or(1)),
            Err(e) => {
                tell("Windows Program", &e.to_string());
                std::process::exit(1);
            }
        }
    }
    let files: Vec<PathBuf> = args.into_iter().map(PathBuf::from).collect();
    if files.is_empty() {
        eprintln!("usage: nisse-win-run FILE...");
        std::process::exit(2);
    }
    let launcher = with_models(Launcher::new(Store::in_home()));
    let mut failed = false;
    adopt_entries(&launcher);
    for file in files {
        match launcher.run(&file) {
            Ok(out) if !out.ok => {
                // the program ended with an error: the doctor (N-927e) reads the log; a protection that explains it is said plainly
                match out.notice {
                    Some(notice) => tell("May Not Work Here", &notice),
                    None => tell("Windows Program Stopped", &launcher.failure_notice(&file)),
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
    adopt_entries(&launcher);
    std::process::exit(if failed { 1 } else { 0 });
}
