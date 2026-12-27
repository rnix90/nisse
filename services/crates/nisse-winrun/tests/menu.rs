// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927k: what a Windows program puts into the menu starts through nisse, with the engine and the folder it was installed with. The entries are as Wine 11.23 wrote them on
//! 2026-12-27 (a shortcut saved in the Start menu, and the file types every new folder brings).
mod common;

use std::fs;
use std::path::{Path, PathBuf};

use nisse_prefix::Store;
use nisse_winrun::{menu, LaunchError, Launcher, Runner};

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("menu-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

const LNK: &str = r#""C:\\\\ProgramData\\\\Microsoft\\\\Windows\\\\Start Menu\\\\Programs\\\\My Mail\\\\Mail (classic).lnk""#;

fn entry(apps: &Path, name: &str, exec: &str) -> PathBuf {
    let p = apps.join(name);
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    fs::write(&p, format!("[Desktop Entry]\nName=Mail (classic)\nExec={exec}\nType=Application\nStartupNotify=true\nPath=/x\nIcon=8FC1_notepad.0\n")).unwrap();
    p
}

#[test]
fn an_entry_of_a_program_in_our_folders_starts_through_nisse_and_the_rest_of_it_stays() {
    let d = scratch("adopt");
    let (apps, prefixes) = (d.join("applications"), d.join("nisse/windows/prefixes"));
    let mail = entry(&apps, "wine/Programs/My Mail/Mail (classic).desktop", &format!("env \"WINEPREFIX={}/mail-0123456789abcdef\" wine {LNK}", prefixes.display()));
    let kind = entry(&apps, "wine-extension-chm.desktop", &format!("env \"WINEPREFIX={}/mail-0123456789abcdef@proton-ge\" wine start /ProgIDOpen \"chm.file\" %f", prefixes.display()));
    let mut changed = menu::adopt(&apps, &prefixes).unwrap();
    changed.sort();
    assert_eq!(changed, vec![mail.clone(), kind.clone()]);
    let text = fs::read_to_string(&mail).unwrap();
    assert!(text.contains(&format!("\nExec=/usr/bin/nisse-win-run --in mail-0123456789abcdef -- {LNK}\n")), "{text}");
    assert!(text.contains("\nIcon=8FC1_notepad.0\n") && text.contains("Name=Mail (classic)\n"));
    assert!(fs::read_to_string(&kind).unwrap().contains("\nExec=/usr/bin/nisse-win-run --in mail-0123456789abcdef@proton-ge -- start /ProgIDOpen \"chm.file\" %f\n"));
    assert!(menu::adopt(&apps, &prefixes).unwrap().is_empty(), "a second time there is nothing to do");
}

#[test]
fn an_entry_that_is_not_ours_is_left_alone() {
    let d = scratch("alone");
    let (apps, prefixes) = (d.join("applications"), d.join("nisse/windows/prefixes"));
    let before = [
        entry(&apps, "wine/own.desktop", "env \"WINEPREFIX=/home/x/.wine\" wine \"C:\\\\\\\\a.lnk\""),
        entry(&apps, "kate.desktop", "kate %U"),
        entry(&apps, "wine/odd.desktop", &format!("env \"WINEPREFIX={}/../../etc\" wine x", prefixes.display())),
    ];
    let texts: Vec<String> = before.iter().map(|p| fs::read_to_string(p).unwrap()).collect();
    assert!(menu::adopt(&apps, &prefixes).unwrap().is_empty());
    assert_eq!(texts, before.iter().map(|p| fs::read_to_string(p).unwrap()).collect::<Vec<_>>());
    assert!(menu::adopt(&d.join("not-there"), &prefixes).unwrap().is_empty(), "a person with no menu entries");
}

fn stand_in(dir: &Path, name: &str) -> PathBuf {
    let p = dir.join(name);
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    common::write_program(&p, &format!("#!/bin/sh\nfor a in \"$@\"; do echo \"$a\"; done > '{0}.args'\necho \"$WINEPREFIX\" > '{0}.prefix'\n", p.display()));
    p
}

fn rig(d: &Path) -> Launcher {
    Launcher::new(Store::new(d.join("store"))).with_wine(stand_in(d, "wine")).with_umu(stand_in(d, "umu")).with_proton(d.join("ge")).with_engine(d.join("engine")).with_state_dir(d.join("state"))
}

#[test]
fn a_menu_entry_runs_in_its_own_folder_with_the_engine_that_folder_belongs_to() {
    let d = scratch("run");
    stand_in(&d, "engine/bin/wine");
    let l = rig(&d);
    let exe = PathBuf::from("/x/Setup.exe");
    let id = Store::program_id(&exe);
    // the folder of nisse's own Wine, and a copy that Fedora's has
    fs::create_dir_all(d.join("store/template@nisse-wine/drive_c")).unwrap();
    l.store().prefix_for_engine(&exe, "nisse-wine").unwrap();
    l.store().note_run(&exe, "nisse-wine", true, 1).unwrap();
    l.store().prefix_for_engine(&exe, "wine").unwrap();
    let args: Vec<std::ffi::OsString> = ["C:\\a b\\Mail.lnk"].map(Into::into).to_vec();
    assert_eq!(l.run_in(&id, &args).unwrap().runner, Runner::NisseWine);
    assert_eq!(fs::read_to_string(d.join("engine/bin/wine.args")).unwrap(), "C:\\a b\\Mail.lnk\n");
    assert_eq!(fs::read_to_string(d.join("engine/bin/wine.prefix")).unwrap().trim(), d.join("store/prefixes").join(&id).display().to_string());
    assert_eq!(l.run_in(&format!("{id}@wine"), &args).unwrap().runner, Runner::Wine);
    assert_eq!(l.store().record(&exe).runs.len(), 1, "how a program ends every day says nothing about its installer");
}

#[test]
fn a_menu_entry_whose_folder_is_gone_says_so_and_makes_nothing() {
    let d = scratch("gone");
    let l = rig(&d);
    match l.run_in("mail-0123456789abcdef", &[]) {
        Err(LaunchError::Missing(m)) => assert_eq!(m, "This program's Windows folder is gone. Install the program again."),
        other => panic!("{other:?}"),
    }
    assert!(!d.join("store/prefixes").exists());
    for bad in ["../x", "", "a/b", ".", ".."] {
        assert!(matches!(l.run_in(bad, &[]), Err(LaunchError::Missing(_))), "{bad}");
    }
}
