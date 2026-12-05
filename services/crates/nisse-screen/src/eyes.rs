// SPDX-License-Identifier: GPL-2.0-or-later
//! Seeing (design section 6): which session is on the screen, which keyboard layout it uses, and a picture of it, taken
//! by KDE's own screenshot tool as the screen's owner, or read from the graphics card if that fails.

use std::io::{self, Read};
use std::os::unix::fs::{MetadataExt, OpenOptionsExt, PermissionsExt};
use std::os::unix::process::CommandExt;
use std::path::Path;
use std::process::{Command, Stdio};

use crate::frame::{png_decode, Frame};
use crate::keymap::KeyTable;
use crate::policy::{Screen, ScreenKind};

const SETUP_USER: &str = "nisse-setup";
const MAX_SHOT: u64 = 64 * 1024 * 1024;
const SHOT_SECONDS: &str = "20";

/// A command to run, as the service's own user or as another with a clean environment.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Cmd {
    pub argv: Vec<String>,
    pub env: Vec<(String, String)>,
    pub as_uid: Option<u32>,
}

#[derive(Debug, Clone)]
pub struct Output {
    pub code: i32,
    pub stdout: String,
}

#[derive(Debug, Clone)]
pub struct Account {
    pub uid: u32,
    pub gid: u32,
    pub name: String,
    pub home: String,
}

/// The parts of the computer seeing needs; `Os` is the real one.
pub trait System {
    fn run(&self, cmd: &Cmd) -> io::Result<Output>;
    fn account(&self, uid: u32) -> Option<Account>;
    /// The picture on the graphics card, read directly.
    fn raw_capture(&self) -> Result<Frame, String>;
}

pub struct Os;

impl System for Os {
    fn run(&self, cmd: &Cmd) -> io::Result<Output> {
        let (program, args) = cmd.argv.split_first().ok_or_else(|| io::Error::other("no command"))?;
        let mut command = Command::new(program);
        command.args(args).stdin(Stdio::null()).stderr(Stdio::null());
        if let Some(uid) = cmd.as_uid {
            let account = self
                .account(uid)
                .ok_or_else(|| io::Error::other(format!("no account {uid}")))?;
            // `uid` also drops root's supplementary groups.
            command.env_clear().uid(account.uid).gid(account.gid);
        }
        command.envs(cmd.env.iter().map(|(k, v)| (k, v)));
        let output = command.output()?;
        Ok(Output {
            code: output.status.code().unwrap_or(-1),
            stdout: String::from_utf8_lossy(&output.stdout).into_owned(),
        })
    }

    fn account(&self, uid: u32) -> Option<Account> {
        let mut entry: libc::passwd = unsafe { std::mem::zeroed() };
        let mut buffer = vec![0 as libc::c_char; 16 * 1024];
        let mut found: *mut libc::passwd = std::ptr::null_mut();
        // SAFETY: every pointer is valid for the call and `buffer` outlives the strings read below.
        let rc = unsafe { libc::getpwuid_r(uid, &mut entry, buffer.as_mut_ptr(), buffer.len(), &mut found) };
        if rc != 0 || found.is_null() {
            return None;
        }
        let text = |p: *const libc::c_char| {
            // SAFETY: a successful lookup leaves NUL-terminated strings in `buffer`.
            unsafe { std::ffi::CStr::from_ptr(p) }.to_string_lossy().into_owned()
        };
        Some(Account {
            uid,
            gid: entry.pw_gid,
            name: text(entry.pw_name),
            home: text(entry.pw_dir),
        })
    }

    fn raw_capture(&self) -> Result<Frame, String> {
        crate::kms::capture()
    }
}

fn cmd(argv: &[&str]) -> Cmd {
    Cmd {
        argv: argv.iter().map(|s| s.to_string()).collect(),
        env: vec![],
        as_uid: None,
    }
}

fn stdout_of(system: &dyn System, command: &Cmd) -> Result<String, String> {
    let output = system.run(command).map_err(|e| format!("{}: {e}", command.argv[0]))?;
    if output.code != 0 {
        return Err(format!("{} exited with {}", command.argv[0], output.code));
    }
    Ok(output.stdout)
}

/// The session showing on the computer's screen now: seat0's active one. The login screen's compositor keeps running
/// after someone logs in, so "whichever compositor is there" would be wrong.
pub fn active_screen(system: &dyn System) -> Result<Screen, String> {
    let session = stdout_of(
        system,
        &cmd(&["loginctl", "show-seat", "seat0", "-p", "ActiveSession", "--value"]),
    )?;
    let session = session.trim().to_string();
    if session.is_empty() {
        return Err("nothing is on the screen".into());
    }
    let details = stdout_of(
        system,
        &cmd(&[
            "loginctl",
            "show-session",
            &session,
            "-p",
            "User",
            "-p",
            "Name",
            "-p",
            "Class",
        ]),
    )?;
    let field = |name: &str| {
        details
            .lines()
            .find_map(|l| l.strip_prefix(name)?.strip_prefix('='))
            .unwrap_or("")
            .to_string()
    };
    let uid: u32 = field("User")
        .parse()
        .map_err(|_| "the screen's session has no owner".to_string())?;
    let user = field("Name");
    let kind = if field("Class") == "greeter" {
        ScreenKind::Login
    } else if user == SETUP_USER {
        ScreenKind::Setup
    } else {
        ScreenKind::Person
    };
    Ok(Screen {
        uid,
        kind,
        session,
        user,
    })
}

/// A command run as the screen's owner inside their session.
fn in_session(system: &dyn System, screen: &Screen, argv: &[&str]) -> Result<Cmd, String> {
    let account = system
        .account(screen.uid)
        .ok_or_else(|| format!("no account {}", screen.uid))?;
    let runtime = format!("/run/user/{}", screen.uid);
    let env = [
        ("HOME", account.home.clone()),
        ("USER", account.name.clone()),
        ("LOGNAME", account.name),
        ("PATH", "/usr/bin".into()),
        ("LANG", "C.UTF-8".into()),
        ("XDG_RUNTIME_DIR", runtime.clone()),
        ("DBUS_SESSION_BUS_ADDRESS", format!("unix:path={runtime}/bus")),
        ("WAYLAND_DISPLAY", "wayland-0".into()),
        ("QT_QPA_PLATFORM", "wayland".into()),
    ];
    Ok(Cmd {
        env: env.into_iter().map(|(k, v)| (k.to_string(), v)).collect(),
        as_uid: Some(screen.uid),
        ..cmd(argv)
    })
}

fn bus_call(system: &dyn System, screen: &Screen, method: &str) -> Result<serde_json::Value, String> {
    let argv = [
        "timeout",
        "10",
        "busctl",
        "--user",
        "--json=short",
        "call",
        "org.kde.keyboard",
        "/Layouts",
        "org.kde.KeyboardLayouts",
        method,
    ];
    let output = stdout_of(system, &in_session(system, screen, &argv)?)?;
    serde_json::from_str(output.trim()).map_err(|e| format!("unexpected answer from {method}: {e}"))
}

/// The keys of the layout in use on the screen now. Never a guess: KDE there says which layout, and the table is made
/// from the compositor's own keymap by a program run as the screen's owner, so that root does not read that file.
pub fn live_keys(system: &dyn System, screen: &Screen) -> Result<KeyTable, String> {
    let index = bus_call(system, screen, "getLayout")?["data"][0]
        .as_u64()
        .ok_or("no current layout")?
        .to_string();
    let argv = ["timeout", "10", "/usr/bin/nisse-screen", "key-table", &index];
    let table = stdout_of(system, &in_session(system, screen, &argv)?)?;
    KeyTable::from_json(&table).map_err(|_| "the keyboard layout could not be read".into())
}

/// Reads the picture the screen's owner wrote. Their folder is not trusted: no links, their own regular file only.
fn read_shot(path: &Path, owner: u32) -> Result<Frame, String> {
    let file = std::fs::OpenOptions::new()
        .read(true)
        .custom_flags(libc::O_NOFOLLOW | libc::O_NONBLOCK)
        .open(path)
        .map_err(|e| format!("no picture: {e}"))?;
    let meta = file.metadata().map_err(|e| e.to_string())?;
    if !meta.is_file() || meta.uid() != owner {
        return Err("the picture is not a file of the screen's owner".into());
    }
    let mut bytes = Vec::new();
    file.take(MAX_SHOT + 1)
        .read_to_end(&mut bytes)
        .map_err(|e| e.to_string())?;
    if bytes.len() as u64 > MAX_SHOT {
        return Err("the picture is too large".into());
    }
    png_decode(&bytes)
}

fn screenshot(system: &dyn System, screen: &Screen, dir: &Path) -> Result<Frame, String> {
    let folder = dir.join(screen.uid.to_string());
    std::fs::create_dir_all(&folder).map_err(|e| format!("{}: {e}", folder.display()))?;
    // `dir` is root's, so the owner cannot swap this folder for a link. Not being root (tests) the hand-over fails and
    // the screenshot itself says so if it matters.
    let _ = std::os::unix::fs::chown(&folder, Some(screen.uid), None);
    let _ = std::fs::set_permissions(&folder, std::fs::Permissions::from_mode(0o700));
    let path = folder.join("shot.png");
    let _ = std::fs::remove_file(&path);
    let path_text = path.to_str().ok_or("unusable picture path")?;
    let argv = ["timeout", SHOT_SECONDS, "spectacle", "-b", "-n", "-f", "-o", path_text];
    let output = system
        .run(&in_session(system, screen, &argv)?)
        .map_err(|e| format!("spectacle: {e}"))?;
    let result = if output.code == 0 {
        read_shot(&path, screen.uid)
    } else {
        Err(format!("spectacle exited with {}", output.code))
    };
    let _ = std::fs::remove_file(&path);
    result
}

/// A picture of the whole screen. `dir` is the service's folder for the screenshots in passing.
pub fn capture(system: &dyn System, screen: &Screen, dir: &Path) -> Result<Frame, String> {
    screenshot(system, screen, dir).or_else(|first| {
        system
            .raw_capture()
            .map_err(|second| format!("no picture of the screen ({first}; {second})"))
    })
}

/// Whether Caps Lock is on, from the keyboard lights (`/sys/class/leds`). Typing would come out inverted.
pub fn caps_lock_on(leds: &Path) -> bool {
    let Ok(entries) = std::fs::read_dir(leds) else {
        return false;
    };
    entries
        .flatten()
        .filter(|e| e.file_name().to_string_lossy().ends_with("::capslock"))
        .any(|e| std::fs::read_to_string(e.path().join("brightness")).is_ok_and(|v| v.trim() != "0"))
}
