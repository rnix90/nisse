// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927b: the prefix store. One Wine prefix per Windows program, each a copy of a clean template (a reflink copy where the file system has them), and a record of
//! what worked for each program. The template here is made by a stand-in, not by Wine; the real one is the `--ignored` test at the end.
use std::cell::Cell;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;

use nisse_prefix::{CopyKind, PrefixError, Store, TemplateMaker};

/// A folder on the file system the tests run from (the target folder: btrfs in the build VM).
fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("prefix-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn fs_type(dir: &Path) -> String {
    let out = Command::new("stat").args(["-f", "-c", "%T"]).arg(dir).output().unwrap();
    String::from_utf8_lossy(&out.stdout).trim().to_string()
}

/// A stand-in for `wineboot -u`: writes a small prefix.
struct Fake {
    runs: Cell<u32>,
    fail: bool,
    megabytes: usize,
}

impl Fake {
    fn new() -> Fake {
        Fake { runs: Cell::new(0), fail: false, megabytes: 0 }
    }
}

impl TemplateMaker for Fake {
    fn make(&self, dir: &Path) -> Result<(), String> {
        self.runs.set(self.runs.get() + 1);
        fs::create_dir_all(dir.join("drive_c/windows/system32")).unwrap();
        fs::write(dir.join("system.reg"), "WINE REGISTRY Version 2\n").unwrap();
        fs::write(dir.join("drive_c/windows/system32/kernel32.dll"), vec![7u8; 4096]).unwrap();
        if self.megabytes > 0 {
            fs::write(dir.join("drive_c/windows/system32/big.dll"), vec![1u8; self.megabytes * 1024 * 1024]).unwrap();
        }
        std::os::unix::fs::symlink("drive_c", dir.join("dosdevices_c")).unwrap();
        if self.fail {
            return Err("wineboot failed".into());
        }
        Ok(())
    }
}

fn exe(n: &str) -> PathBuf {
    PathBuf::from(format!("/home/user/Downloads/{n}.exe"))
}

#[test]
fn a_programs_id_is_stable_ascii_and_tells_two_paths_apart() {
    let a = Store::program_id(&exe("Setup"));
    assert_eq!(a, Store::program_id(&exe("Setup")), "the same path gives the same id");
    assert_ne!(a, Store::program_id(Path::new("/home/user/Other/Setup.exe")), "the same name in another folder is another program");
    assert!(a.is_ascii() && !a.contains('/') && !a.contains(' ') && !a.contains(".."), "{a}");
    assert!(a.starts_with("setup-"), "readable first: {a}");
    let odd = Store::program_id(Path::new("/home/user/Spiel \u{e4}\u{f6}/My Game (2) v1.0.exe"));
    assert!(odd.is_ascii() && !odd.contains('/') && !odd.contains(' '), "{odd}");
    assert!(odd.len() < 64, "{odd}");
}

#[test]
fn the_default_root_is_in_the_persons_home() {
    assert_eq!(Store::root_from(Some("/home/u/.local/share"), Some("/home/u")), PathBuf::from("/home/u/.local/share/nisse/windows"));
    assert_eq!(Store::root_from(None, Some("/home/u")), PathBuf::from("/home/u/.local/share/nisse/windows"));
    assert_eq!(Store::root_from(Some(""), Some("/home/u")), PathBuf::from("/home/u/.local/share/nisse/windows"), "an empty XDG value counts as unset");
    // Wine refuses a prefix under /tmp that the person does not own
    assert!(!Store::root_from(None, None).starts_with("/tmp"));
}

#[test]
fn there_is_no_prefix_without_a_template() {
    let store = Store::new(scratch("none"));
    assert!(!store.has_template());
    assert!(matches!(store.prefix_for(&exe("a")), Err(PrefixError::NoTemplate)));
}

#[test]
fn the_template_is_made_once_and_a_failed_one_leaves_nothing_behind() {
    let store = Store::new(scratch("template"));
    let fake = Fake::new();
    store.ensure_template(&fake).unwrap();
    assert!(store.has_template());
    store.ensure_template(&fake).unwrap();
    assert_eq!(fake.runs.get(), 1, "a template that is there is not made again");

    let broken = Store::new(scratch("template-fail"));
    let bad = Fake { fail: true, ..Fake::new() };
    assert!(matches!(broken.ensure_template(&bad), Err(PrefixError::Template(_))));
    assert!(!broken.has_template(), "a half-made template is not a template");
    assert!(!broken.root().join("template").exists() && !broken.root().join("template.tmp").exists(), "no partial folder");
    // and it can be tried again
    broken.ensure_template(&Fake::new()).unwrap();
    assert!(broken.has_template());
}

#[test]
fn a_programs_prefix_is_a_copy_of_the_template_and_stays_its_own() {
    let store = Store::new(scratch("copy"));
    store.ensure_template(&Fake::new()).unwrap();
    let a = store.prefix_for(&exe("a")).unwrap();
    assert!(a.created);
    assert!(a.dir.join("system.reg").is_file() && a.dir.join("drive_c/windows/system32/kernel32.dll").is_file());
    assert!(fs::symlink_metadata(a.dir.join("dosdevices_c")).unwrap().file_type().is_symlink(), "links stay links");
    let again = store.prefix_for(&exe("a")).unwrap();
    assert!(!again.created && again.dir == a.dir, "the same program gets the same prefix");
    let b = store.prefix_for(&exe("b")).unwrap();
    assert_ne!(a.dir, b.dir);
    // a change in one prefix reaches neither the template nor another prefix
    fs::write(a.dir.join("system.reg"), "changed").unwrap();
    assert_eq!(fs::read_to_string(b.dir.join("system.reg")).unwrap(), "WINE REGISTRY Version 2\n");
    assert_eq!(fs::read_to_string(store.root().join("template/system.reg")).unwrap(), "WINE REGISTRY Version 2\n");
    assert!(a.dir.starts_with(store.root().join("prefixes")));
}

#[test]
fn a_prefix_that_was_only_half_copied_is_not_used() {
    let store = Store::new(scratch("half"));
    store.ensure_template(&Fake::new()).unwrap();
    // a leftover of a copy that was cut short: its temporary folder, no finished prefix
    let id = Store::program_id(&exe("a"));
    fs::create_dir_all(store.root().join("prefixes").join(format!("{id}.tmp"))).unwrap();
    fs::write(store.root().join("prefixes").join(format!("{id}.tmp")).join("junk"), "x").unwrap();
    let a = store.prefix_for(&exe("a")).unwrap();
    assert!(a.created && !a.dir.join("junk").exists());
}

#[test]
fn on_btrfs_the_copy_is_a_reflink_and_a_second_prefix_takes_under_a_second() {
    let dir = scratch("btrfs");
    if fs_type(&dir) != "btrfs" {
        eprintln!("skipped: {} is not btrfs", dir.display());
        return;
    }
    let store = Store::new(dir);
    store.ensure_template(&Fake { megabytes: 300, ..Fake::new() }).unwrap();
    let first = store.prefix_for(&exe("a")).unwrap();
    assert_eq!(first.copy, Some(CopyKind::Reflink));
    let started = std::time::Instant::now();
    let second = store.prefix_for(&exe("b")).unwrap();
    let took = started.elapsed();
    assert_eq!(second.copy, Some(CopyKind::Reflink));
    assert!(took.as_secs_f64() < 1.0, "a second prefix of 300 MB took {took:?}");
}

#[test]
fn without_reflinks_the_copy_is_plain_and_the_number_of_prefixes_is_capped_with_a_plain_notice() {
    let shm = PathBuf::from("/dev/shm");
    if !shm.is_dir() || fs_type(&shm) == "btrfs" {
        eprintln!("skipped: no /dev/shm without reflinks");
        return;
    }
    let dir = shm.join(format!("nisse-prefix-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    let store = Store::new(dir.clone()).with_max_plain(2);
    store.ensure_template(&Fake::new()).unwrap();
    let a = store.prefix_for(&exe("a")).unwrap();
    assert_eq!(a.copy, Some(CopyKind::Plain));
    store.prefix_for(&exe("b")).unwrap();
    let err = store.prefix_for(&exe("c")).unwrap_err();
    match err {
        PrefixError::TooManyPlainCopies { notice, max } => {
            assert_eq!(max, 2);
            assert!(notice.ends_with('.') && notice.is_ascii() && notice.len() < 160, "{notice}");
            assert!(notice.contains('2'), "{notice}");
        }
        other => panic!("{other:?}"),
    }
    // a copy for another engine is a full copy too, and counts
    store.note_run(&exe("a"), "wine", true, 1).unwrap();
    assert!(matches!(store.prefix_for_engine(&exe("a"), "proton-ge"), Err(PrefixError::TooManyPlainCopies { .. })));
    // programs that have a prefix keep it
    assert!(!store.prefix_for(&exe("a")).unwrap().created);
    let _ = fs::remove_dir_all(dir);
}

#[test]
fn the_last_worked_record_survives_a_restart_and_picks_the_newest_success() {
    let root = scratch("record");
    let p = exe("game");
    {
        let store = Store::new(root.clone());
        assert!(store.record(&p).runs.is_empty(), "a program never run has an empty record");
        store.note_run(&p, "wine", true, 100).unwrap();
        store.note_run(&p, "proton-ge", false, 200).unwrap();
        store.note_run(&p, "proton-ge", true, 300).unwrap();
        store.note_run(&p, "wine", false, 400).unwrap();
    }
    let store = Store::new(root);
    let r = store.record(&p);
    assert_eq!(r.runs.len(), 4);
    assert_eq!(r.program, p.display().to_string());
    let w = store.last_worked(&p).expect("a run worked");
    assert_eq!((w.runner.as_str(), w.at), ("proton-ge", 300), "the newest run that worked, not the newest run");
    assert!(store.last_worked(&exe("never")).is_none());
}

#[test]
fn the_record_keeps_the_last_twenty_runs_and_the_fixes_that_worked() {
    let store = Store::new(scratch("cap"));
    let p = exe("many");
    for i in 0..30u64 {
        store.note_run(&p, "wine", i % 2 == 0, i).unwrap();
    }
    let r = store.record(&p);
    assert_eq!(r.runs.len(), 20);
    assert_eq!(r.runs.last().unwrap().at, 29, "newest last");
    assert_eq!(r.runs.first().unwrap().at, 10);
    store.note_fix(&p, "winetricks vcrun2019", "the program asked for MSVCP140.dll", 500).unwrap();
    store.note_fix(&p, "winetricks vcrun2019", "the program asked for MSVCP140.dll", 600).unwrap();
    let r = store.record(&p);
    assert_eq!(r.fixes.len(), 1, "the same fix is kept once");
    assert_eq!(r.fixes[0].what, "winetricks vcrun2019");
    assert_eq!(r.runs.len(), 20, "a fix does not disturb the runs");
}

#[test]
fn a_damaged_record_is_set_aside_not_a_crash_and_nothing_temporary_is_left() {
    let store = Store::new(scratch("damaged"));
    let p = exe("x");
    store.note_run(&p, "wine", true, 1).unwrap();
    let path = store.record_path(&p);
    fs::write(&path, "{ not json").unwrap();
    assert!(store.record(&p).runs.is_empty(), "a record that cannot be read counts as empty");
    store.note_run(&p, "wine", true, 2).unwrap();
    assert_eq!(store.record(&p).runs.len(), 1);
    let names: Vec<String> = fs::read_dir(path.parent().unwrap()).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().to_string()).collect();
    assert!(names.iter().any(|n| n.ends_with(".bad")), "the damaged file is kept for a look: {names:?}");
    assert!(!names.iter().any(|n| n.ends_with(".tmp")), "no temporary file is left: {names:?}");
}

#[test]
fn removing_a_program_removes_its_prefix_and_its_record_and_nothing_else() {
    let store = Store::new(scratch("remove"));
    store.ensure_template(&Fake::new()).unwrap();
    let (a, b) = (exe("a"), exe("b"));
    let pa = store.prefix_for(&a).unwrap();
    let pb = store.prefix_for(&b).unwrap();
    store.note_run(&a, "wine", true, 1).unwrap();
    store.note_run(&b, "wine", true, 1).unwrap();
    store.remove(&a).unwrap();
    assert!(!pa.dir.exists() && !store.record_path(&a).exists());
    assert!(pb.dir.exists() && store.record_path(&b).exists() && store.has_template());
    store.remove(&a).unwrap(); // removing what is not there is fine
}

#[test]
fn the_list_names_every_program_with_a_prefix() {
    let store = Store::new(scratch("list"));
    store.ensure_template(&Fake::new()).unwrap();
    assert!(store.programs().is_empty());
    store.prefix_for(&exe("a")).unwrap();
    store.note_run(&exe("a"), "wine", true, 1).unwrap();
    store.prefix_for(&exe("b")).unwrap();
    let mut names: Vec<String> = store.programs().into_iter().map(|p| p.program).collect();
    names.sort();
    assert_eq!(names, vec![exe("a").display().to_string(), exe("b").display().to_string()]);
}

/// The real template: `wineboot -u` into a fresh prefix, then a second prefix of it. Run in the build VM with Wine installed:
/// cargo test -p nisse-prefix -- --ignored
#[test]
#[ignore]
fn the_real_wineboot_makes_a_template_and_a_second_prefix_takes_under_a_second() {
    use nisse_prefix::WineBoot;
    let dir = scratch("real");
    let store = Store::new(dir);
    let started = std::time::Instant::now();
    store.ensure_template(&WineBoot::new()).unwrap();
    eprintln!("template took {:?}", started.elapsed());
    let a = store.prefix_for(&exe("a")).unwrap();
    assert!(a.dir.join("system.reg").is_file());
    let started = std::time::Instant::now();
    let b = store.prefix_for(&exe("b")).unwrap();
    let took = started.elapsed();
    eprintln!("second prefix took {took:?} ({:?})", b.copy);
    if fs_type(store.root()) == "btrfs" {
        assert!(took.as_secs_f64() < 1.0, "{took:?}");
    }
    // and Wine runs a Windows command in the copy
    let out = Command::new("wine").args(["cmd", "/c", "echo", "copied-prefix-works"]).env("WINEPREFIX", &b.dir).env("WINEDEBUG", "-all").output().unwrap();
    assert!(String::from_utf8_lossy(&out.stdout).contains("copied-prefix-works"), "{}", String::from_utf8_lossy(&out.stderr));
}

/// A maker that takes a while, so that a second caller really does arrive while the first is still building.
struct Slow(std::sync::atomic::AtomicU32);

impl TemplateMaker for Slow {
    fn make(&self, dir: &Path) -> Result<(), String> {
        self.0.fetch_add(1, std::sync::atomic::Ordering::SeqCst);
        std::thread::sleep(std::time::Duration::from_millis(400));
        fs::write(dir.join("system.reg"), "WINE REGISTRY Version 2\n").map_err(|e| e.to_string())
    }
}

#[test]
fn two_callers_at_once_make_the_template_once() {
    let root = scratch("race");
    let maker = std::sync::Arc::new(Slow(Default::default()));
    let threads: Vec<_> = (0..3)
        .map(|_| {
            let (root, maker) = (root.clone(), maker.clone());
            std::thread::spawn(move || Store::new(root).ensure_template(&*maker).map_err(|e| e.to_string()))
        })
        .collect();
    for t in threads {
        t.join().unwrap().unwrap();
    }
    assert_eq!(maker.0.load(std::sync::atomic::Ordering::SeqCst), 1, "three double-clicks on a fresh computer build the template once");
    assert!(Store::new(root.clone()).has_template());
    assert!(!root.join("template.lock").exists(), "the lock is let go");
}

#[test]
fn a_lock_left_by_a_crashed_run_is_broken_after_a_while() {
    let root = scratch("stale");
    fs::create_dir_all(root.join("template.lock")).unwrap();
    let store = Store::new(root.clone()).with_lock_stale(std::time::Duration::from_millis(0));
    store.ensure_template(&Fake::new()).unwrap();
    assert!(store.has_template());
    assert!(!root.join("template.lock").exists());
}

#[test]
fn a_failed_template_lets_go_of_the_lock() {
    let root = scratch("faillock");
    let store = Store::new(root.clone());
    assert!(store.ensure_template(&Fake { fail: true, ..Fake::new() }).is_err());
    assert!(!root.join("template.lock").exists());
}

// ---- N-927k: a folder per engine

#[test]
fn a_folder_from_before_there_were_engines_belongs_to_the_one_the_program_worked_with() {
    let dir = scratch("legacy");
    let store = Store::new(dir.join("s"));
    store.ensure_template(&Fake::new()).unwrap();
    let e = exe("old.exe");
    let base = store.prefix_for(&e).unwrap().dir;
    store.note_run(&e, "wine", false, 1).unwrap();
    store.note_run(&e, "proton-ge", true, 2).unwrap();
    assert_eq!(store.prefix_for_engine(&e, "proton-ge").unwrap().dir, base, "the engine it works with keeps it");
    let other = store.prefix_for_engine(&e, "wine").unwrap();
    assert!(other.created && other.dir != base);
    assert_eq!(store.prefix_for_engine(&e, "wine").unwrap().dir, other.dir, "and the copy is used from then on");
    assert_eq!(store.programs().len(), 1, "one program, whatever it has folders for");
    store.remove(&e).unwrap();
    assert!(!base.exists() && !other.dir.exists(), "removing the program takes all of them");
}

#[test]
fn a_program_that_never_worked_starts_clean_under_the_next_engine() {
    let dir = scratch("clean");
    let store = Store::new(dir.join("s"));
    store.ensure_template(&Fake::new()).unwrap();
    let e = exe("half.exe");
    let first = store.prefix_for_engine(&e, "wine").unwrap().dir;
    fs::write(first.join("half-installed"), "x").unwrap();
    store.note_run(&e, "wine", false, 1).unwrap();
    assert!(!store.prefix_for_engine(&e, "proton-ge").unwrap().dir.join("half-installed").exists());
}

/// A Wine in a folder of its own whose `wineboot` is SCRIPT; every call of it and of its server is noted.
#[cfg(unix)]
fn engine(name: &str, script: &str) -> (PathBuf, nisse_prefix::WineBoot) {
    use std::os::unix::fs::PermissionsExt;
    let d = scratch(name);
    fs::create_dir_all(d.join("bin")).unwrap();
    for (file, body) in [("wineboot", script), ("wineserver", "[ \"$1\" = -k ] && touch \"$D/killed\"")] {
        let path = d.join("bin").join(file);
        fs::write(&path, format!("#!/bin/bash\nD='{}'; echo \"{file} $* [$WINEDLLOVERRIDES]\" >> \"$D/calls\"\n{body}\nexit 0\n", d.display())).unwrap();
        fs::set_permissions(&path, fs::Permissions::from_mode(0o755)).unwrap();
    }
    let boot = nisse_prefix::WineBoot::of(&d).with_limit(std::time::Duration::from_secs(1));
    (d, boot)
}

/// Fedora's Wine asked for a Mono it did not find, in a window nobody saw, and nisse waited for the answer without end (2026-12-29).
#[cfg(unix)]
#[test]
fn a_wine_that_waits_for_an_answer_is_started_again_so_that_it_cannot_ask() {
    let (d, boot) = engine("asks", "case \"$WINEDLLOVERRIDES\" in *mscoree*) echo x > \"$WINEPREFIX/system.reg\" ;; *) touch \"$WINEPREFIX/half\"; exec sleep 60 ;; esac");
    let dir = d.join("prefix");
    fs::create_dir_all(&dir).unwrap();
    let began = std::time::Instant::now();
    boot.make(&dir).unwrap();
    assert!(began.elapsed().as_secs() < 20);
    assert!(dir.join("system.reg").is_file() && !dir.join("half").exists(), "what the first one left is gone");
    let calls = fs::read_to_string(d.join("calls")).unwrap();
    assert_eq!(calls.lines().filter(|l| l.starts_with("wineboot")).count(), 2, "{calls}");
    assert!(d.join("killed").exists(), "its server is ended: {calls}");
    assert!(calls.lines().filter(|l| l.starts_with("wineboot")).all(|l| l.contains("winemenubuilder.exe=d")), "{calls}");
}

#[cfg(unix)]
#[test]
fn a_wine_that_never_ends_is_an_error_and_not_a_wait_without_end() {
    let (d, boot) = engine("hangs", "exec sleep 60");
    let dir = d.join("prefix");
    fs::create_dir_all(&dir).unwrap();
    let e = boot.make(&dir).unwrap_err();
    assert!(e.contains("did not finish"), "{e}");
}

#[cfg(unix)]
#[test]
fn a_wine_that_asks_nothing_is_started_once() {
    let (d, boot) = engine("fine", "echo x > \"$WINEPREFIX/system.reg\"");
    let dir = d.join("prefix");
    fs::create_dir_all(&dir).unwrap();
    boot.make(&dir).unwrap();
    let calls = fs::read_to_string(d.join("calls")).unwrap();
    assert_eq!(calls.lines().filter(|l| l.starts_with("wineboot")).count(), 1, "{calls}");
    assert!(!calls.contains("mscoree"), "{calls}");
}

#[test]
fn a_record_from_before_loads_and_names_no_folders() {
    let dir = scratch("oldrecord");
    let store = Store::new(dir.join("s"));
    let e = exe("r.exe");
    fs::create_dir_all(store.record_path(&e).parent().unwrap()).unwrap();
    fs::write(store.record_path(&e), r#"{"program":"/x/r.exe","id":"r","runs":[{"at":1,"runner":"wine","ok":true}],"fixes":[],"tried":[]}"#).unwrap();
    let r = store.record(&e);
    assert!(r.engine_dirs.is_empty() && r.runs.len() == 1);
}
