// SPDX-License-Identifier: GPL-2.0-or-later
// N-925b: drive letters as a VIEW over the real disks: letters, This PC, and Places. Everything here runs on fake disks and a scratch home.
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU32, Ordering};

use nisse_drives::{network_drives, parse_lsblk, Fs, Letters, Plan};

static N: AtomicU32 = AtomicU32::new(0);

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-drives-{}-{}-{}", name, std::process::id(), N.fetch_add(1, Ordering::SeqCst)));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn fs_(uuid: &str, label: Option<&str>, mount: &str, removable: bool) -> Fs {
    Fs { uuid: uuid.into(), label: label.map(String::from), mount: PathBuf::from(mount), removable }
}

fn root() -> Fs {
    fs_("root-uuid", Some("nisse"), "/", false)
}

// ---- reading the disks (lsblk as it prints)

#[test]
fn the_real_listing_gives_the_root_and_the_data_disks_and_nothing_the_person_never_opens() {
    let json = fs::read_to_string(concat!(env!("CARGO_MANIFEST_DIR"), "/tests/fixtures/lsblk.json")).unwrap();
    let found = parse_lsblk(&json).unwrap();
    let names: Vec<(&str, &str)> = found.iter().map(|f| (f.uuid.as_str(), f.mount.to_str().unwrap())).collect();
    assert_eq!(names, vec![("root-uuid", "/"), ("data-uuid", "/mnt/data"), ("USB-2222", "/run/media/bert/STICK"), ("vault-uuid", "/run/media/bert/vault")]);
    let stick = found.iter().find(|f| f.uuid == "USB-2222").unwrap();
    assert!(stick.removable && stick.label.as_deref() == Some("STICK"));
    let root = &found[0];
    assert_eq!(root.mount, PathBuf::from("/"), "a btrfs root also mounted at /home is one disk, shown by its root mount");
    // not shown: the EFI and boot partitions, swap, zram, a locked or unmounted partition
    for hidden in ["AAAA-1111", "boot-uuid", "swap-uuid", "luks-uuid", "ntfs-uuid"] {
        assert!(found.iter().all(|f| f.uuid != hidden), "{hidden} is not a drive the person sees");
    }
}

#[test]
fn a_listing_that_is_not_json_is_an_error_not_an_empty_list() {
    assert!(parse_lsblk("not json").is_err());
    assert!(parse_lsblk("{}").is_err(), "no blockdevices at all");
    assert_eq!(parse_lsblk("{\"blockdevices\":[]}").unwrap().len(), 0);
}

#[test]
fn an_older_lsblk_with_one_mountpoint_field_is_understood_too() {
    let json = r#"{"blockdevices":[{"name":"vda3","type":"part","fstype":"btrfs","uuid":"r","label":null,"rm":"0","size":"1","mountpoint":"/"},
                                    {"name":"sdb1","type":"part","fstype":"ext4","uuid":"d","label":"Disk","rm":"1","size":"1","mountpoint":"/media/bert/Disk"}]}"#;
    let found = parse_lsblk(json).unwrap();
    assert_eq!(found.len(), 2);
    assert!(found[1].removable, "\"1\" counts as removable");
}

// ---- letters

#[test]
fn the_system_disk_is_c_and_the_others_follow_in_order() {
    let d = scratch("order");
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[fs_("data", Some("Data"), "/mnt/data", false), root(), fs_("stick", Some("STICK"), "/run/media/b/STICK", true)], &mut letters);
    let got: Vec<(char, &str)> = plan.entries.iter().map(|e| (e.letter, e.title.as_str())).collect();
    assert_eq!(got, vec![('C', "Local Disk (C:)"), ('D', "Data (D:)"), ('E', "STICK (E:)")]);
    assert_eq!(plan.entries[0].target, PathBuf::from("/"));
}

#[test]
fn a_letter_is_remembered_across_restarts_and_never_handed_to_a_different_disk() {
    let d = scratch("remember");
    let file = d.join("letters.json");
    let data = fs_("data", Some("Data"), "/mnt/data", false);
    let stick = fs_("stick", None, "/run/media/b/Stick", true);
    {
        let mut letters = Letters::open(&file);
        let plan = Plan::build(&[root(), data.clone(), stick.clone()], &mut letters);
        assert_eq!(plan.letter_of("data"), Some('D'));
        assert_eq!(plan.letter_of("stick"), Some('E'));
        letters.save().unwrap();
    }
    // after a restart the stick is not plugged in and a new disk arrives: it does NOT take E:, which is the stick's
    let mut letters = Letters::open(&file);
    let newdisk = fs_("new", Some("Photos"), "/run/media/b/Photos", false);
    let plan = Plan::build(&[root(), data.clone(), newdisk.clone()], &mut letters);
    assert_eq!(plan.letter_of("data"), Some('D'), "the same disk keeps its letter");
    assert_eq!(plan.letter_of("new"), Some('F'), "E: stays reserved for the stick");
    letters.save().unwrap();
    // the stick comes back and has E: again
    let mut letters = Letters::open(&file);
    let plan = Plan::build(&[root(), data, stick, newdisk], &mut letters);
    assert_eq!(plan.letter_of("stick"), Some('E'));
    assert_eq!(plan.letter_of("new"), Some('F'));
}

#[test]
fn a_second_disk_appears_as_d_after_a_restart() {
    let d = scratch("second");
    let file = d.join("letters.json");
    let mut first = Letters::open(&file);
    let plan = Plan::build(&[root()], &mut first);
    assert_eq!(plan.entries.len(), 1);
    first.save().unwrap();
    let mut again = Letters::open(&file);
    let plan = Plan::build(&[root(), fs_("second", Some("Second"), "/mnt/second", false)], &mut again);
    assert_eq!(plan.letter_of("second"), Some('D'));
}

#[test]
fn the_system_disk_is_always_c_even_if_a_damaged_file_says_otherwise() {
    let d = scratch("system");
    let file = d.join("letters.json");
    fs::write(&file, r#"{"version":1,"letters":{"root-uuid":"Q","other":"C"}}"#).unwrap();
    let mut letters = Letters::open(&file);
    let plan = Plan::build(&[root(), fs_("other", None, "/mnt/o", false)], &mut letters);
    assert_eq!(plan.letter_of("root-uuid"), Some('C'));
    assert_ne!(plan.letter_of("other"), Some('C'), "C: belongs to the system disk");
}

#[test]
fn a_damaged_letters_file_starts_fresh_and_a_save_leaves_no_temporary_file() {
    let d = scratch("damaged");
    let file = d.join("letters.json");
    fs::write(&file, "{{{{ not json").unwrap();
    let mut letters = Letters::open(&file);
    let plan = Plan::build(&[root(), fs_("a", None, "/mnt/a", false)], &mut letters);
    assert_eq!(plan.letter_of("a"), Some('D'));
    letters.save().unwrap();
    let mut names: Vec<String> = fs::read_dir(&d).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().to_string()).collect();
    names.sort();
    assert_eq!(names, vec!["letters.json"]);
}

#[test]
fn after_z_there_are_no_more_letters_and_the_disk_is_simply_left_out() {
    let d = scratch("many");
    let mut letters = Letters::open(&d.join("letters.json"));
    let mut all = vec![root()];
    for i in 0..30 {
        all.push(fs_(&format!("disk{i}"), None, &format!("/mnt/d{i}"), false));
    }
    let plan = Plan::build(&all, &mut letters);
    assert_eq!(plan.entries.len(), 24, "C to Z is 24 letters; A and B stay unused, as on Windows");
    assert_eq!(plan.entries.last().unwrap().letter, 'Z');
}

// ---- This PC

use nisse_drives::this_pc;

#[test]
fn this_pc_holds_a_link_per_drive_and_the_persons_folders_and_never_etc_or_usr() {
    let d = scratch("thispc");
    let home = d.join("home");
    for f in ["Documents", "Downloads", "Music"] {
        fs::create_dir_all(home.join(f)).unwrap();
    }
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[root(), fs_("data", Some("Data"), "/mnt/data", false)], &mut letters);
    let folder = d.join("This PC");
    this_pc::write(&folder, &plan, &home).unwrap();
    let mut names: Vec<String> = fs::read_dir(&folder).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().to_string()).collect();
    names.sort();
    assert_eq!(names, vec![".nisse-this-pc", "Data (D:)", "Documents", "Downloads", "Local Disk (C:)", "Music"], "Pictures and the rest are not there: they do not exist");
    assert_eq!(fs::read_link(folder.join("Local Disk (C:)")).unwrap(), PathBuf::from("/"));
    assert_eq!(fs::read_link(folder.join("Data (D:)")).unwrap(), PathBuf::from("/mnt/data"));
    assert_eq!(fs::read_link(folder.join("Documents")).unwrap(), home.join("Documents"));
    for hidden in ["etc", "usr", "var", "bin"] {
        assert!(!folder.join(hidden).exists() && fs::symlink_metadata(folder.join(hidden)).is_err(), "{hidden} is not in This PC");
    }
}

#[test]
fn writing_again_replaces_the_links_it_made_and_drops_those_of_a_disk_that_left() {
    let d = scratch("rewrite");
    let home = d.join("home");
    fs::create_dir_all(&home).unwrap();
    let mut letters = Letters::open(&d.join("letters.json"));
    let folder = d.join("This PC");
    let plan = Plan::build(&[root(), fs_("stick", Some("STICK"), "/run/media/b/STICK", true)], &mut letters);
    this_pc::write(&folder, &plan, &home).unwrap();
    assert!(fs::symlink_metadata(folder.join("STICK (D:)")).is_ok());
    let plan = Plan::build(&[root()], &mut letters);
    this_pc::write(&folder, &plan, &home).unwrap();
    assert!(fs::symlink_metadata(folder.join("STICK (D:)")).is_err(), "the stick is gone from This PC");
    assert!(fs::symlink_metadata(folder.join("Local Disk (C:)")).is_ok());
}

#[test]
fn a_folder_of_the_persons_own_called_this_pc_is_never_touched() {
    let d = scratch("theirs");
    let home = d.join("home");
    fs::create_dir_all(&home).unwrap();
    let folder = d.join("This PC");
    fs::create_dir_all(&folder).unwrap();
    fs::write(folder.join("my-notes.txt"), "mine").unwrap();
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[root()], &mut letters);
    assert!(this_pc::write(&folder, &plan, &home).is_err(), "no marker: not ours");
    assert!(this_pc::remove(&folder).is_ok());
    assert_eq!(fs::read_to_string(folder.join("my-notes.txt")).unwrap(), "mine");
}

#[test]
fn removing_this_pc_removes_only_what_nisse_made() {
    let d = scratch("remove");
    let home = d.join("home");
    fs::create_dir_all(home.join("Documents")).unwrap();
    let folder = d.join("This PC");
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[root()], &mut letters);
    this_pc::write(&folder, &plan, &home).unwrap();
    this_pc::remove(&folder).unwrap();
    assert!(!folder.exists());
    assert!(home.join("Documents").exists(), "the target of a link is never touched");
    this_pc::remove(&folder).unwrap(); // already gone: fine
}

// ---- Places (user-places.xbel)

use nisse_drives::places;

const XBEL: &str = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<xbel xmlns:bookmark=\"http://www.freedesktop.org/standards/desktop-bookmarks\" xmlns:kdepriv=\"http://www.kde.org/kdepriv\" xmlns:mime=\"http://www.freedesktop.org/standards/shared-mime-info\">\n <bookmark href=\"file:///home/bert\">\n  <title>Home</title>\n </bookmark>\n</xbel>\n";

#[test]
fn places_gets_this_pc_and_a_line_per_drive_and_keeps_every_other_line_as_it_was() {
    let d = scratch("places");
    let file = d.join("user-places.xbel");
    fs::write(&file, XBEL).unwrap();
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[root(), fs_("data", Some("R&D <1>"), "/mnt/data", false)], &mut letters);
    assert_eq!(places::write(&file, &plan, &d.join("This PC")).unwrap(), places::Done::Written);
    let text = fs::read_to_string(&file).unwrap();
    assert!(text.contains("<title>Home</title>"), "the person's other places stay");
    assert!(text.contains("<title>This PC</title>"));
    assert!(text.contains("<title>Local Disk (C:)</title>") && text.contains("href=\"file:///\""));
    assert!(text.contains("<title>R&amp;D &lt;1&gt; (D:)</title>"), "text is escaped: {text}");
    assert!(text.contains("<ID>nisse-drive-C</ID>") && text.contains("<ID>nisse-this-pc</ID>"));
    assert!(text.trim_end().ends_with("</xbel>"));
    // the bookmarks of the person are byte for byte in place
    assert!(text.starts_with(&XBEL[..XBEL.rfind("</xbel>").unwrap()]), "everything before our lines is untouched");
}

#[test]
fn places_written_again_replaces_its_own_lines_and_removing_leaves_the_file_as_it_was() {
    let d = scratch("places2");
    let file = d.join("user-places.xbel");
    fs::write(&file, XBEL).unwrap();
    let mut letters = Letters::open(&d.join("letters.json"));
    let both = Plan::build(&[root(), fs_("stick", Some("STICK"), "/run/media/b/STICK", true)], &mut letters);
    places::write(&file, &both, &d.join("This PC")).unwrap();
    let one = Plan::build(&[root()], &mut letters);
    places::write(&file, &one, &d.join("This PC")).unwrap();
    let text = fs::read_to_string(&file).unwrap();
    assert!(!text.contains("STICK"), "the stick's line left with the stick");
    assert_eq!(text.matches("nisse-drive-C").count(), 1, "no duplicate lines");
    places::remove(&file).unwrap();
    assert_eq!(fs::read_to_string(&file).unwrap(), XBEL, "removing gives the file back exactly");
}

#[test]
fn without_a_places_file_nothing_is_made_up() {
    let d = scratch("places3");
    let file = d.join("user-places.xbel");
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[root()], &mut letters);
    assert_eq!(places::write(&file, &plan, &d.join("This PC")).unwrap(), places::Done::NoPlacesFileYet);
    assert!(!file.exists(), "Dolphin makes the file with its own defaults the first time it runs; nisse does not guess them");
    places::remove(&file).unwrap();
}

#[test]
fn a_places_file_that_is_not_what_it_looks_like_is_left_alone() {
    let d = scratch("places4");
    let file = d.join("user-places.xbel");
    fs::write(&file, "something else entirely").unwrap();
    let mut letters = Letters::open(&d.join("letters.json"));
    let plan = Plan::build(&[root()], &mut letters);
    assert!(places::write(&file, &plan, &d.join("This PC")).is_err());
    assert_eq!(fs::read_to_string(&file).unwrap(), "something else entirely");
}

#[allow(dead_code)]
fn unused(_: &Path) {}

// N-901q part 2: the network drives (nisse-mounts) are drives too, with the letter they were mapped to.
fn mapped(root: &Path, kind: &str, server: &str, share: &str, letter: &str) {
    let dir = root.join("etc/nisse/mounts.d");
    fs::create_dir_all(&dir).unwrap();
    let name = share.rsplit('/').next().unwrap().to_lowercase();
    fs::write(dir.join(format!("{name}.toml")), format!("kind = \"{kind}\"\nserver = \"{server}\"\nshare = \"{share}\"\nuid = 1000\ngid = 1000\nletter = \"{letter}\"\n")).unwrap();
}

#[test]
fn a_mapped_share_is_a_drive_at_its_letter_named_the_windows_way() {
    let root_dir = scratch("net");
    mapped(&root_dir, "smb", "files.lan", "Photos", "Z");
    mapped(&root_dir, "nfs", "nas.lan", "/srv/media", "M");
    let net = network_drives(&root_dir);
    assert_eq!(net.len(), 2);
    let mut disks = vec![root(), fs_("U1", Some("USBSTICK"), "/run/media/me/USBSTICK", true)];
    let mut wanted = std::collections::BTreeMap::new();
    for n in &net {
        wanted.insert(n.fs.uuid.clone(), n.letter.unwrap());
        disks.push(n.fs.clone());
    }
    let mut letters = Letters::open(&scratch("netletters").join("l.json"));
    let plan = Plan::build_with(&disks, &mut letters, &wanted);
    let titles: Vec<String> = plan.entries.iter().map(|e| format!("{}", e.title)).collect();
    assert_eq!(
        titles,
        vec!["Local Disk (C:)", "USBSTICK (D:)", "media (nas.lan:/srv/media) (M:)", "Photos (\\\\files.lan\\Photos) (Z:)"],
        "{titles:?}"
    );
    let photos = plan.entries.iter().find(|e| e.letter == 'Z').unwrap();
    assert_eq!(photos.target, PathBuf::from("/mnt/nisse/photos"));
    assert!(photos.network && !plan.entries[0].network);
    // remembered: the same letters next time, even when the order of the disks changes
    disks.reverse();
    let again = Plan::build_with(&disks, &mut letters, &wanted);
    assert_eq!(again.letter_of("net-photos"), Some('Z'));
}

#[test]
fn a_letter_a_local_disk_already_holds_is_never_taken_away_from_it() {
    let root_dir = scratch("netclash");
    mapped(&root_dir, "smb", "files.lan", "Docs", "D");
    let net = network_drives(&root_dir);
    let mut letters = Letters::open(&scratch("clashletters").join("l.json"));
    // the USB stick was here first and has D:
    let usb = fs_("U1", Some("USB"), "/run/media/me/USB", true);
    let first = Plan::build(&[root(), usb.clone()], &mut letters);
    assert_eq!(first.letter_of("U1"), Some('D'));
    let wanted = std::collections::BTreeMap::from([(net[0].fs.uuid.clone(), 'D')]);
    let plan = Plan::build_with(&[root(), usb, net[0].fs.clone()], &mut letters, &wanted);
    assert_eq!(plan.letter_of("U1"), Some('D'));
    let got = plan.letter_of("net-docs").unwrap();
    assert_ne!(got, 'D', "the share took the stick's letter");
}

#[test]
fn no_mounts_means_no_network_drives() {
    assert!(network_drives(&scratch("nonet")).is_empty());
}
