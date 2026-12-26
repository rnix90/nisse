// SPDX-License-Identifier: GPL-2.0-or-later
//! `nisse-win-run FILE...`: what a double-click on a Windows program starts (N-927c). It asks nothing; a problem is said in one sentence, on the standard error and as
//! a desktop notice (a double-click has no terminal).
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use nisse_prefix::Store;
use nisse_winrun::{local_proposer_from, ClaudeProposer, KdialogConsent, Launcher};

fn tell(title: &str, message: &str) {
    eprintln!("nisse-win-run: {message}");
    let _ = Command::new("notify-send")
        .args(["--app-name=nisse", "--icon=nisse-assistant", title, message])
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

fn main() {
    let files: Vec<PathBuf> = std::env::args_os().skip(1).map(PathBuf::from).collect();
    if files.is_empty() {
        eprintln!("usage: nisse-win-run FILE...");
        std::process::exit(2);
    }
    let launcher = with_models(Launcher::new(Store::in_home()));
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
