// SPDX-License-Identifier: GPL-2.0-or-later
// N-925c: the Installed Programs list and what removing a program means. Desktop files, the rpm owner of each file and the extras catalog are all stand-ins here.
use std::collections::{HashMap, HashSet};
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU32, Ordering};

use nisse_programs::{Extra, Keep, Owners, Removal, Scanner, Source};

static N: AtomicU32 = AtomicU32::new(0);

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-programs-{}-{}-{}", name, std::process::id(), N.fetch_add(1, Ordering::SeqCst)));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn desktop(dir: &Path, file: &str, body: &str) -> PathBuf {
    fs::create_dir_all(dir).unwrap();
    let p = dir.join(file);
    fs::write(&p, format!("[Desktop Entry]\nType=Application\nExec=/usr/bin/x\n{body}\n")).unwrap();
    p
}

struct Fake(HashMap<PathBuf, String>);

impl Owners for Fake {
    fn owner(&self, file: &Path) -> Option<String> {
        self.0.get(file).cloned()
    }
}

fn scanner(sys: &Path, user: &Path, fp_sys: &Path, fp_user: &Path, owners: Vec<(PathBuf, &str)>, system: Option<&[&str]>, extras: Vec<Extra>, selected: &[&str]) -> Scanner {
    Scanner {
        dirs: vec![user.to_path_buf(), fp_user.to_path_buf(), fp_sys.to_path_buf(), sys.to_path_buf()],
        flatpak_dirs: vec![(fp_user.to_path_buf(), false), (fp_sys.to_path_buf(), true)],
        owners: Box::new(Fake(owners.into_iter().map(|(p, n)| (p, n.to_string())).collect())),
        system: system.map(|s| s.iter().map(|x| x.to_string()).collect::<HashSet<_>>()),
        extras,
        selected: selected.iter().map(|s| s.to_string()).collect(),
    }
}

struct Rig {
    sys: PathBuf,
    user: PathBuf,
    fp_sys: PathBuf,
    fp_user: PathBuf,
}

fn rig(name: &str) -> Rig {
    let d = scratch(name);
    Rig { sys: d.join("usr/share/applications"), user: d.join("home/.local/share/applications"), fp_sys: d.join("var/lib/flatpak/exports/share/applications"), fp_user: d.join("home/.local/share/flatpak/exports/share/applications") }
}

#[test]
fn only_programs_a_person_can_start_are_listed() {
    let r = rig("visible");
    let kate = desktop(&r.sys, "org.kde.kate.desktop", "Name=Kate\nIcon=kate");
    desktop(&r.sys, "hidden.desktop", "Name=Hidden\nNoDisplay=true");
    desktop(&r.sys, "gone.desktop", "Name=Gone\nHidden=true");
    desktop(&r.sys, "other.desktop", "Name=Other Desktop\nOnlyShowIn=GNOME;");
    desktop(&r.sys, "not-here.desktop", "Name=Not Here\nNotShowIn=KDE;");
    fs::write(r.sys.join("link.desktop"), "[Desktop Entry]\nType=Link\nName=A Link\nURL=https://x\n").unwrap();
    fs::write(r.sys.join("noexec.desktop"), "[Desktop Entry]\nType=Application\nName=No Exec\n").unwrap();
    fs::write(r.sys.join("notes.txt"), "not a desktop file").unwrap();
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(kate, "kate")], Some(&[]), vec![], &[]);
    let names: Vec<String> = s.list().into_iter().map(|p| p.name).collect();
    assert_eq!(names, vec!["Kate"]);
}

#[test]
fn a_program_has_its_name_icon_and_where_it_came_from_and_the_list_is_in_name_order() {
    let r = rig("fields");
    let b = desktop(&r.sys, "b.desktop", "Name=Zed\nIcon=zed-icon\nComment=An editor");
    let a = desktop(&r.sys, "a.desktop", "Name=alpha\nIcon=alpha");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(b, "zed-pkg"), (a, "alpha-pkg")], Some(&[]), vec![], &[]);
    let list = s.list();
    assert_eq!(list.iter().map(|p| p.name.as_str()).collect::<Vec<_>>(), vec!["alpha", "Zed"], "name order ignores case");
    assert_eq!(list[1].icon, "zed-icon");
    assert_eq!(list[1].comment, "An editor");
    assert_eq!(list[1].id, "b.desktop");
    assert_eq!(list[1].source, Source::Rpm { package: "zed-pkg".into() });
}

#[test]
fn a_desktop_file_in_the_persons_own_folder_hides_the_system_one_of_the_same_id() {
    let r = rig("override");
    let sys = desktop(&r.sys, "app.desktop", "Name=System Name");
    desktop(&r.user, "app.desktop", "Name=Own Name");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(sys, "app")], Some(&[]), vec![], &[]);
    let list = s.list();
    assert_eq!(list.len(), 1);
    assert_eq!(list[0].name, "Own Name");
}

#[test]
fn flatpak_programs_are_found_by_their_exports_folder_and_named_by_the_file() {
    let r = rig("flatpak");
    desktop(&r.fp_sys, "org.videolan.VLC.desktop", "Name=VLC");
    desktop(&r.fp_user, "org.gimp.GIMP.desktop", "Name=GIMP");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![], Some(&[]), vec![], &[]);
    let list = s.list();
    let vlc = list.iter().find(|p| p.name == "VLC").unwrap();
    assert_eq!(vlc.source, Source::Flatpak { app_id: "org.videolan.VLC".into(), system: true });
    let gimp = list.iter().find(|p| p.name == "GIMP").unwrap();
    assert_eq!(gimp.source, Source::Flatpak { app_id: "org.gimp.GIMP".into(), system: false });
}

#[test]
fn a_program_nothing_owns_is_listed_and_cannot_be_removed_here() {
    let r = rig("unowned");
    desktop(&r.sys, "mystery.desktop", "Name=Mystery");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![], Some(&[]), vec![], &[]);
    let p = &s.list()[0];
    assert_eq!(p.source, Source::Unknown);
    assert!(matches!(s.removal(p), Err(Keep::NotOurs)));
}

// ---- what removing means

#[test]
fn what_came_with_nisse_stays_and_says_so() {
    let r = rig("keep");
    let kate = desktop(&r.sys, "kate.desktop", "Name=Kate");
    let panel = desktop(&r.sys, "nisse-panel.desktop", "Name=Assistant");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(kate, "kate"), (panel, "nisse-panel")], Some(&["kate"]), vec![], &[]);
    for p in s.list() {
        let why = s.removal(&p).unwrap_err();
        assert!(matches!(why, Keep::PartOfNisse), "{}: {why:?}", p.name);
        assert_eq!(why.sentence(), "This came with nisse, so it stays.");
    }
}

#[test]
fn without_the_record_of_what_came_with_nisse_nothing_is_offered_for_removal() {
    let r = rig("norecord");
    let f = desktop(&r.sys, "later.desktop", "Name=Later");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(f, "later")], None, vec![], &[]);
    assert!(matches!(s.removal(&s.list()[0]), Err(Keep::NoRecord)), "no record: it cannot be told what is the person's, so nothing is removed");
}

#[test]
fn a_program_the_person_installed_later_is_removed_with_dnf() {
    let r = rig("dnf");
    let f = desktop(&r.sys, "later.desktop", "Name=Later");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(f, "later-pkg")], Some(&["kate"]), vec![], &[]);
    let removal = s.removal(&s.list()[0]).unwrap();
    assert_eq!(removal, Removal::Dnf { package: "later-pkg".into() });
    assert_eq!(removal.argv(), vec!["dnf", "remove", "-y", "later-pkg"]);
    assert!(removal.needs_root());
}

#[test]
fn a_program_of_the_extras_menu_is_removed_by_unticking_it_not_by_dnf() {
    let r = rig("extras");
    let f = desktop(&r.sys, "google-chrome.desktop", "Name=Google Chrome");
    let extras = vec![Extra { id: "chrome".into(), packages: vec!["google-chrome-stable".into()] }, Extra { id: "steam".into(), packages: vec!["steam".into()] }];
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(f, "google-chrome-stable")], Some(&["kate"]), extras, &["chrome", "steam"]);
    let removal = s.removal(&s.list()[0]).unwrap();
    assert_eq!(removal, Removal::Extra { item: "chrome".into(), remaining: vec!["steam".into()] });
    assert_eq!(removal.argv(), vec!["nisse-choices", "change", "extras", "steam"]);
    assert!(removal.needs_root());
}

#[test]
fn the_last_extra_leaves_an_empty_list_sent_as_one_empty_argument() {
    let r = rig("extras-last");
    let f = desktop(&r.sys, "steam.desktop", "Name=Steam");
    let extras = vec![Extra { id: "steam".into(), packages: vec!["steam".into()] }];
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(f, "steam")], Some(&[]), extras, &["steam"]);
    let removal = s.removal(&s.list()[0]).unwrap();
    assert_eq!(removal.argv(), vec!["nisse-choices", "change", "extras", ""]);
}

#[test]
fn an_extras_package_whose_item_is_not_ticked_is_an_ordinary_package() {
    let r = rig("extras-unticked");
    let f = desktop(&r.sys, "steam.desktop", "Name=Steam");
    let extras = vec![Extra { id: "steam".into(), packages: vec!["steam".into()] }];
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(f, "steam")], Some(&[]), extras, &[]);
    assert_eq!(s.removal(&s.list()[0]).unwrap(), Removal::Dnf { package: "steam".into() });
}

#[test]
fn a_flatpak_is_removed_with_flatpak_in_its_own_place() {
    let r = rig("fp-remove");
    desktop(&r.fp_user, "org.gimp.GIMP.desktop", "Name=GIMP");
    desktop(&r.fp_sys, "org.videolan.VLC.desktop", "Name=VLC");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![], Some(&[]), vec![], &[]);
    let by = |n: &str| s.list().into_iter().find(|p| p.name == n).unwrap();
    let gimp = s.removal(&by("GIMP")).unwrap();
    assert_eq!(gimp.argv(), vec!["flatpak", "uninstall", "-y", "--noninteractive", "--user", "org.gimp.GIMP"]);
    assert!(!gimp.needs_root(), "a person's own flatpak needs no password");
    let vlc = s.removal(&by("VLC")).unwrap();
    assert_eq!(vlc.argv(), vec!["flatpak", "uninstall", "-y", "--noninteractive", "--system", "org.videolan.VLC"]);
    assert!(!vlc.needs_root(), "flatpak asks the system's own box itself");
}

#[test]
fn the_json_the_window_reads_says_what_each_program_is_and_whether_it_can_go() {
    let r = rig("json");
    let kate = desktop(&r.sys, "kate.desktop", "Name=Kate\nIcon=kate");
    let later = desktop(&r.sys, "later.desktop", "Name=Later\nIcon=later");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(kate, "kate"), (later, "later-pkg")], Some(&["kate"]), vec![], &[]);
    let json: serde_json::Value = serde_json::from_str(&s.json()).unwrap();
    let arr = json["programs"].as_array().unwrap();
    assert_eq!(arr.len(), 2);
    assert_eq!(arr[0]["name"], "Kate");
    assert_eq!(arr[0]["removable"], false);
    assert_eq!(arr[0]["why_not"], "This came with nisse, so it stays.");
    assert_eq!(arr[1]["name"], "Later");
    assert_eq!(arr[1]["removable"], true);
    assert_eq!(arr[1]["source"], "rpm");
    assert!(arr[1]["why_not"].is_null());
}

struct Needed;

impl Owners for Needed {
    fn owner(&self, _: &Path) -> Option<String> {
        Some("later-lib".into())
    }
    fn dependents(&self, package: &str) -> Vec<String> {
        if package == "later-lib" {
            vec!["kate".into()]
        } else {
            Vec::new()
        }
    }
}

#[test]
fn a_program_that_something_from_nisse_needs_stays_too() {
    let r = rig("needed");
    desktop(&r.sys, "later.desktop", "Name=Later");
    let s = Scanner {
        dirs: vec![r.sys.clone()],
        flatpak_dirs: vec![],
        owners: Box::new(Needed),
        system: Some(["kate".to_string()].into_iter().collect()),
        extras: vec![],
        selected: vec![],
    };
    let why = s.removal(&s.list()[0]).unwrap_err();
    assert!(matches!(why, Keep::NeededByNisse), "{why:?}");
    assert_eq!(why.sentence(), "Something that came with nisse needs this, so it stays.");
}

#[test]
fn a_persons_own_copy_of_a_desktop_file_keeps_the_owner_of_the_one_it_hides() {
    let r = rig("copy-owner");
    let sys = desktop(&r.sys, "nisse-installed-programs.desktop", "Name=Installed Programs\nNoDisplay=true");
    desktop(&r.user, "nisse-installed-programs.desktop", "Name=Installed Programs");
    let s = scanner(&r.sys, &r.user, &r.fp_sys, &r.fp_user, vec![(sys, "nisse-installed-programs")], Some(&["kate"]), vec![], &[]);
    let list = s.list();
    assert_eq!(list.len(), 1, "the system's hidden entry is not a second program");
    assert_eq!(list[0].source, Source::Rpm { package: "nisse-installed-programs".into() });
    assert!(matches!(s.removal(&list[0]), Err(Keep::PartOfNisse)));
}
