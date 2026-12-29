// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927k: what a program needs before its first start (`windows-recipes.toml`). Wine, curl and the installers are stand-ins.
mod common;

use std::fs;
use std::path::{Path, PathBuf};

use nisse_prefix::{Store, TemplateMaker};
use nisse_winrun::{recipe::{identity, Recipes}, Launcher};

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("recipe-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// A program file with a version resource, as Windows keeps it: UTF-16 texts, each ended and padded with zeros.
fn exe(path: &Path, texts: &[(&str, &str)]) -> PathBuf {
    let mut b = b"MZ some code ProductName\0 that is not the resource".to_vec();
    b.resize(4096, 7);
    let mut put = |t: &str| {
        b.extend(t.encode_utf16().flat_map(u16::to_le_bytes));
        b.extend([0u8; 4]);
    };
    put("VS_VERSION_INFO");
    for (k, v) in texts {
        put(k);
        put(v);
    }
    fs::create_dir_all(path.parent().unwrap()).unwrap();
    fs::write(path, b).unwrap();
    path.to_path_buf()
}

const OFFICE: &[(&str, &str)] = &[("CompanyName", "Microsoft Corporation"), ("OriginalFilename", "Bootstrapper.exe"), ("ProductName", "Microsoft Office")];
const LIST: &str = r#"
[[recipe]]
id = "office"
title = "Microsoft Office"
product = "Microsoft Office"
file = "Bootstrapper.exe"
long = true
overrides = ["riched20"]
install = [{ url = "https://example.invalid/browser.exe", args = ["/silent", "/install"] }]
registry = [
  { key = 'HKEY_CURRENT_USER\Software\X "Y"', name = 'a\b', type = "string", data = 'C:\c "d"' },
  { key = 'HKEY_LOCAL_MACHINE\System\Z', name = "Start", type = "dword", data = "3" },
]
"#;

struct Maker;
impl TemplateMaker for Maker {
    fn make(&self, dir: &Path) -> Result<(), String> {
        fs::create_dir_all(dir.join("drive_c")).unwrap();
        fs::write(dir.join("system.reg"), "x").map_err(|e| e.to_string())
    }
}

fn script(path: PathBuf, body: &str) -> PathBuf {
    common::write_program(&path, &format!("#!/bin/sh\n{body}\n"));
    path
}

fn rig(d: &Path, net: bool) -> Launcher {
    fs::write(d.join("recipes.toml"), LIST).unwrap();
    let wine = script(d.join("wine"), &format!("echo \"$*\" >> '{0}/calls'\ncase \"$1\" in reg*) cp \"$(echo \"$3\" | sed 's/^Z://; s|\\\\|/|g')\" '{0}/imported.reg' ;; esac\n[ -f '{0}/windows.now' ] || cp '{0}/state/windows.status' '{0}/windows.now' 2>/dev/null\nexit 0", d.display()));
    let curl = script(d.join("curl"), if net { "while [ $# -gt 0 ]; do [ \"$1\" = -o ] && echo browser > \"$2\"; shift; done" } else { "exit 6" });
    Launcher::new(Store::new(d.join("store"))).with_wine(wine).without_proton().without_engine().with_state_dir(d.join("state")).with_maker(Box::new(Maker)).with_recipes(&d.join("recipes.toml")).with_curl(curl).with_audit_log(d.join("audit.jsonl"))
}

fn calls(d: &Path) -> Vec<String> {
    fs::read_to_string(d.join("calls")).unwrap_or_default().lines().map(String::from).collect()
}

#[test]
fn a_program_says_what_it_is_whatever_its_file_is_called() {
    let d = scratch("identity");
    assert_eq!(identity(&exe(&d.join("OfficeSetup (1).exe"), OFFICE)), Some(("Microsoft Office".into(), "Bootstrapper.exe".into())));
    fs::write(d.join("plain.exe"), "MZ nothing").unwrap();
    assert_eq!(identity(&d.join("plain.exe")), None);
    let r = Recipes::from_text(LIST).unwrap();
    assert_eq!(r.find(&d.join("OfficeSetup (1).exe")).unwrap().id, "office");
    let teams = exe(&d.join("OfficeSetup.exe"), &[("OriginalFilename", "Setup.exe"), ("ProductName", "Microsoft Teams")]);
    assert!(r.find(&teams).is_none(), "the name of the file says nothing");
}

#[test]
fn before_its_first_start_a_program_gets_what_it_needs_once() {
    let d = scratch("apply");
    let l = rig(&d, true);
    let setup = exe(&d.join("Downloads/renamed.exe"), OFFICE);
    assert!(l.run(&setup).unwrap().ok);
    let c = calls(&d);
    assert_eq!(c.len(), 3, "{c:?}");
    assert!(c[0].ends_with("browser.exe /silent /install"), "{c:?}");
    assert!(c[1].starts_with("reg import Z:\\"), "{c:?}");
    assert!(c[2].ends_with("renamed.exe"), "then the program: {c:?}");
    let reg = fs::read_to_string(d.join("imported.reg")).unwrap();
    for want in ["Windows Registry Editor Version 5.00", "[HKEY_CURRENT_USER\\Software\\Wine\\DllOverrides]", "\"riched20\"=\"native,builtin\"", "[HKEY_CURRENT_USER\\Software\\X \"Y\"]", "\"a\\\\b\"=\"C:\\\\c \\\"d\\\"\"", "\"Start\"=dword:00000003"] {
        assert!(reg.contains(want), "{want} in {reg}");
    }
    let audit = fs::read_to_string(d.join("audit.jsonl")).unwrap();
    assert!(audit.contains("\"recipe\"") && audit.contains("Microsoft Office"), "{audit}");
    l.run(&setup).unwrap();
    assert_eq!(calls(&d).len(), 4, "the second time only the program");
}

#[test]
fn without_the_internet_the_program_starts_and_the_recipe_is_tried_again_next_time() {
    let d = scratch("offline");
    let setup = exe(&d.join("Downloads/s.exe"), OFFICE);
    assert!(rig(&d, false).run(&setup).unwrap().ok);
    assert!(!calls(&d).iter().any(|c| c.contains("browser.exe")));
    rig(&d, true).run(&setup).unwrap();
    assert!(calls(&d).iter().any(|c| c.contains("browser.exe /silent")));
}

#[test]
fn another_program_gets_nothing_and_a_damaged_list_is_empty() {
    let d = scratch("other");
    let l = rig(&d, true);
    l.run(&exe(&d.join("Downloads/7z.exe"), &[("ProductName", "7-Zip"), ("OriginalFilename", "7zipInstall.exe")])).unwrap();
    assert_eq!(calls(&d).len(), 1);
    assert!(Recipes::from_text("[[recipe]\n").is_err() && Recipes::from_text("[[recipe]]\nid = \"x\"\nrun = \"rm\"\n").is_err(), "a field it does not know is a damaged list");
    fs::write(d.join("bad.toml"), "[[recipe]\n").unwrap();
    assert!(Recipes::load(&d.join("bad.toml")).find(&exe(&d.join("o.exe"), OFFICE)).is_none());
}

#[test]
fn a_long_install_says_how_much_has_arrived() {
    let d = scratch("long");
    let setup = exe(&d.join("Downloads/s.exe"), OFFICE);
    let l = rig(&d, true).with_wine(script(d.join("slow"), &format!("case \"$*\" in *s.exe) head -c 3145728 /dev/zero > \"$WINEPREFIX/drive_c/part\"; sleep 0.6; cp '{0}/state/windows.status' '{0}/seen' ;; esac", d.display()))).with_progress_every(std::time::Duration::from_millis(100));
    l.run(&setup).unwrap();
    assert_eq!(fs::read_to_string(d.join("seen")).unwrap().trim(), "installing 3");
    assert!(!d.join("state/windows.status").exists());
}

#[test]
fn the_list_the_package_ships_is_sound() {
    let r = Recipes::load(&PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-recipes.toml"));
    let d = scratch("shipped");
    let office = r.find(&exe(&d.join("x.exe"), OFFICE)).expect("Office");
    assert!(office.long && office.overrides.contains(&"riched20".to_string()));
    for x in r.recipes() {
        assert!(!x.title.is_empty() && x.install.iter().all(|i| i.url.starts_with("https://go.microsoft.com/")), "only from the maker: {}", x.id);
        assert!(x.registry.iter().all(|v| !v.key.to_lowercase().contains("licens")), "nothing that has to do with a license");
    }
}

/// 2026-12-28: "If it is an online game, its anti-cheat may be the reason", said of Office's installer.
#[test]
fn a_known_program_that_stopped_is_named_and_not_taken_for_a_game() {
    let dir = scratch("notice");
    let list = dir.join("list.toml");
    fs::write(&list, LIST).unwrap();
    let l = Launcher::new(Store::new(dir.join("data"))).with_recipes(&list);
    assert_eq!(l.failure_notice(&exe(&dir.join("OfficeSetup.exe"), OFFICE)), "Microsoft Office stopped with an error.");
    assert_eq!(l.failure_notice(&exe(&dir.join("game.exe"), &[("ProductName", "A Game")])), nisse_winrun::GENERAL_FAILURE_NOTICE);
}

/// Windows' own font for menus and messages is Segoe UI, which is not free. A recipe names another one, and the registry wants it as a LOGFONTW.
#[test]
fn a_font_is_written_the_way_windows_keeps_it() {
    let list = Recipes::from_text(
        "[[recipe]]\nid = \"x\"\ntitle = \"X\"\nproduct = \"X\"\nfile = \"x.exe\"\nregistry = [{ key = 'HKEY_CURRENT_USER\\Control Panel\\Desktop\\WindowMetrics', name = \"MenuFont\", type = \"font\", data = \"Segoe UI\" }]\n",
    )
    .unwrap();
    let reg = list.recipes()[0].reg_file();
    let line = reg.lines().find_map(|l| l.strip_prefix("\"MenuFont\"=hex:")).expect("a binary value");
    let bytes: Vec<u8> = line.split(',').map(|b| u8::from_str_radix(b, 16).unwrap()).collect();
    assert_eq!(bytes.len(), 92, "the size of a LOGFONTW");
    assert_eq!(&bytes[..4], (-12i32).to_le_bytes());
    assert_eq!(&bytes[16..20], 400i32.to_le_bytes());
    assert_eq!(bytes[23], 1, "any character set");
    let face: Vec<u16> = bytes[28..].chunks(2).map(|c| u16::from_le_bytes([c[0], c[1]])).take_while(|c| *c != 0).collect();
    assert_eq!(String::from_utf16_lossy(&face), "Segoe UI");
}
