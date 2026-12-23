// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-shell-mode: which shell this computer runs (N-940). Commands:
//!   status                         the shell in force and why
//!   apply                          switch the shell now if it is not the right one
//!   set ai|traditional             the person's own AI Native preference (then applies it)
//!   system ai-native|traditional|handheld   the install's answer (written by the install choice; does not restart anything)
//!   system-status                  the install's answer
//!   watch                          re-apply when the screen changes (the user unit runs this)
use nisse_shellmode::{apply, decide, screen_width, Base, Paths, Shell};
use std::process::ExitCode;
use std::time::Duration;

fn shell_name(s: Shell) -> &'static str {
    match s {
        Shell::AiNative => "ai-native",
        Shell::Traditional => "traditional",
        Shell::Handheld => "handheld",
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
        ["set", which @ ("ai" | "traditional")] => {
            if let Err(e) = paths.set_user_preference(*which == "ai") {
                eprintln!("nisse-shell-mode: {e}");
                return ExitCode::FAILURE;
            }
            let a = apply(&paths);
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
        ["watch"] => loop {
            // a screen that cannot be read leaves the shell as it is: a probe failure must never flip a running session
            if screen_width(&paths).is_some() {
                apply(&paths);
            }
            std::thread::sleep(Duration::from_secs(5));
        },
        _ => {
            eprintln!("usage: nisse-shell-mode status | apply | set ai|traditional | system ai-native|traditional|handheld | system-status | watch");
            ExitCode::from(2)
        }
    }
}
