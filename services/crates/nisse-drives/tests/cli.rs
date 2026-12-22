// SPDX-License-Identifier: GPL-2.0-or-later
// N-925b: the program a person's login runs, on a scratch home and a canned lsblk listing.
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::atomic::{AtomicU32, Ordering};

static N: AtomicU32 = AtomicU32::new(0);

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-drives-cli-{}-{}-{}", name, std::process::id(), N.fetch_add(1, Ordering::SeqCst)));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(dir.join("home/Documents")).unwrap();
    dir
}

fn run(d: &Path, args: &[&str]) -> (i32, String, String) {
    let out = Command::new(env!("CARGO_BIN_EXE_nisse-drive-letters"))
        .args(args)
        .env("HOME", d.join("home"))
        .env("XDG_STATE_HOME", d.join("home/state"))
        .env("XDG_DATA_HOME", d.join("home/share"))
        .env("NISSE_DRIVES_LSBLK_FILE", concat!(env!("CARGO_MANIFEST_DIR"), "/tests/fixtures/lsblk.json"))
        .output()
        .unwrap();
    (out.status.code().unwrap_or(-1), String::from_utf8_lossy(&out.stdout).to_string(), String::from_utf8_lossy(&out.stderr).to_string())
}

const XBEL: &str = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\">\n <bookmark href=\"file:///home/bert\">\n  <title>Home</title>\n </bookmark>\n</xbel>\n";

#[test]
fn list_prints_the_letters_and_changes_nothing() {
    let d = scratch("list");
    let (code, out, _) = run(&d, &["list"]);
    assert_eq!(code, 0);
    assert_eq!(out, "C: Local Disk (C:) /\nD: Data (D:) /mnt/data\nE: STICK (E:) /run/media/bert/STICK\nF: Local Disk (F:) /run/media/bert/vault\n");
    assert!(!d.join("home/state").exists(), "list writes nothing");
}

#[test]
fn apply_makes_this_pc_remembers_the_letters_and_fills_places() {
    let d = scratch("apply");
    fs::create_dir_all(d.join("home/share")).unwrap();
    fs::write(d.join("home/share/user-places.xbel"), XBEL).unwrap();
    let (code, out, err) = run(&d, &["apply"]);
    assert_eq!(code, 0, "{err}");
    assert_eq!(out, "4 drives: C: D: E: F:. This PC and Places updated.\n");
    assert_eq!(fs::read_link(d.join("home/This PC/Local Disk (C:)")).unwrap(), PathBuf::from("/"));
    assert!(d.join("home/This PC/Documents").exists());
    assert!(d.join("home/state/nisse/drive-letters.json").is_file());
    assert!(fs::read_to_string(d.join("home/share/user-places.xbel")).unwrap().contains("nisse-drive-D"));
    // running again changes nothing
    let before = fs::read_to_string(d.join("home/share/user-places.xbel")).unwrap();
    assert_eq!(run(&d, &["apply"]).0, 0);
    assert_eq!(fs::read_to_string(d.join("home/share/user-places.xbel")).unwrap(), before);
}

#[test]
fn without_a_places_file_apply_still_makes_this_pc_and_says_so() {
    let d = scratch("noplaces");
    let (code, out, _) = run(&d, &["apply"]);
    assert_eq!(code, 0);
    assert!(out.contains("This PC updated") && out.contains("Places not yet"), "{out}");
    assert!(d.join("home/This PC").is_dir());
    assert!(!d.join("home/share/user-places.xbel").exists());
}

#[test]
fn remove_gives_the_unix_like_view_back_exactly() {
    let d = scratch("remove");
    fs::create_dir_all(d.join("home/share")).unwrap();
    fs::write(d.join("home/share/user-places.xbel"), XBEL).unwrap();
    assert_eq!(run(&d, &["apply"]).0, 0);
    let (code, out, _) = run(&d, &["remove"]);
    assert_eq!(code, 0);
    assert_eq!(out, "This PC and the drive letters removed.\n");
    assert!(!d.join("home/This PC").exists());
    assert_eq!(fs::read_to_string(d.join("home/share/user-places.xbel")).unwrap(), XBEL);
    assert_eq!(run(&d, &["remove"]).0, 0, "removing twice is fine");
}

#[test]
fn a_folder_of_the_persons_own_called_this_pc_stops_apply_without_touching_it() {
    let d = scratch("theirs");
    fs::create_dir_all(d.join("home/This PC")).unwrap();
    fs::write(d.join("home/This PC/notes.txt"), "mine").unwrap();
    let (code, _, err) = run(&d, &["apply"]);
    assert_eq!(code, 1);
    assert!(err.contains("This PC"), "{err}");
    assert_eq!(fs::read_to_string(d.join("home/This PC/notes.txt")).unwrap(), "mine");
}

#[test]
fn an_unknown_command_is_a_usage_error() {
    let d = scratch("usage");
    assert_eq!(run(&d, &["nonsense"]).0, 2);
    assert_eq!(run(&d, &[]).0, 2);
}
