// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-experience: the Windows-like or Unix-like experience (N-925a).
//!   nisse-experience status            the experience this person has (their own choice, else the system's)
//!   nisse-experience set WORD          this person's own choice (no password)
//!   nisse-experience system WORD       the system's answer, for every person who has none of their own (root; the choices engine runs it)
//!   nisse-experience system-status     the system's answer (the engine compares it with what was chosen)
//!   nisse-experience apply             at login: record the experience and run the feature hooks

use std::process::ExitCode;

use nisse_experience::{Experience, Paths};

const USAGE: &str = "usage: nisse-experience status | set WORD | system WORD | system-status | apply";

fn fail(message: &str) -> ExitCode {
    eprintln!("{message}");
    ExitCode::from(2)
}

fn word(args: &[String]) -> Result<Experience, String> {
    match args {
        [w] => Experience::parse(w).ok_or_else(|| format!("nisse-experience: not an experience: {w}. The two are windows-like and unix-like.")),
        _ => Err(USAGE.to_string()),
    }
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let paths = Paths::from_env();
    let Some((command, rest)) = args.split_first() else {
        return fail(USAGE);
    };
    match command.as_str() {
        "status" if rest.is_empty() => {
            println!("{}", paths.effective().0.id());
            ExitCode::SUCCESS
        }
        "system-status" if rest.is_empty() => {
            println!("{}", paths.system_answer().unwrap_or(Experience::UnixLike).id());
            ExitCode::SUCCESS
        }
        "set" | "system" => match word(rest) {
            Ok(e) => {
                let done = if command == "set" { paths.set_user(e) } else { paths.set_system(e) };
                match done {
                    Ok(()) => ExitCode::SUCCESS,
                    Err(err) => {
                        eprintln!("nisse-experience: could not write the file: {err}");
                        ExitCode::from(1)
                    }
                }
            }
            Err(message) => fail(&message),
        },
        "apply" if rest.is_empty() => {
            let done = paths.apply();
            let n = done.ran.len();
            println!("{}: {} hook{} ran.", done.experience.id(), n, if n == 1 { "" } else { "s" });
            for (name, why) in &done.failed {
                eprintln!("nisse-experience: hook {name} failed: {why}");
            }
            if done.failed.is_empty() {
                ExitCode::SUCCESS
            } else {
                ExitCode::from(1)
            }
        }
        _ => fail(USAGE),
    }
}
