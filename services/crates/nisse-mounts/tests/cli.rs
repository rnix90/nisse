// SPDX-License-Identifier: GPL-2.0-or-later
//! N-929: the command line a transfer uses, run for real against scratch roots (NISSE_MOUNTS_ROOT: nothing is mounted, nothing is escalated).
use std::io::Write;
use std::path::PathBuf;
use std::process::{Command, Stdio};

fn run(root: &PathBuf, args: &[&str], stdin: &str) -> (i32, String, String) {
    let mut child = Command::new(env!("CARGO_BIN_EXE_nisse-mounts"))
        .args(args)
        .env("NISSE_MOUNTS_ROOT", root)
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .unwrap();
    child.stdin.take().unwrap().write_all(stdin.as_bytes()).unwrap();
    let out = child.wait_with_output().unwrap();
    (out.status.code().unwrap_or(-1), String::from_utf8_lossy(&out.stdout).into(), String::from_utf8_lossy(&out.stderr).into())
}

fn scratch(name: &str) -> PathBuf {
    let d = std::env::temp_dir().join(format!("nisse-mounts-cli-{}-{name}", std::process::id()));
    let _ = std::fs::remove_dir_all(&d);
    std::fs::create_dir_all(&d).unwrap();
    d
}

#[test]
fn export_then_import_on_another_root_brings_the_drive_and_its_login_over() {
    let a = scratch("a");
    let (code, _, err) = run(&a, &["add", "--kind", "smb", "--server", "files.lan", "--share", "Photos", "--letter", "P", "--username", "anna", "--password-stdin"], "pw one\n");
    assert_eq!(code, 0, "{err}");
    let (code, json, err) = run(&a, &["export"], "");
    assert_eq!(code, 0, "{err}");
    assert!(json.contains("\"password\":\"pw one\"") && json.contains("\"name\":\"photos\""), "{json}");
    let b = scratch("b");
    let (code, report, err) = run(&b, &["import", "--uid", "4321", "--gid", "4321"], &json);
    assert_eq!(code, 0, "{err}");
    let report: serde_json::Value = serde_json::from_str(report.trim()).unwrap();
    assert_eq!(report["imported"][0], "photos", "{report}");
    let (_, list, _) = run(&b, &["list"], "");
    assert!(list.contains("\"letter\":\"P\"") && list.contains("anna") && !list.contains("pw one"), "the listing never carries the password: {list}");
    assert_eq!(std::fs::read_to_string(b.join("etc/nisse/mounts.d/photos.cred")).unwrap(), "username=anna\npassword=pw one\n");
    let toml = std::fs::read_to_string(b.join("etc/nisse/mounts.d/photos.toml")).unwrap();
    assert!(toml.contains("uid = 4321"), "{toml}");
    // a second import changes nothing and says so
    let (code, again, _) = run(&b, &["import", "--uid", "4321"], &json);
    assert_eq!(code, 0);
    assert!(again.contains("\"skipped\":[\"photos\"]"), "{again}");
}

#[test]
fn an_import_of_something_that_is_not_a_list_fails_in_words_and_changes_nothing() {
    let r = scratch("junk");
    let (code, _, err) = run(&r, &["import"], "{not json");
    assert_eq!(code, 1);
    assert!(err.contains("not a list of drives"), "{err}");
    assert!(!r.join("etc/nisse/mounts.d").exists());
}
