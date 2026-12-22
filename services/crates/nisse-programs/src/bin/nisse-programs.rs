// SPDX-License-Identifier: GPL-2.0-or-later
//! nisse-programs: Installed Programs (N-925c).
//!   nisse-programs list            the programs a person can start, as JSON, with whether each can be removed and, if not, why
//!   nisse-programs remove ID       remove the program whose desktop file is ID (asks for a password through pkexec when it must)

use std::path::PathBuf;
use std::process::{Command, ExitCode};

use nisse_extras::catalog::Catalog;
use nisse_programs::{Extra, Scanner};

const USAGE: &str = "usage: nisse-programs list | remove ID";

fn extras() -> (Vec<Extra>, Vec<String>) {
    let dir = PathBuf::from(std::env::var("NISSE_EXTRAS_DIR").unwrap_or_else(|_| "/usr/share/nisse/extras.d".into()));
    let items = Catalog::load(&dir).map(|c| c.items().iter().map(|i| Extra { id: i.id.clone(), packages: i.packages.clone() }).collect()).unwrap_or_default();
    // what is ticked now: the choices engine's answer for the extras
    let selected = Command::new(std::env::var("NISSE_EXTRAS_BIN").unwrap_or_else(|_| "nisse-extras".into()))
        .arg("status")
        .output()
        .ok()
        .filter(|o| o.status.success())
        .map(|o| String::from_utf8_lossy(&o.stdout).trim().split(',').filter(|s| !s.is_empty()).map(String::from).collect())
        .unwrap_or_default();
    (items, selected)
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let (items, selected) = extras();
    let scanner = Scanner::real(items, selected);
    match args.iter().map(String::as_str).collect::<Vec<_>>().as_slice() {
        ["list"] => {
            println!("{}", scanner.json());
            ExitCode::SUCCESS
        }
        ["remove", id] => {
            let Some(program) = scanner.list().into_iter().find(|p| p.id == *id) else {
                eprintln!("nisse-programs: there is no program called {id}");
                return ExitCode::from(1);
            };
            let removal = match scanner.removal(&program) {
                Ok(r) => r,
                Err(why) => {
                    eprintln!("nisse-programs: {}", why.sentence());
                    return ExitCode::from(1);
                }
            };
            let mut argv = removal.argv();
            // SAFETY: geteuid has no preconditions
            if removal.needs_root() && unsafe { libc_geteuid() } != 0 {
                argv.insert(0, "pkexec".into());
            }
            let status = Command::new(&argv[0]).args(&argv[1..]).status();
            match status {
                Ok(s) if s.success() => {
                    println!("{} was removed.", program.name);
                    ExitCode::SUCCESS
                }
                Ok(_) => {
                    eprintln!("nisse-programs: {} was not removed.", program.name);
                    ExitCode::from(1)
                }
                Err(e) => {
                    eprintln!("nisse-programs: could not start {}: {e}", argv[0]);
                    ExitCode::from(1)
                }
            }
        }
        _ => {
            eprintln!("{USAGE}");
            ExitCode::from(2)
        }
    }
}

extern "C" {
    #[link_name = "geteuid"]
    fn libc_geteuid() -> u32;
}
