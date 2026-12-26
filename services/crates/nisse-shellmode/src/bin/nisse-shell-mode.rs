// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-shell-mode: which shell this computer runs (N-940). Commands:
//!   status                         the shell in force and why
//!   apply                          switch the shell now if it is not the right one
//!   prepare                        write the right shell for the start that follows (Plasma's own unit runs this first; restarts nothing)
//!   set ai|traditional             the person's own AI Native preference (then applies it)
//!   system ai-native|traditional|handheld   the install's answer (written by the install choice; does not restart anything)
//!   system-status                  the install's answer
//!   restore                        back to the shipped desktop, whatever was changed (the recovery key runs this; Meta+Ctrl+Backspace)
//!   watch                          re-apply when the screen changes (the user unit runs this)
use nisse_shellmode::{apply, decide, follow, prepare, screen_width, tell_if_narrow, Base, Paths, Shell};
use nisse_shellmode::own_shell::OwnShell;
use std::process::{Command, ExitCode, Stdio};
use std::time::{Duration, Instant};

fn shell_name(s: Shell) -> &'static str {
    match s {
        Shell::AiNative => "ai-native",
        Shell::Traditional => "traditional",
        Shell::Handheld => "handheld",
    }
}

fn notice(title: &str, words: &str) {
    let _ = Command::new("notify-send").args(["--app-name", "nisse", "--icon", "nisse-assistant", title, words]).status();
}

/// Stays on the screen until the person closes it.
fn loud_notice(title: &str, words: &str) {
    let _ = Command::new("notify-send").args(["--app-name", "nisse", "--icon", "nisse-assistant", "--urgency", "critical", title, words]).status();
}

/// How long after nisse's setup window closed (or after the login, when there is none).
const AFTER_SETUP: Duration = Duration::from_secs(30);

fn setup_window_open() -> bool {
    Command::new("pgrep").args(["-u", &std::env::var("USER").unwrap_or_default(), "-x", "nisse-welcome"]).stdout(Stdio::null()).stderr(Stdio::null()).status().is_ok_and(|s| s.success())
}

/// Plasma's shell has started for certain this long after the watcher did.
const SETTLE: Duration = Duration::from_secs(20);

fn watch(paths: &Paths) -> ! {
    let started = Instant::now();
    let mut quiet_since = started;
    loop {
        let settle = || std::thread::sleep(SETTLE.saturating_sub(started.elapsed()));
        let width = follow(paths, settle);
        // Plasma's shell has to be there to show the notice, and it would lie over the buttons of nisse's own first window (the tour, the AI's setup). When that closes, the
        // private network's offer goes first (nisse-private-network-first)
        if setup_window_open() {
            quiet_since = Instant::now();
        }
        if started.elapsed() > SETTLE && quiet_since.elapsed() > AFTER_SETUP {
            tell_if_narrow(paths, width, false, loud_notice);
        }
        std::thread::sleep(Duration::from_secs(5));
    }
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let paths = Paths::from_env();
    match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
        ["status"] => {
            let choice = paths.effective_choice();
            let width = screen_width(&paths);
            let base = if choice.base == Base::Handheld { "handheld" } else { "traditional" };
            println!("shell {}", shell_name(decide(&choice, width)));
            println!("base {base}");
            println!("ai-native {}", if choice.ai_native { "on" } else { "off" });
            println!("width {}", width.map(|w| w.to_string()).unwrap_or_else(|| "unknown".to_string()));
            ExitCode::SUCCESS
        }
        ["apply"] => {
            let a = apply(&paths);
            println!("{}{}", shell_name(a.shell), if a.changed { " (switched)" } else { "" });
            ExitCode::SUCCESS
        }
        ["prepare"] => {
            prepare(&paths);
            ExitCode::SUCCESS
        }
        ["set", which @ ("ai" | "traditional")] => {
            if let Err(e) = paths.set_user_preference(*which == "ai") {
                eprintln!("nisse-shell-mode: {e}");
                return ExitCode::FAILURE;
            }
            let a = apply(&paths);
            tell_if_narrow(&paths, screen_width(&paths), true, loud_notice);
            println!("{}{}", shell_name(a.shell), if a.changed { " (switched)" } else { "" });
            ExitCode::SUCCESS
        }
        ["system", answer] => match paths.set_system_answer(answer) {
            Ok(()) => ExitCode::SUCCESS,
            Err(e) => {
                eprintln!("nisse-shell-mode: {e}");
                ExitCode::FAILURE
            }
        },
        ["system-status"] => {
            match paths.system_choice() {
                Some(c) if c.ai_native => println!("ai-native"),
                Some(c) if c.base == Base::Handheld => println!("handheld"),
                _ => println!("traditional"),
            }
            ExitCode::SUCCESS
        }
        ["restore"] => {
            let own = OwnShell::from_env();
            match own.restore() {
                Ok(true) => {
                    own.restart_plasma();
                    notice("The Shipped Desktop Is Back", "Your changes to the desktop were taken away. The AI can bring them back if you ask.");
                    println!("restored");
                }
                // nothing of theirs was in use: the key still starts a shell that hangs again
                Ok(false) => {
                    own.restart_plasma();
                    println!("restarted");
                }
                Err(e) => {
                    eprintln!("nisse-shell-mode: {e}");
                    return ExitCode::FAILURE;
                }
            }
            ExitCode::SUCCESS
        }
        ["watch"] => {
            let own = OwnShell::from_env();
            if own.set_aside_if_outdated() {
                std::thread::sleep(SETTLE);
                own.restart_plasma();
                notice("The Shipped Desktop Is Back", "nisse was updated, and your changes to the desktop were made for the earlier version. Ask for them again to have them on the new one.");
            }
            watch(&paths)
        }
        _ => {
            eprintln!("usage: nisse-shell-mode status | apply | prepare | set ai|traditional | system ai-native|traditional|handheld | system-status | restore | watch");
            ExitCode::from(2)
        }
    }
}
