// SPDX-License-Identifier: GPL-2.0-or-later
//! `nisse-screen`: the screen service (`serve`, started by its socket) and the command line that asks it.

use std::io::Read;
use std::path::Path;
use std::process::ExitCode;

use nisse_screen::cli::{parse, Command};
use nisse_screen::eyes::Os;
use nisse_screen::handler::{Dirs, Service};
use nisse_screen::hands::{Device, Uinput};
use nisse_screen::keymap::KeyTable;
use nisse_screen::person::Evdev;
use nisse_screen::proto::{encode_line, ActKind, Op, Secret};
use nisse_screen::server::{call, identify, serve, systemd_listener, SOCKET};

fn run_service() -> std::io::Result<()> {
    // Standard error is the journal.
    let make = || {
        Service::new(
            Box::new(Os),
            Box::new(|| Uinput::new().map(|d| Box::new(d) as Box<dyn Device>)),
            Box::new(Evdev::system()),
            Dirs::system(),
            Box::new(|line| eprintln!("{line}")),
        )
    };
    serve(systemd_listener()?, Dirs::system(), make, identify, |line| {
        eprintln!("{line}")
    })
}

/// What the compositor of this session types with, for layout number `group`, on standard output.
fn key_table(group: u32) -> Result<(), String> {
    let out = std::process::Command::new("xkbcli")
        .args(["dump-keymap-wayland", "--raw"])
        .output()
        .map_err(|e| format!("The keyboard layout could not be read ({e})."))?;
    if !out.status.success() {
        return Err("The keyboard layout could not be read.".into());
    }
    let table = KeyTable::from_keymap(&String::from_utf8_lossy(&out.stdout), group)
        .map_err(|_| "The keyboard layout could not be read.".to_string())?;
    println!("{}", table.to_json());
    Ok(())
}

fn main() -> ExitCode {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let command = match parse(&args) {
        Ok(command) => command,
        Err(message) => {
            eprintln!("{message}");
            return ExitCode::from(2);
        }
    };
    match command {
        Command::KeyTable { group } => match key_table(group) {
            Ok(()) => ExitCode::SUCCESS,
            Err(error) => {
                eprintln!("{error}");
                ExitCode::FAILURE
            }
        },
        Command::Serve => match run_service() {
            Ok(()) => ExitCode::SUCCESS,
            Err(error) => {
                eprintln!("{error}");
                ExitCode::FAILURE
            }
        },
        Command::Send {
            mut op,
            text_from_stdin,
        } => {
            if text_from_stdin {
                let mut text = String::new();
                if std::io::stdin().read_to_string(&mut text).is_err() {
                    eprintln!("The text could not be read.");
                    return ExitCode::FAILURE;
                }
                // The newline a pipe adds is not part of the text; a Return is asked for as a key.
                if text.ends_with('\n') {
                    text.pop();
                }
                if let Op::Act(act) = &mut op {
                    act.text = Some(text);
                }
            }
            // a password act: the value comes from the person's wallet, by name, here, never from the line (N-706)
            if let Op::Act(act) = &mut op {
                if act.kind == ActKind::Password {
                    let name = act.name.clone().unwrap_or_default();
                    match nisse_secrets::lookup(&mut nisse_mcp_core::SystemRunner, &name) {
                        Ok(value) => act.secret = Some(Secret::new(String::from_utf8_lossy(&value).into_owned())),
                        Err(error) => {
                            eprintln!("{error}");
                            return ExitCode::FAILURE;
                        }
                    }
                }
            }
            send(op)
        }
    }
}

fn send(op: Op) -> ExitCode {
    match call(Path::new(SOCKET), op) {
        Ok(response) => {
            print!("{}", encode_line(&response));
            if response.ok {
                ExitCode::SUCCESS
            } else {
                ExitCode::FAILURE
            }
        }
        Err(error) => {
            eprintln!("The screen service cannot be reached ({error}).");
            ExitCode::FAILURE
        }
    }
}
