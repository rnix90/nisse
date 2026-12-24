// SPDX-License-Identifier: GPL-2.0-or-later
//! N-901q part 2 and N-929: network drives. A mount is a small file under /etc/nisse/mounts.d and a pair of systemd units made from it; everything here runs
//! against a scratch root, so nothing is mounted and no systemctl is called (the real mount is checked in the build VM, tests/shell/test_network_mounts.sh).
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::PathBuf;

use nisse_mounts::{Kind, Mount, Mounts, NewMount};

fn root(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-mounts-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn smb(server: &str, share: &str) -> NewMount {
    NewMount { kind: Kind::Smb, server: server.into(), share: share.into(), name: None, letter: None, read_only: false, username: None, password: None, uid: 1000, gid: 1000 }
}

#[test]
fn an_smb_share_gets_a_mount_file_two_units_and_a_name_made_from_the_share() {
    let r = root("smb");
    let mounts = Mounts::at(&r);
    let m = mounts.add(smb("files.lan", "Photos")).unwrap();
    assert_eq!(m.name, "photos");
    assert_eq!(m.mount_point(), PathBuf::from("/mnt/nisse/photos"));
    assert!(r.join("etc/nisse/mounts.d/photos.toml").is_file());
    let mount_unit = fs::read_to_string(r.join("etc/systemd/system/mnt-nisse-photos.mount")).unwrap();
    for want in ["What=//files.lan/Photos", "Where=/mnt/nisse/photos", "Type=cifs", "uid=1000", "gid=1000", "file_mode=0755", "dir_mode=0755", "noperm", "nofail", "_netdev", "rw"] {
        assert!(mount_unit.contains(want), "{want} in\n{mount_unit}");
    }
    let auto = fs::read_to_string(r.join("etc/systemd/system/mnt-nisse-photos.automount")).unwrap();
    assert!(auto.contains("Where=/mnt/nisse/photos") && auto.contains("WantedBy=multi-user.target"), "{auto}");
    assert!(!mount_unit.contains("WantedBy"), "only the automount starts at boot, so a missing server never holds the boot up: {mount_unit}");
}

#[test]
fn a_login_goes_in_a_file_only_root_can_read_and_never_in_a_unit_or_the_listing() {
    let r = root("cred");
    let mounts = Mounts::at(&r);
    let mut n = smb("files.lan", "Docs");
    n.username = Some("bert".into());
    n.password = Some("pa ss=word;#".into());
    let m = mounts.add(n).unwrap();
    let cred = r.join("etc/nisse/mounts.d/docs.cred");
    assert_eq!(fs::read_to_string(&cred).unwrap(), "username=bert\npassword=pa ss=word;#\n");
    assert_eq!(fs::metadata(&cred).unwrap().permissions().mode() & 0o777, 0o600);
    let unit = fs::read_to_string(r.join("etc/systemd/system/mnt-nisse-docs.mount")).unwrap();
    assert!(unit.contains("credentials=/etc/nisse/mounts.d/docs.cred"), "{unit}");
    assert!(!unit.contains("pa ss"), "the password is only in the credentials file");
    // nothing secret in the toml or the listing either
    let everything = format!("{}{}", fs::read_to_string(r.join("etc/nisse/mounts.d/docs.toml")).unwrap(), serde_json::to_string(&mounts.list()).unwrap());
    assert!(!everything.contains("pa ss") && !everything.contains("password"), "{everything}");
    assert_eq!(m.username.as_deref(), Some("bert"));
    // a share with no login is a guest one
    let guest = mounts.add(smb("files.lan", "Public")).unwrap();
    let unit = fs::read_to_string(r.join(format!("etc/systemd/system/mnt-nisse-{}.mount", guest.name))).unwrap();
    assert!(unit.contains("guest") && !unit.contains("credentials="), "{unit}");
}

#[test]
fn an_nfs_export_is_mounted_the_same_way_and_a_read_only_share_says_ro() {
    let r = root("nfs");
    let mounts = Mounts::at(&r);
    let mut n = smb("nas.lan", "/srv/media");
    n.kind = Kind::Nfs;
    n.read_only = true;
    let m = mounts.add(n).unwrap();
    assert_eq!(m.name, "media");
    let unit = fs::read_to_string(r.join("etc/systemd/system/mnt-nisse-media.mount")).unwrap();
    for want in ["What=nas.lan:/srv/media", "Type=nfs", "nofail", "_netdev", "soft", "ro"] {
        assert!(unit.contains(want), "{want} in\n{unit}");
    }
    assert!(!unit.contains("cifs") && !unit.contains("credentials"), "{unit}");
}

#[test]
fn names_stay_unique_and_letters_are_remembered_and_never_shared() {
    let r = root("names");
    let mounts = Mounts::at(&r);
    let a = mounts.add(smb("a.lan", "Data")).unwrap();
    let b = mounts.add(smb("b.lan", "Data")).unwrap();
    assert_eq!((a.name.as_str(), b.name.as_str()), ("data", "data-2"));
    // the first free letter from Z down, as Windows offers them
    assert_eq!((a.letter, b.letter), (Some('Z'), Some('Y')));
    let mut c = smb("c.lan", "More");
    c.letter = Some('x');
    assert_eq!(mounts.add(c).unwrap().letter, Some('X'));
    let mut d = smb("d.lan", "Again");
    d.letter = Some('Z');
    assert!(mounts.add(d).unwrap_err().to_string().contains("Z:"), "a letter already used is refused, and said");
    let mut e = smb("e.lan", "Disk");
    e.letter = Some('C');
    assert!(mounts.add(e).is_err(), "C: is the system disk");
    // listed back with the same values, sorted by letter
    let listed = mounts.list();
    assert_eq!(listed.iter().map(|m| m.letter.unwrap()).collect::<Vec<_>>(), ['X', 'Y', 'Z']);
}

#[test]
fn nothing_that_could_break_out_of_a_unit_file_is_accepted() {
    let r = root("bad");
    let mounts = Mounts::at(&r);
    for (server, share) in [
        ("files.lan\nExecStart=/bin/sh", "x"),
        ("files.lan", "x\nExecStart=/bin/sh"),
        ("files lan", "x"),
        ("", "x"),
        ("files.lan", ""),
        ("files.lan", "../../etc"),
        ("files.lan", "a%b"),
        ("-oevil", "x"),
        ("files.lan", "x,y=1"),
    ] {
        assert!(mounts.add(smb(server, share)).is_err(), "{server:?} / {share:?} was accepted");
    }
    let mut bad_name = smb("files.lan", "Ok");
    bad_name.name = Some("../x".into());
    assert!(mounts.add(bad_name).is_err());
    let mut bad_user = smb("files.lan", "Ok");
    bad_user.username = Some("a\nb".into());
    bad_user.password = Some("x".into());
    assert!(mounts.add(bad_user).is_err());
    let mut bad_pw = smb("files.lan", "Ok");
    bad_pw.username = Some("bert".into());
    bad_pw.password = Some("line1\nline2".into());
    assert!(mounts.add(bad_pw).is_err(), "a newline in a password would add a second line to the credentials file");
    assert!(mounts.list().is_empty() && !r.join("etc/systemd/system").exists() || fs::read_dir(r.join("etc/systemd/system")).map(|d| d.count()).unwrap_or(0) == 0, "a refused mount leaves nothing behind");
}

#[test]
fn removing_takes_every_file_away_and_apply_makes_the_units_again_from_the_files() {
    let r = root("remove");
    let mounts = Mounts::at(&r);
    let mut n = smb("files.lan", "Docs");
    n.username = Some("bert".into());
    n.password = Some("secret".into());
    mounts.add(n).unwrap();
    // an import brings the toml files only: apply makes the units again
    fs::remove_file(r.join("etc/systemd/system/mnt-nisse-docs.mount")).unwrap();
    fs::remove_file(r.join("etc/systemd/system/mnt-nisse-docs.automount")).unwrap();
    mounts.apply().unwrap();
    assert!(r.join("etc/systemd/system/mnt-nisse-docs.mount").is_file() && r.join("etc/systemd/system/mnt-nisse-docs.automount").is_file());
    mounts.remove("docs").unwrap();
    for f in ["etc/nisse/mounts.d/docs.toml", "etc/nisse/mounts.d/docs.cred", "etc/systemd/system/mnt-nisse-docs.mount", "etc/systemd/system/mnt-nisse-docs.automount"] {
        assert!(!r.join(f).exists(), "{f} is still there");
    }
    assert!(mounts.remove("docs").is_err(), "removing what is not there says so");
    assert!(mounts.remove("../etc").is_err());
}

#[test]
fn a_toml_that_was_hand_edited_into_nonsense_is_skipped_not_trusted() {
    let r = root("nonsense");
    let mounts = Mounts::at(&r);
    mounts.add(smb("files.lan", "Good")).unwrap();
    fs::write(r.join("etc/nisse/mounts.d/broken.toml"), "kind = \"smb\"\nserver = \"a\\nExecStart=/bin/sh\"\nshare = \"x\"\n").unwrap();
    fs::write(r.join("etc/nisse/mounts.d/garbage.toml"), "not toml at all [[[").unwrap();
    let names: Vec<_> = mounts.list().into_iter().map(|m: Mount| m.name).collect();
    assert_eq!(names, vec!["good"]);
    mounts.apply().unwrap();
    assert!(!r.join("etc/systemd/system/mnt-nisse-broken.mount").exists());
}
