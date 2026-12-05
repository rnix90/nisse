// SPDX-License-Identifier: GPL-2.0-or-later
//! `nisse-screen`: the screen service (`serve`, started by its socket) and the command line that asks it.

use std::io::{self, BufRead, IsTerminal, Read};
use std::path::Path;
use std::process::ExitCode;
use std::sync::OnceLock;

use nisse_screen::cli::{parse, Command};
use nisse_screen::eyes::Os;
use nisse_screen::handler::{Dirs, Service};
use nisse_screen::hands::{Device, Uinput};
use nisse_screen::keymap::KeyTable;
use nisse_screen::person::Evdev;
use nisse_screen::proto::{encode_line, Op, Secret};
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
        Command::SavePassword { name } => {
            eprintln!("The AI could read it and approve administrator actions.");
            match read_password() {
                Ok(value) => send(Op::PasswordSet { name, value }),
                Err(error) => {
                    eprintln!("The password could not be read ({error}).");
                    ExitCode::FAILURE
                }
            }
        }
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

/// The terminal as it was before the password prompt turned its echo off.
static BEFORE: OnceLock<libc::termios> = OnceLock::new();

extern "C" fn restore_and_leave(signal: libc::c_int) {
    // SAFETY: reading a value that is already set, tcsetattr and _exit are all safe in a signal handler.
    unsafe {
        if let Some(before) = BEFORE.get() {
            libc::tcsetattr(libc::STDIN_FILENO, libc::TCSAFLUSH, before);
        }
        libc::_exit(128 + signal);
    }
}

/// Ctrl+C at the prompt, or the terminal closing, must not leave the echo off.
fn echo_back_if_ended(before: libc::termios) {
    let _ = BEFORE.set(before);
    for signal in [libc::SIGINT, libc::SIGTERM, libc::SIGHUP, libc::SIGQUIT] {
        // SAFETY: the handler does only what a handler may.
        unsafe { libc::signal(signal, restore_and_leave as *const () as libc::sighandler_t) };
    }
}

/// From a terminal: asked for, and not shown as it is typed. Otherwise all of standard input, without the newline a
/// pipe adds.
fn read_password() -> io::Result<Secret> {
    let stdin = io::stdin();
    let mut value = String::new();
    if !stdin.is_terminal() {
        stdin.lock().read_to_string(&mut value)?;
    } else {
        // SAFETY: a termios is plain data, filled by tcgetattr before it is used.
        let mut settings: libc::termios = unsafe { std::mem::zeroed() };
        // SAFETY: standard input is open and `settings` is writable.
        if unsafe { libc::tcgetattr(libc::STDIN_FILENO, &mut settings) } != 0 {
            return Err(io::Error::last_os_error());
        }
        echo_back_if_ended(settings);
        let mut quiet = settings;
        quiet.c_lflag &= !libc::ECHO;
        // SAFETY: both settings are the terminal's own, one with the echo off.
        if unsafe { libc::tcsetattr(libc::STDIN_FILENO, libc::TCSAFLUSH, &quiet) } != 0 {
            return Err(io::Error::last_os_error());
        }
        eprint!("Password: ");
        let read = stdin.lock().read_line(&mut value);
        // SAFETY: as above; this puts back what was there.
        unsafe { libc::tcsetattr(libc::STDIN_FILENO, libc::TCSAFLUSH, &settings) };
        eprintln!();
        read?;
    }
    if value.ends_with('\n') {
        value.pop();
    }
    Ok(Secret::new(value))
}
