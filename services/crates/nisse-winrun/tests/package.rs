// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927m: a program that Microsoft gives out as a package. The packages are real ones signed by a root of the test's own; Wine and curl are stand-ins.
mod common;
#[path = "../../nisse-msix/tests/common/mod.rs"]
mod msix;

use std::ffi::OsString;
use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::time::Duration;

use msix::Change;
use nisse_prefix::{Store, TemplateMaker};
use nisse_winrun::package::Installed;
use nisse_winrun::{LaunchError, Launcher};

const LIST: &str = r#"
[[recipe]]
id = "teams"
title = "Microsoft Teams"
product = "Microsoft Teams"
file = "Setup.exe"
overrides = ["msvcp140"]
install = [{ url = "https://example.invalid/webview.exe", args = ["/silent"] }]
package = { name = "Test.App", url = "https://example.invalid/link", program = "program.exe", icon = "Assets/icon.png", links = ["testlink"] }
"#;

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("package-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// Microsoft's small installer, by what it says of itself.
fn setup(d: &Path) -> PathBuf {
    let mut b = b"MZ".to_vec();
    for t in ["VS_VERSION_INFO", "OriginalFilename", "Setup.exe", "ProductName", "Microsoft Teams"] {
        b.extend(t.encode_utf16().flat_map(u16::to_le_bytes));
        b.extend([0u8; 4]);
    }
    fs::create_dir_all(d.join("Downloads")).unwrap();
    fs::write(d.join("Downloads/MSTeamsSetup.exe"), b).unwrap();
    d.join("Downloads/MSTeamsSetup.exe")
}

struct Maker;
impl TemplateMaker for Maker {
    fn make(&self, dir: &Path) -> Result<(), String> {
        fs::create_dir_all(dir.join("drive_c/Program Files")).unwrap();
        fs::write(dir.join("system.reg"), "x").map_err(|e| e.to_string())
    }
}

fn script(path: PathBuf, body: &str) -> PathBuf {
    common::write_program(&path, &format!("#!/bin/sh\n{body}\n"));
    path
}

/// The time of the one test in which a day goes by.
static NOW: AtomicU64 = AtomicU64::new(1_000_000);
const DAY: u64 = 24 * 3600;

/// What the maker's address has to give: the package, when it was changed, and who asked how.
fn offer(d: &Path, change: &Change, modified: &str) {
    let made = msix::package(&d.join("made"), change);
    fs::rename(made, d.join("offered")).unwrap();
    fs::write(d.join("modified"), modified).unwrap();
}

fn rig(d: &Path) -> Launcher {
    fs::write(d.join("recipes.toml"), LIST).unwrap();
    let engine = d.join("engine");
    fs::create_dir_all(engine.join("bin")).unwrap();
    // how a version ends is in a file called after it; without one it goes on for a moment and ends well
    script(
        engine.join("bin/wine"),
        &format!(
            "echo \"$*\" >> '{0}/calls'\ncase \"$1\" in *program.exe) pwd >> '{0}/where'; echo \"$WINEDLLOVERRIDES\" >> '{0}/overrides'; for v in \"{0}\"/ends-*; do case \"$1\" in *\"${{v##*/ends-}}\"*) exit $(cat \"$v\") ;; esac; done; [ -f '{0}/lasts' ] && sleep \"$(cat '{0}/lasts')\" ;; esac\nexit 0",
            d.display()
        ),
    );
    let curl = script(
        d.join("curl"),
        &format!(
            "echo \"$*\" >> '{0}/asked'\n[ -f '{0}/offline' ] && exit 6\ncase \"$*\" in *--head*) printf 'HTTP/1.1 200 OK\\r\\nLast-Modified: %s\\r\\n\\r\\n' \"$(cat '{0}/modified')\"; exit 0 ;; esac\nwhile [ $# -gt 0 ]; do [ \"$1\" = -o ] && out=\"$2\"; last=\"$1\"; shift; done\ncase \"$last\" in *link) cp '{0}/offered' \"$out\"; head -c 3145728 /dev/zero > \"$out.more\"; sleep 0.4; cp '{0}/state/windows.status' '{0}/seen' 2>/dev/null; exit 0 ;; *) echo x > \"$out\" ;; esac",
            d.display()
        ),
    );
    Launcher::new(Store::new(d.join("store")))
        .without_proton()
        .with_engine(engine)
        .with_engine_maker(Box::new(Maker))
        .with_vulkaninfo(PathBuf::from("/bin/false"))
        .with_state_dir(d.join("state"))
        .with_recipes(&d.join("recipes.toml"))
        .with_curl(curl)
        .with_audit_log(d.join("audit.jsonl"))
        .with_package_root(msix::keys().root.clone())
        .with_data_dir(d.join("data"))
        .with_progress_every(Duration::from_millis(50))
        .with_settled_after(Duration::from_millis(400))
        .with_clock(|| 1_000_000)
}

fn lines(d: &Path, name: &str) -> Vec<String> {
    fs::read_to_string(d.join(name)).unwrap_or_default().lines().map(String::from).collect()
}

/// The Windows folder of the one program there is.
fn folder(l: &Launcher) -> PathBuf {
    let all: Vec<_> = fs::read_dir(l.store().folders()).unwrap().map(|e| e.unwrap().path()).collect();
    assert_eq!(all.len(), 1, "{all:?}");
    all[0].clone()
}

/// The versions that are unpacked.
fn versions(l: &Launcher) -> Vec<String> {
    let mut all: Vec<_> = fs::read_dir(folder(l).join("drive_c/Program Files/WindowsApps")).map(|x| x.map(|e| e.unwrap().file_name().to_string_lossy().to_string()).collect()).unwrap_or_default();
    all.sort();
    all
}

fn programs(d: &Path) -> Vec<String> {
    lines(d, "calls").into_iter().filter(|c| c.contains("program.exe")).collect()
}

#[test]
fn the_small_installer_brings_the_package() {
    let d = scratch("setup");
    offer(&d, &Change::default(), "Tue");
    let l = rig(&d);
    assert!(l.run(&setup(&d)).unwrap().ok);
    let v = versions(&l);
    assert!(v.len() == 1 && v[0].starts_with("Test.App_1.2.3.4_x64__"), "{v:?}");
    assert!(folder(&l).join("drive_c/Program Files/WindowsApps").join(&v[0]).join("program.exe").is_file());
    assert!(!folder(&l).join("drive_c/nisse-package").exists(), "the download is not kept");
    let asked = lines(&d, "asked");
    let one = asked.iter().find(|a| a.ends_with("https://example.invalid/link")).expect("the maker's address");
    assert!(one.contains("--proto =https") && one.contains("--proto-redir =https"), "{one}");
    let calls = lines(&d, "calls");
    assert!(calls.iter().any(|c| c.contains("webview.exe /silent")) && calls.iter().any(|c| c.starts_with("reg import")), "{calls:?}");
    assert!(calls.last().unwrap().ends_with("program.exe") && !calls.iter().any(|c| c.contains("MSTeamsSetup")), "{calls:?}");
    assert!(lines(&d, "where")[0].ends_with(&v[0]), "it starts in its own folder");
    assert_eq!(lines(&d, "seen"), ["installing 3"], "the panel is told how much has arrived");
    assert!(!d.join("state/windows.status").exists());
}

#[test]
fn a_package_the_person_has_is_not_fetched() {
    let d = scratch("own");
    let l = rig(&d);
    let mine = msix::package(&d.join("Downloads"), &Change::default());
    l.run(&mine).unwrap();
    assert_eq!(versions(&l).len(), 1);
    assert!(!lines(&d, "asked").iter().any(|a| a.ends_with("link")), "{:?}", lines(&d, "asked"));
    assert!(mine.is_file(), "the person's own file stays");
}

#[test]
fn the_same_program_twice_is_one_folder() {
    let d = scratch("twice");
    offer(&d, &Change::default(), "Tue");
    let l = rig(&d);
    l.run(&setup(&d)).unwrap();
    let asked = lines(&d, "asked").len();
    l.run(&msix::package(&d.join("Downloads"), &Change::default())).unwrap();
    l.run(&setup(&d)).unwrap();
    assert_eq!(l.store().programs().len(), 1);
    assert_eq!(versions(&l).len(), 1);
    assert_eq!(programs(&d).len(), 3, "it was opened each time");
    assert_eq!(lines(&d, "asked").len(), asked, "and nothing was fetched again");
}

#[test]
fn a_newer_package_the_person_has_is_taken() {
    let d = scratch("newer");
    let l = rig(&d);
    l.run(&msix::package(&d.join("Downloads"), &Change::default())).unwrap();
    l.run(&msix::package(&d.join("Downloads"), &Change { version: Some("1.10.0.0"), ..Change::default() })).unwrap();
    assert!(programs(&d)[1].contains("Test.App_1.10.0.0_x64"), "10 is more than 2: {:?}", programs(&d));
}

#[test]
fn a_package_that_does_not_pass_leaves_nothing() {
    let d = scratch("bad");
    let l = rig(&d);
    for (what, says) in [("page", "The file is not a Windows package."), ("changed", "program.exe is not what was signed.")] {
        if what == "page" {
            fs::write(d.join("offered"), "<html>Please sign in to the hotel's network.</html>").unwrap();
        } else {
            offer(&d, &Change { flip: Some("program.exe"), ..Change::default() }, "Tue");
        }
        let e = l.run(&setup(&d)).unwrap_err().to_string();
        assert!(e.starts_with("Microsoft Teams could not be installed. ") && e.ends_with(says), "{e}");
        assert!(versions(&l).is_empty() && !folder(&l).join("drive_c/nisse-package").exists());
        assert!(!d.join("state/windows.status").exists());
    }
    assert!(programs(&d).is_empty());
    // and it is no harm to the next try
    offer(&d, &Change::default(), "Wed");
    assert!(l.run(&setup(&d)).unwrap().ok);
}

#[test]
fn another_makers_package_with_the_same_name_is_refused() {
    let d = scratch("maker");
    let l = rig(&d).with_package_root(nisse_msix::MICROSOFT_ROOT.to_vec());
    let e = l.run(&msix::package(&d.join("Downloads"), &Change::default())).unwrap_err().to_string();
    assert!(e.contains("cannot prove who made it"), "{e}");
}

#[test]
fn a_package_nisse_does_not_know_is_refused() {
    let d = scratch("unknown");
    let l = rig(&d);
    let e = l.run(&msix::package(&d.join("Downloads"), &Change { name: Some("Some.Game"), ..Change::default() })).unwrap_err();
    assert_eq!(e.to_string(), "nisse can only install packages it knows, and this is not one of them.");
    assert!(matches!(e, LaunchError::NotAProgram(_)));
}

#[test]
fn without_internet_it_says_so() {
    let d = scratch("offline");
    fs::write(d.join("offline"), "").unwrap();
    assert_eq!(rig(&d).run(&setup(&d)).unwrap_err().to_string(), "Microsoft Teams could not be downloaded. Is this computer online?");
}

#[test]
fn without_nisses_own_wine_it_says_so() {
    let d = scratch("engine");
    let e = rig(&d).without_engine().run(&setup(&d)).unwrap_err();
    assert!(matches!(&e, LaunchError::CannotWork { title, .. } if title == "Microsoft Teams"));
    assert_eq!(e.to_string(), "Microsoft Teams needs a newer nisse.");
    assert!(lines(&d, "asked").is_empty() && !d.join("store/prefixes").exists());
}

/// Teams writes itself into Windows' start menu, and Wine would make a second entry of that.
#[test]
fn it_does_not_get_a_second_entry_from_wine() {
    let d = scratch("second");
    offer(&d, &Change::default(), "Tue");
    let l = rig(&d);
    l.run(&setup(&d)).unwrap();
    l.run_app("Test.App", &[]).unwrap();
    let told = lines(&d, "overrides");
    assert!(!told.is_empty() && told.iter().all(|o| o.split(';').any(|x| x == "winemenubuilder.exe=d")), "{told:?}");
}

/// Installs version 1.2.3.4 and lets it run long enough to be trusted.
fn installed(d: &Path) -> Launcher {
    offer(d, &Change::default(), "Tue");
    let l = rig(d);
    fs::write(d.join("lasts"), "0.8").unwrap();
    l.run(&setup(d)).unwrap();
    fs::remove_file(d.join("lasts")).unwrap();
    assert!(Installed::load(&folder(&l)).unwrap().proven);
    l
}

#[test]
fn it_starts_with_the_link() {
    let d = scratch("link");
    let l = installed(&d);
    assert!(l.run_app("Test.App", &[OsString::from("testlink:/l/meetup-join/a b")]).unwrap().ok);
    assert!(programs(&d)[1].ends_with("program.exe testlink:/l/meetup-join/a b"), "{:?}", programs(&d));
    assert!(matches!(l.run_app("Other.App", &[]), Err(LaunchError::Missing(_))));
}

#[test]
fn a_newer_version_waits_for_the_next_start_and_the_old_one_goes_when_it_ran() {
    let d = scratch("update");
    let l = installed(&d);
    let old = versions(&l)[0].clone();
    // nothing new: the same date is not fetched, another date with the same package changes nothing
    assert!(!l.update_app("Test.App").unwrap());
    offer(&d, &Change::default(), "Wed");
    assert!(!l.update_app("Test.App").unwrap());
    offer(&d, &Change { version: Some("1.2.0.9"), ..Change::default() }, "Thu");
    assert!(!l.update_app("Test.App").unwrap(), "an older one is not taken");
    assert_eq!(versions(&l), [old.clone()]);

    offer(&d, &Change { version: Some("1.2.4.0"), ..Change::default() }, "Fri");
    assert!(l.update_app("Test.App").unwrap());
    let state = Installed::load(&folder(&l)).unwrap();
    assert!(state.current.contains("_1.2.4.0_") && state.previous.as_deref() == Some(old.as_str()) && !state.proven);
    assert_eq!(versions(&l).len(), 2);
    // a start that ends at once has only handed something over: the old version stays
    l.run_app("Test.App", &[]).unwrap();
    assert!(programs(&d).last().unwrap().contains("_1.2.4.0_"));
    assert_eq!(versions(&l).len(), 2);
    fs::write(d.join("lasts"), "0.8").unwrap();
    l.run_app("Test.App", &[]).unwrap();
    assert_eq!(versions(&l), [state.current.clone()]);
    let state = Installed::load(&folder(&l)).unwrap();
    assert!(state.proven && state.previous.is_none());
}

#[test]
fn a_version_that_does_not_start_is_taken_back() {
    let d = scratch("back");
    let l = installed(&d);
    let old = versions(&l)[0].clone();
    offer(&d, &Change { version: Some("2.0.0.0"), ..Change::default() }, "Fri");
    assert!(l.update_app("Test.App").unwrap());
    fs::write(d.join("ends-_2.0.0.0_"), "3").unwrap();
    assert!(!l.run_app("Test.App", &[]).unwrap().ok, "once can be chance");
    let before = programs(&d).len();
    assert!(l.run_app("Test.App", &[]).unwrap().ok, "twice is not, and the person gets the one before");
    assert_eq!(programs(&d).len(), before + 2);
    assert_eq!(versions(&l), [old.clone()]);
    let state = Installed::load(&folder(&l)).unwrap();
    assert!(state.current == old && state.proven && state.refused.len() == 1, "{state:?}");
    offer(&d, &Change { version: Some("2.0.0.0"), ..Change::default() }, "Sat");
    assert!(!l.update_app("Test.App").unwrap(), "it is not taken a second time");
    let log = fs::read_to_string(d.join("audit.jsonl")).unwrap();
    for step in ["\"installed\"", "\"updated\"", "\"went back\""] {
        assert!(log.contains(step), "{step} is not in the audit log: {log}");
    }
}

#[test]
fn the_only_version_there_is_is_never_taken_away() {
    let d = scratch("only");
    offer(&d, &Change::default(), "Tue");
    let l = rig(&d);
    fs::write(d.join("ends-_1.2.3.4_"), "3").unwrap();
    for _ in 0..4 {
        assert!(!l.run(&setup(&d)).unwrap().ok);
    }
    assert_eq!(versions(&l).len(), 1);
}

#[test]
fn it_asks_once_a_day_and_only_while_it_runs() {
    let d = scratch("daily");
    let l = installed(&d).with_clock(|| NOW.load(Ordering::SeqCst));
    let heads = || lines(&d, "asked").iter().filter(|a| a.contains("--head")).count();
    fs::write(d.join("lasts"), "1").unwrap();
    let first = heads();
    l.run_app("Test.App", &[]).unwrap();
    assert_eq!(heads(), first, "it was installed today");
    NOW.fetch_add(DAY + 1, Ordering::SeqCst);
    offer(&d, &Change { version: Some("1.3.0.0"), ..Change::default() }, "Fri");
    l.run_app("Test.App", &[]).unwrap();
    assert_eq!(heads(), first + 1);
    assert_eq!(versions(&l).len(), 2, "the new one is there for the next start");
    l.run_app("Test.App", &[]).unwrap();
    assert_eq!(heads(), first + 1, "not twice a day");
}

#[test]
fn no_internet_changes_nothing() {
    let d = scratch("later");
    let l = installed(&d);
    let mut before = Installed::load(&folder(&l)).unwrap();
    fs::write(d.join("offline"), "").unwrap();
    assert!(!l.update_app("Test.App").unwrap());
    let after = Installed::load(&folder(&l)).unwrap();
    before.asked_at = after.asked_at;
    assert_eq!(before, after);
    assert!(!folder(&l).join("drive_c/nisse-package").exists());
}

#[test]
fn an_update_that_does_not_pass_leaves_the_one_that_works() {
    let d = scratch("badupdate");
    let l = installed(&d);
    let before = versions(&l);
    offer(&d, &Change { version: Some("3.0.0.0"), flip: Some("Assets/large.bin"), ..Change::default() }, "Fri");
    assert!(!l.update_app("Test.App").unwrap_or(false));
    assert_eq!(versions(&l), before);
    assert!(l.run_app("Test.App", &[]).unwrap().ok);
}

#[test]
fn it_is_in_the_menu_once_and_opens_its_links() {
    let d = scratch("menu");
    let l = installed(&d);
    l.run(&setup(&d)).unwrap();
    let apps: Vec<_> = fs::read_dir(d.join("data/applications")).unwrap().map(|e| e.unwrap().path()).collect();
    assert_eq!(apps, [d.join("data/applications/nisse-app-Test.App.desktop")]);
    let entry = fs::read_to_string(&apps[0]).unwrap();
    for line in ["[Desktop Entry]", "Type=Application", "Name=Microsoft Teams", "Exec=/usr/bin/nisse-win-run --app Test.App %u", "MimeType=x-scheme-handler/testlink;", "StartupWMClass=program.exe", "Terminal=false"] {
        assert!(entry.lines().any(|l| l == line), "{line} is not in {entry}");
    }
    assert!(!entry.contains("tel"), "only the links the recipe names");
    let icon = entry.lines().find_map(|l| l.strip_prefix("Icon=")).unwrap();
    assert_eq!(fs::read(icon).unwrap(), b"not really a picture");
}

#[test]
fn the_recipe_that_ships_is_sound() {
    let list = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-recipes.toml");
    let all = nisse_winrun::recipe::Recipes::load(&list);
    let d = scratch("ships");
    let r = all.find(&setup(&d)).expect("Microsoft's small installer");
    assert!(std::ptr::eq(r, all.for_package("MSTeams").expect("the package")));
    let p = r.package.as_ref().unwrap();
    assert_eq!((p.program.as_str(), p.links.as_slice()), ("ms-teams.exe", ["msteams".to_string()].as_slice()));
    assert_eq!(p.url, "https://go.microsoft.com/fwlink/?linkid=2196106");
}

/// The new Outlook (N-927m): its own recipe, apart from the classic one's, which comes with Office. It can be chosen for mail links; the choice stays the person's.
#[test]
fn the_new_outlook_has_a_recipe() {
    let all = nisse_winrun::recipe::Recipes::load(&Path::new(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-recipes.toml"));
    let r = all.for_package("Microsoft.OutlookForWindows").expect("the package");
    assert_eq!((r.id.as_str(), r.title.as_str(), r.product.as_str()), ("outlook-new", "Outlook (new)", "Microsoft Outlook Installer"));
    assert_eq!(r.file, "xpdBootstrapper.exe", "what Microsoft's small Setup.exe calls itself");
    let p = r.package.as_ref().unwrap();
    assert_eq!((p.program.as_str(), p.links.as_slice()), ("olk.exe", ["ms-outlook".to_string(), "mailto".to_string()].as_slice()));
    assert!(p.icon.starts_with("assets/"), "the folder is written small in the package, and that matters here");
    assert!(r.install.iter().any(|i| i.url.contains("2124703")), "WebView2");
}
