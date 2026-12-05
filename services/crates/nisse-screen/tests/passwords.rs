// SPDX-License-Identifier: GPL-2.0-or-later
//! The store of saved passwords (design section 7).

use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;

use nisse_screen::passwords::{valid_name, Store};
use nisse_screen::proto::{ErrorKind, Secret};

fn store(name: &str) -> (Store, PathBuf) {
    let root = std::env::temp_dir().join(format!("nisse-passwords-{name}-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    (Store::new(root.clone()), root)
}

fn mode(path: PathBuf) -> u32 {
    std::fs::metadata(path).unwrap().permissions().mode() & 0o7777
}

#[test]
fn a_saved_password_is_its_owners_alone_and_listed_by_name_only() {
    let (store, root) = store("owner");
    assert_eq!(store.list(1000).unwrap(), Vec::<String>::new());
    store.set(1000, "wifi", &Secret::new("two")).unwrap();
    store.set(1000, "login", &Secret::new("one")).unwrap();
    store.set(1001, "other", &Secret::new("three")).unwrap();
    assert_eq!(store.list(1000).unwrap(), ["login", "wifi"]);
    assert_eq!(store.list(1001).unwrap(), ["other"]);
    assert_eq!(store.get(1000, "login").unwrap().reveal(), "one");
    assert_eq!(store.get(1001, "login").unwrap_err().kind, ErrorKind::Invalid);
    assert_eq!(mode(root.clone()), 0o700);
    assert_eq!(mode(root.join("1000")), 0o700);
    assert_eq!(mode(root.join("1000/login")), 0o600);
}

#[test]
fn saving_again_replaces_and_removing_forgets() {
    let (store, root) = store("replace");
    store.set(1000, "login", &Secret::new("one")).unwrap();
    store.set(1000, "login", &Secret::new("two")).unwrap();
    assert_eq!(store.get(1000, "login").unwrap().reveal(), "two");
    assert_eq!(std::fs::read_dir(root.join("1000")).unwrap().count(), 1);
    store.remove(1000, "login").unwrap();
    assert_eq!(store.get(1000, "login").unwrap_err().kind, ErrorKind::Invalid);
    assert_eq!(store.remove(1000, "login").unwrap_err().kind, ErrorKind::Invalid);
}

#[test]
fn a_name_that_could_leave_the_folder_is_refused_everywhere() {
    let (store, _) = store("names");
    store.set(1001, "other", &Secret::new("theirs")).unwrap();
    store.set(1000, "mine", &Secret::new("mine")).unwrap();
    let long = "a".repeat(41);
    for bad in [
        "",
        "../1001/other",
        "a/b",
        "..",
        ".hidden",
        "Up",
        "with space",
        long.as_str(),
    ] {
        assert!(!valid_name(bad), "{bad:?}");
        for error in [
            store.set(1000, bad, &Secret::new("x")).unwrap_err(),
            store.get(1000, bad).unwrap_err(),
            store.remove(1000, bad).unwrap_err(),
        ] {
            assert_eq!(error.kind, ErrorKind::Invalid, "{bad:?}");
            assert!(bad.len() < 3 || !error.message.contains(bad), "{}", error.message);
        }
    }
    assert!(valid_name("a-1") && valid_name(&"a".repeat(40)));
}

#[test]
fn a_value_that_is_empty_long_or_holds_a_line_break_is_refused_unnamed() {
    let (store, _) = store("values");
    let long = "q".repeat(201);
    for bad in ["", "ab\ncd", "ab\tcd", "ab\u{7f}cd", long.as_str()] {
        let error = store.set(1000, "login", &Secret::new(bad)).unwrap_err();
        assert_eq!(error.kind, ErrorKind::Invalid, "{bad:?}");
        assert!(
            !error.message.contains("ab") && !error.message.contains("qqq"),
            "{}",
            error.message
        );
    }
    store.set(1000, "login", &Secret::new("q".repeat(200))).unwrap();
}

#[test]
fn a_deleted_accounts_passwords_are_not_the_next_ones_with_its_number() {
    let (store, root) = store("heir");
    store.claim(1000, "anna").unwrap();
    store.set(1000, "login", &Secret::new("one")).unwrap();
    store.claim(1000, "anna").unwrap();
    assert_eq!(store.list(1000).unwrap(), ["login"]);
    store.claim(1000, "ben").unwrap();
    assert_eq!(store.list(1000).unwrap(), Vec::<String>::new());
    assert_eq!(store.get(1000, "login").unwrap_err().kind, ErrorKind::Invalid);
    assert_eq!(mode(root.join("1000")), 0o700);
}
