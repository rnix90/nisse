// SPDX-License-Identifier: GPL-2.0-or-later
//! The password prompt on a real terminal.

use std::fs::File;
use std::io::{Read, Write};
use std::os::fd::{AsRawFd, FromRawFd};
use std::os::unix::process::CommandExt;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};

/// Whether the terminal repeats what is typed.
fn echoes(terminal: &File) -> bool {
    // SAFETY: a termios is plain data, filled by tcgetattr before it is read.
    let mut settings: libc::termios = unsafe { std::mem::zeroed() };
    // SAFETY: the descriptor is open and `settings` is writable.
    assert_eq!(unsafe { libc::tcgetattr(terminal.as_raw_fd(), &mut settings) }, 0);
    settings.c_lflag & libc::ECHO != 0
}

#[test]
fn leaving_the_password_prompt_with_ctrl_c_gives_the_terminal_its_echo_back() {
    let (mut master, mut slave) = (0, 0);
    // SAFETY: both descriptors are writable; no name, settings or size are asked for.
    let opened = unsafe {
        libc::openpty(
            &mut master,
            &mut slave,
            std::ptr::null_mut(),
            std::ptr::null_mut(),
            std::ptr::null_mut(),
        )
    };
    assert_eq!(opened, 0);
    // SAFETY: openpty gave these two to this test.
    let (mut master, slave) = unsafe { (File::from_raw_fd(master), File::from_raw_fd(slave)) };
    let mut command = Command::new(env!("CARGO_BIN_EXE_nisse-screen"));
    command
        .args(["password", "set", "login"])
        .stdin(Stdio::from(slave.try_clone().unwrap()))
        .stdout(Stdio::null())
        .stderr(Stdio::null());
    // so that Ctrl+C on this terminal reaches the program
    // SAFETY: only async-signal-safe calls, on the child's own standard input.
    unsafe {
        command.pre_exec(|| {
            libc::setsid();
            libc::ioctl(0, libc::TIOCSCTTY, 0);
            Ok(())
        })
    };
    assert!(echoes(&slave));
    let mut child = command.spawn().unwrap();
    let started = Instant::now();
    while echoes(&slave) {
        assert!(started.elapsed() < Duration::from_secs(5), "no prompt");
        std::thread::sleep(Duration::from_millis(10));
    }
    std::thread::sleep(Duration::from_millis(100));
    master.write_all(&[3]).unwrap();
    let ended = Instant::now();
    while child.try_wait().unwrap().is_none() {
        assert!(ended.elapsed() < Duration::from_secs(5), "still running");
        std::thread::sleep(Duration::from_millis(10));
    }
    assert!(echoes(&slave), "the terminal was left without echo");
    // keeps the master open until here
    let _ = master.read(&mut []);
}

#[test]
fn the_key_table_is_made_from_what_the_compositor_sends() {
    use std::os::unix::fs::PermissionsExt;
    let dir = std::env::temp_dir().join(format!("nisse-keytable-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let context = xkbcommon::xkb::Context::new(0);
    let sent = xkbcommon::xkb::Keymap::new_from_names(&context, "evdev", "pc105", "us", "dvorak", None, 0)
        .unwrap()
        .get_as_string(xkbcommon::xkb::KEYMAP_FORMAT_TEXT_V1);
    std::fs::write(dir.join("keymap"), format!("{sent}\0")).unwrap();
    let tool = dir.join("xkbcli");
    let script = format!(
        "#!/bin/sh\n[ \"$*\" = \"dump-keymap-wayland --raw\" ] || exit 9\ncat '{}'\n",
        dir.join("keymap").display()
    );
    // written by another process, so that no test running beside this one can hold it open for writing
    assert!(Command::new("sh")
        .args(["-c", "printf %s \"$1\" > \"$2\" && chmod 755 \"$2\"", "sh", &script])
        .arg(&tool)
        .status()
        .unwrap()
        .success());
    assert_eq!(std::fs::metadata(&tool).unwrap().permissions().mode() & 0o111, 0o111);
    let out = Command::new(env!("CARGO_BIN_EXE_nisse-screen"))
        .args(["key-table", "0"])
        .env("PATH", format!("{}:/usr/bin", dir.display()))
        .output()
        .unwrap();
    assert!(out.status.success(), "{}", String::from_utf8_lossy(&out.stderr));
    let table = nisse_screen::keymap::KeyTable::from_json(&String::from_utf8_lossy(&out.stdout)).unwrap();
    assert_eq!(
        table,
        nisse_screen::keymap::KeyTable::from_names("us", "dvorak").unwrap()
    );
}
