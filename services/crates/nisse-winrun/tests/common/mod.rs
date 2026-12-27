// SPDX-License-Identifier: GPL-2.0-or-later
//! A stand-in program for a test. It is written by a process of its own: when this one had the file open for writing while another test thread started a program, the
//! copy of the open file in that new process made the start of the stand-in fail with "Text file busy".
use std::io::Write;
use std::path::Path;
use std::process::{Command, Stdio};

pub fn write_program(path: &Path, body: &str) {
    let mut sh = Command::new("sh").args(["-c", "cat > \"$1\" && chmod 755 \"$1\"", "sh"]).arg(path).stdin(Stdio::piped()).spawn().unwrap();
    sh.stdin.take().unwrap().write_all(body.as_bytes()).unwrap();
    assert!(sh.wait().unwrap().success());
}
