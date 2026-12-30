// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927l: with a real graphics card a program on nisse's Wine draws with DXVK, which can share a picture between two devices (Office's text and icons); without one it keeps
//! Wine's own Direct3D, because DXVK needs what a software Vulkan does not have. N-927o: nisse's own software Vulkan has it, and where that is installed it stands in for the
//! card. vulkaninfo, Wine and the libraries are stand-ins.
mod common;

use std::fs;
use std::path::{Path, PathBuf};

use nisse_prefix::{Store, TemplateMaker};
use nisse_winrun::{graphics, Launcher};

const CARD: &str = "Devices:\n========\nGPU0:\n\tapiVersion         = 1.4.335\n\tdeviceType         = PHYSICAL_DEVICE_TYPE_DISCRETE_GPU\n\tdeviceName         = A Card\nGPU1:\n\tdeviceType         = PHYSICAL_DEVICE_TYPE_CPU\n";
const NONE: &str = "Devices:\n========\nGPU0:\n\tapiVersion         = 1.4.335\n\tdeviceType         = PHYSICAL_DEVICE_TYPE_CPU\n\tdeviceName         = llvmpipe\n";

struct Maker;
impl TemplateMaker for Maker {
    fn make(&self, dir: &Path) -> Result<(), String> {
        for d in ["system32", "syswow64"] {
            fs::create_dir_all(dir.join("drive_c/windows").join(d)).map_err(|e| e.to_string())?;
            for f in graphics::LIBRARIES {
                fs::write(dir.join("drive_c/windows").join(d).join(f), "from the folder").map_err(|e| e.to_string())?;
            }
        }
        fs::write(dir.join("system.reg"), "x").map_err(|e| e.to_string())
    }
}

struct Rig {
    dir: PathBuf,
    launcher: Launcher,
    exe: PathBuf,
}

fn rig(name: &str, proton: bool) -> Rig {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("graphics-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    for arch in ["x86_64-windows", "i386-windows"] {
        for (root, who) in [("engine/lib/wine", "wine"), ("proton/files/lib/wine/dxvk", "dxvk")] {
            fs::create_dir_all(dir.join(root).join(arch)).unwrap();
            for f in graphics::LIBRARIES {
                fs::write(dir.join(root).join(arch).join(f), format!("{who} {arch} {f}")).unwrap();
            }
        }
    }
    fs::create_dir_all(dir.join("engine/bin")).unwrap();
    common::write_program(&dir.join("engine/bin/wine"), &format!("#!/bin/sh\necho \"$WINEPREFIX\" > '{0}/prefix'\necho \"$WINEDLLOVERRIDES|$DXVK_LOG_LEVEL|$VK_DRIVER_FILES\" > '{0}/env'\necho \"$NISSE_DCOMP|$DXVK_CONFIG\" > '{0}/composition'\n", dir.display()));
    common::write_program(&dir.join("vulkaninfo"), &format!("#!/bin/sh\n[ \"$1\" = --summary ] && cat '{0}/card'\n", dir.display()));
    let l = Launcher::new(Store::new(dir.join("store"))).with_engine(dir.join("engine")).with_engine_maker(Box::new(Maker)).with_maker(Box::new(Maker)).with_wine(dir.join("engine/bin/wine"));
    let l = if proton { l.with_proton(dir.join("proton")) } else { l.without_proton() };
    let l = l.with_state_dir(dir.join("state")).with_recipes(&dir.join("none.toml")).with_audit_log(dir.join("audit.jsonl")).without_doctor().with_vulkaninfo(dir.join("vulkaninfo")).with_software_vulkan(dir.join("software.json")).with_dxvk(dir.join("dxvk"));
    let exe = dir.join("a.exe");
    fs::write(&exe, "MZ").unwrap();
    Rig { dir, launcher: l, exe }
}

impl Rig {
    fn run(&self, card: &str) -> (String, String, String) {
        fs::write(self.dir.join("card"), card).unwrap();
        assert!(self.launcher.run(&self.exe).unwrap().ok);
        let windows = PathBuf::from(fs::read_to_string(self.dir.join("prefix")).unwrap().trim()).join("drive_c/windows");
        let read = |d: &str| fs::read_to_string(windows.join(d).join("d3d11.dll")).unwrap();
        (read("system32"), read("syswow64"), fs::read_to_string(self.dir.join("env")).unwrap().trim().to_string())
    }
}

#[test]
fn a_real_card_is_told_from_a_software_one() {
    let r = rig("card", true);
    for (text, there) in [(CARD, true), (NONE, false), ("", false)] {
        fs::write(r.dir.join("card"), text).unwrap();
        assert_eq!(graphics::real_card(&r.dir.join("vulkaninfo")), there, "{text}");
    }
    assert!(!graphics::real_card(&r.dir.join("not-installed")));
}

#[test]
fn with_a_card_the_folder_gets_dxvk_for_both_kinds_of_program() {
    let (s64, s32, env) = rig("dxvk", true).run(CARD);
    assert_eq!((s64.as_str(), s32.as_str()), ("dxvk x86_64-windows d3d11.dll", "dxvk i386-windows d3d11.dll"));
    assert!(env.contains("d3d11,dxgi,d3d10core=n,b"), "{env}");
}

#[test]
fn without_a_card_or_without_dxvk_wines_own_library_stays_or_comes_back() {
    let r = rig("own", true);
    assert_eq!(r.run(CARD).0, "dxvk x86_64-windows d3d11.dll");
    let (s64, s32, env) = r.run(NONE);
    assert_eq!((s64.as_str(), s32.as_str()), ("wine x86_64-windows d3d11.dll", "wine i386-windows d3d11.dll"), "the disk moved into a computer without a card");
    assert!(!env.contains("d3d11"), "{env}");
    assert_eq!(rig("no-dxvk", false).run(CARD).0, "wine x86_64-windows d3d11.dll");
}

#[test]
fn a_menu_entry_gets_the_same() {
    let r = rig("menu", true);
    r.run(NONE);
    let folder = PathBuf::from(fs::read_to_string(r.dir.join("prefix")).unwrap().trim());
    fs::write(r.dir.join("card"), CARD).unwrap();
    r.launcher.run_in(&folder.file_name().unwrap().to_string_lossy(), &["x.exe".into()]).unwrap();
    assert_eq!(fs::read_to_string(folder.join("drive_c/windows/system32/dxgi.dll")).unwrap(), "dxvk x86_64-windows dxgi.dll");
}

#[test]
fn without_a_card_nisses_software_one_stands_in_for_it() {
    let r = rig("software", true);
    fs::write(r.dir.join("software.json"), "{}").unwrap();
    let (s64, s32, env) = r.run(NONE);
    assert_eq!((s64.as_str(), s32.as_str()), ("dxvk x86_64-windows d3d11.dll", "dxvk i386-windows d3d11.dll"));
    assert!(env.contains("d3d11,dxgi,d3d10core=n,b") && env.ends_with(&format!("|{}", r.dir.join("software.json").display())), "{env}");
    // no Vulkan on the computer at all is the same
    assert_eq!(r.run("").0, "dxvk x86_64-windows d3d11.dll");
}

#[test]
fn a_real_card_is_never_left_out_for_the_software_one() {
    let r = rig("prefers", true);
    fs::write(r.dir.join("software.json"), "{}").unwrap();
    let (s64, _, env) = r.run(CARD);
    assert_eq!(s64, "dxvk x86_64-windows d3d11.dll");
    assert!(env.ends_with('|'), "every driver of the computer stays: {env}");
}

#[test]
fn the_software_one_is_no_use_without_dxvk() {
    let r = rig("software-alone", false);
    fs::write(r.dir.join("software.json"), "{}").unwrap();
    let (s64, _, env) = r.run(NONE);
    assert_eq!(s64, "wine x86_64-windows d3d11.dll");
    assert!(env.ends_with('|'), "{env}");
}

#[test]
fn nisses_own_dxvk_comes_before_the_one_of_proton() {
    // N-927q: only nisse's can make a swap chain for composition
    for (name, proton) in [("own-dxvk", true), ("own-dxvk-alone", false)] {
        let r = rig(name, proton);
        for arch in ["x86_64-windows", "i386-windows"] {
            fs::create_dir_all(r.dir.join("dxvk").join(arch)).unwrap();
            for f in graphics::LIBRARIES {
                fs::write(r.dir.join("dxvk").join(arch).join(f), format!("nisse {arch} {f}")).unwrap();
            }
        }
        let (s64, s32, env) = r.run(CARD);
        assert_eq!((s64.as_str(), s32.as_str()), ("nisse x86_64-windows d3d11.dll", "nisse i386-windows d3d11.dll"), "{name}");
        assert!(env.contains("d3d11,dxgi,d3d10core=n,b"), "{env}");
    }
}

#[test]
fn a_recipe_can_turn_the_windows_of_directcomposition_off() {
    let mut r = rig("composition", true);
    fs::write(r.dir.join("list.toml"), "[[recipe]]\nid = \"a\"\ntitle = \"A\"\nproduct = \"A\"\nfile = \"a.exe\"\ncomposition = false\n").unwrap();
    r.launcher = r.launcher.with_recipes(&r.dir.join("list.toml"));
    let said = |r: &Rig| fs::read_to_string(r.dir.join("composition")).unwrap().trim().to_string();
    r.run(CARD);
    assert_eq!(said(&r), "|", "the program has no recipe");
    // the mark that a recipe was followed in this folder; everything that starts in it is told, also what an installer has put there
    let prefix = PathBuf::from(fs::read_to_string(r.dir.join("prefix")).unwrap().trim());
    fs::write(prefix.join(".nisse-recipe-a"), "").unwrap();
    r.run(CARD);
    assert_eq!(said(&r), "off|dxgi.enableCompositionSwapchain = False");
}
