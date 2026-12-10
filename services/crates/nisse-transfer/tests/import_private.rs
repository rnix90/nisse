// SPDX-License-Identifier: GPL-2.0-or-later
//! The review of Milestone 2 (findings 1 to 3): the import's root side never follows a link in the person's folders, keeps
//! the decrypted parts root's alone, and belongs to the first person account.

use std::fs;
use std::path::{Path, PathBuf};

use nisse_mcp_core::FakeRunner;
use nisse_transfer::{first_person, hand_home_as, hand_report_as, import_gpg_as, open};

fn place(test: &str) -> PathBuf {
    let p = std::env::temp_dir().join(format!("nisse-import-private-{test}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&p);
    fs::create_dir_all(&p).unwrap();
    p
}

// Finding 3: gpg writes inside the private folder with umask 077, and tar does not take the archive's owners, modes or folder
// metadata (its "./" would make the folder the exporter's, 0755).
#[test]
fn the_file_is_decrypted_and_unpacked_privately() {
    let root = place("private");
    let into = root.join("into");
    let file = root.join("machine.nisse");
    fs::write(&file, b"x").unwrap();
    let mut f = FakeRunner::default();
    f.answer("sh -c umask 077 && exec gpg", 0, "", "");
    f.answer("sh -c umask 077 && exec tar", 0, "", "");
    fs::create_dir_all(&into).unwrap();
    fs::write(into.join("manifest.json"), r#"{"format":1,"parts":[],"skipped":{}}"#).unwrap();
    open(&file, "right", &into, &mut f).unwrap();
    let ran = f.ran();
    let gpg = ran.iter().find(|l| l.contains("exec gpg")).unwrap();
    assert!(gpg.contains(&into.join(".decrypted.tar").display().to_string()), "decrypted outside the private folder: {gpg}");
    let tar = ran.iter().find(|l| l.contains("exec tar")).unwrap();
    for flag in ["--no-same-owner", "--no-same-permissions", "--no-overwrite-dir"] {
        assert!(tar.contains(flag), "{tar}");
    }
    assert!(!into.join(".decrypted.tar").exists());
}

// Finding 2: the import belongs to the first person account (the one setup or the installer made), not to whoever logs in.
#[test]
fn the_first_person_is_the_lowest_ordinary_account() {
    let passwd = [
        "root:x:0:0:root:/root:/bin/bash",
        "nisse-setup:x:960:960::/run/nisse-setup:/bin/bash",
        "svc:x:1001:1001::/var/svc:/sbin/nologin",
        "robin:x:1002:1002:Robin:/home/robin:/bin/bash",
        "bert:x:1000:1000:Bert:/home/bert:/bin/bash",
        "nobody:x:65534:65534::/:/sbin/nologin",
    ]
    .join("\n");
    assert_eq!(first_person(&passwd).as_deref(), Some("bert"));
    assert_eq!(first_person("root:x:0:0::/root:/bin/bash"), None);
}

// Finding 1: the home parts, the GPG keys and the report are handed to processes running as the person, on their standard
// input; root runs nothing in the person's folders.
#[test]
fn the_persons_files_are_written_by_the_person() {
    let root = place("as-person");
    let from = root.join("unpacked");
    fs::create_dir_all(from.join("ssh")).unwrap();
    fs::create_dir_all(from.join("gpg")).unwrap();
    fs::write(from.join("gpg/secret-keys.asc"), "KEYS").unwrap();
    fs::write(from.join("gpg/ownertrust.txt"), "TRUST").unwrap();
    let mut f = FakeRunner::default();
    f.answer("tar", 0, "", "");
    f.answer("runuser", 0, "", "");
    // the faked tar leaves what it would have packed
    fs::write(from.join(".home.tar"), b"TARBYTES").unwrap();
    hand_home_as(&from, "ana", 1000, Path::new("/home/ana"), &mut f).unwrap();
    import_gpg_as(&from, "ana", &mut f).unwrap();
    hand_report_as("{}", "ana", 1000, &mut f).unwrap();
    let ran = f.ran();
    assert!(ran[0].starts_with("tar --create --file "), "{ran:?}");
    assert_eq!(
        ran[1],
        "runuser -u ana -- env HOME=/home/ana XDG_RUNTIME_DIR=/run/user/1000 /usr/bin/nisse-machine place-home"
    );
    assert_eq!(f.stdin[1].as_deref(), Some(&b"TARBYTES"[..]));
    assert!(!from.join(".home.tar").exists());
    assert_eq!(ran[2], "runuser -u ana -- gpg --batch --import");
    assert_eq!(f.stdin[2].as_deref(), Some(&b"KEYS"[..]));
    assert_eq!(ran[3], "runuser -u ana -- gpg --batch --import-ownertrust");
    assert_eq!(f.stdin[3].as_deref(), Some(&b"TRUST"[..]));
    assert!(ran[4].starts_with("runuser -u ana -- sh -c "), "{}", ran[4]);
    assert!(ran[4].ends_with(" sh /run/user/1000/nisse-import.json"), "{}", ran[4]);
    assert_eq!(f.stdin[4].as_deref(), Some(&b"{}"[..]));
    assert!(ran.iter().all(|l| l.starts_with("tar ") || l.starts_with("runuser -u ana -- ")), "{ran:?}");
}
