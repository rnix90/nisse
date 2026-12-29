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

/// A real program file: one section with other programs in it, as an installer has them, and one with its own resources.
fn program_with_others_in_it(path: &Path, others: &[(&str, &str)], own: &[(&str, &str)]) {
    let text = |pairs: &[(&str, &str)]| -> Vec<u8> {
        let mut units: Vec<u16> = vec![0, 0, 0];
        for t in std::iter::once("VS_VERSION_INFO").chain(pairs.iter().flat_map(|(k, v)| [*k, *v])) {
            units.extend(t.encode_utf16().chain([0, 0]));
        }
        units.iter().flat_map(|u| u.to_le_bytes()).collect()
    };
    let (first, version) = (text(others), text(own));
    // .rsrc: type 16 (version) -> name 1 -> language 1033 -> where the data is
    let table = |id: u32, to: u32| [vec![0u8; 12], 0u16.to_le_bytes().to_vec(), 1u16.to_le_bytes().to_vec(), id.to_le_bytes().to_vec(), to.to_le_bytes().to_vec()].concat();
    let mut rsrc = [table(16, 0x8000_0018), table(1, 0x8000_0030), table(1033, 72)].concat();
    for n in [0x3000u32 + 88, version.len() as u32, 0, 0] {
        rsrc.extend(n.to_le_bytes());
    }
    rsrc.extend(&version);
    let mut b = vec![0u8; 0x400];
    b[..2].copy_from_slice(b"MZ");
    b[0x3c] = 0x80;
    b[0x80..0x84].copy_from_slice(b"PE\0\0");
    b[0x86] = 2; // sections
    b[0x94] = 0xf0; // the optional header's size
    b[0x98..0x9a].copy_from_slice(&0x20bu16.to_le_bytes()); // for 64 bit
    b[0x98 + 108] = 16; // data directories
    b[0x98 + 112 + 16..][..4].copy_from_slice(&0x3000u32.to_le_bytes());
    b[0x98 + 112 + 20..][..4].copy_from_slice(&(rsrc.len() as u32).to_le_bytes());
    let mut at = 0x400u32;
    for (i, (name, rva, len)) in [(b".text\0\0\0", 0x1000u32, first.len() as u32), (b".rsrc\0\0\0", 0x3000, rsrc.len() as u32)].into_iter().enumerate() {
        let h = 0x98 + 0xf0 + 40 * i;
        b[h..h + 8].copy_from_slice(name);
        for (k, n) in [len, rva, len, at].into_iter().enumerate() {
            b[h + 8 + 4 * k..h + 12 + 4 * k].copy_from_slice(&n.to_le_bytes());
        }
        at += len;
    }
    b.extend(first);
    b.extend(rsrc);
    fs::write(path, b).unwrap();
}

/// Microsoft's installer of the new Outlook has libraries in it with names of their own, in front of its own name (seen 2026-12-29).
#[test]
fn a_program_is_what_its_own_resources_say_not_what_is_packed_into_it() {
    let d = scratch("packed");
    let file = d.join("Setup.exe");
    let others = [("OriginalFilename", "Some.Library.dll"), ("ProductName", "Some .NET")];
    program_with_others_in_it(&file, &others, &[("OriginalFilename", "xpdBootstrapper.exe"), ("ProductName", "Microsoft Outlook Installer")]);
    assert_eq!(identity(&file), Some(("Microsoft Outlook Installer".into(), "xpdBootstrapper.exe".into())));
    // one that says nothing of itself is not what is packed into it
    program_with_others_in_it(&file, &others, &[("Comments", "nothing")]);
    assert_eq!(identity(&file), None);
    // cut off, or with tables that lead nowhere or in a circle: no answer, and no end
    program_with_others_in_it(&file, &others, &[("ProductName", "X"), ("OriginalFilename", "x.exe")]);
    let whole = fs::read(&file).unwrap();
    for cut in [0x40, 0x84, 0x9a, 0x120, 0x3ff, whole.len() - 60] {
        fs::write(&file, &whole[..cut]).unwrap();
        let _ = identity(&file);
    }
    let mut wrong = whole.clone();
    for i in (0x3c..whole.len()).step_by(97) {
        wrong[i] = 0xff;
    }
    fs::write(&file, &wrong).unwrap();
    let _ = identity(&file);
}

/// With the real things, where they are at hand: NISSE_OUTLOOK_SETUP=.../Setup.exe and so on
#[test]
fn the_real_installers_are_known() {
    let r = Recipes::load(&Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-recipes.toml"));
    for (variable, id) in [("NISSE_OUTLOOK_SETUP", "outlook-new"), ("NISSE_TEAMS_SETUP", "teams"), ("NISSE_OFFICE_SETUP", "office")] {
        let Some(file) = std::env::var_os(variable) else { continue };
        assert_eq!(r.find(Path::new(&file)).unwrap_or_else(|| panic!("{variable}: {:?}", identity(Path::new(&file)))).id, id);
    }
}
