// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927c: the launcher. A double-click on a .exe, .msi, .lnk or .bat gives the file to `nisse-win-run`, which finds or makes the program's own prefix and runs the file
//! in it through the runner that the record or the rule picks, and notes how it went. Here the runners are stand-in scripts that write down how they were called.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Arc;

use nisse_prefix::{Store, TemplateMaker};
use nisse_winrun::{Kind, LaunchError, Launcher, Runner};

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("winrun-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

struct Maker(Arc<AtomicU32>);

impl TemplateMaker for Maker {
    fn make(&self, dir: &Path) -> Result<(), String> {
        self.0.fetch_add(1, Ordering::SeqCst);
        fs::write(dir.join("system.reg"), "WINE REGISTRY Version 2\n").map_err(|e| e.to_string())
    }
}

/// A runner that writes its arguments and the variables that matter to `<name>.called`, prints a line, and exits with the code in its CODE file (default 0).
fn runner_script(dir: &Path, name: &str) -> PathBuf {
    let path = dir.join(name);
    let body = format!(
        "#!/bin/sh\n{{ echo \"ARGS:$*\"; echo \"WINEPREFIX=$WINEPREFIX\"; echo \"PROTONPATH=$PROTONPATH\"; echo \"GAMEID=$GAMEID\"; echo \"UMU_RUNTIME_UPDATE=$UMU_RUNTIME_UPDATE\"; }} > \"{d}/{name}.called\"\necho \"hello from {name}\"\necho \"a warning\" >&2\ncode=0; [ -f \"{d}/CODE\" ] && code=$(cat \"{d}/CODE\")\nexit $code\n",
        d = dir.display()
    );
    fs::write(&path, body).unwrap();
    fs::set_permissions(&path, fs::Permissions::from_mode(0o755)).unwrap();
    path
}

struct Rig {
    dir: PathBuf,
    made: Arc<AtomicU32>,
    launcher: Launcher,
}

fn rig(name: &str) -> Rig {
    let dir = scratch(name);
    let made = Arc::new(AtomicU32::new(0));
    let wine = runner_script(&dir, "wine");
    let umu = runner_script(&dir, "umu-run");
    let launcher = Launcher::new(Store::new(dir.join("store")))
        .with_wine(wine)
        .with_umu(umu)
        .with_proton(dir.join("GE-Proton-test"))
        .with_state_dir(dir.join("state"))
        .with_maker(Box::new(Maker(made.clone())))
        .with_clock(|| 1000);
    Rig { dir, made, launcher }
}

fn program(dir: &Path, name: &str) -> PathBuf {
    let p = dir.join("Downloads").join(name);
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    fs::write(&p, "MZ not really a program").unwrap();
    p
}

fn called(dir: &Path, name: &str) -> String {
    fs::read_to_string(dir.join(format!("{name}.called"))).unwrap_or_default()
}

#[test]
fn the_kind_of_a_file_comes_from_its_extension_in_any_case() {
    assert_eq!(Kind::of(Path::new("/a/Setup.EXE")), Some(Kind::Exe));
    assert_eq!(Kind::of(Path::new("/a/x.msi")), Some(Kind::Msi));
    assert_eq!(Kind::of(Path::new("/a/x.Lnk")), Some(Kind::Lnk));
    assert_eq!(Kind::of(Path::new("/a/x.bat")), Some(Kind::Bat));
    assert_eq!(Kind::of(Path::new("/a/x.cmd")), Some(Kind::Bat));
    assert_eq!(Kind::of(Path::new("/a/x.txt")), None);
    assert_eq!(Kind::of(Path::new("/a/noext")), None);
}

#[test]
fn an_exe_runs_through_wine_in_its_own_prefix() {
    let r = rig("exe");
    let exe = program(&r.dir, "Game Setup.exe");
    let out = r.launcher.run(&exe).unwrap();
    assert_eq!(out.runner, Runner::Wine);
    assert!(out.ok && out.prefix_created);
    let c = called(&r.dir, "wine");
    assert!(c.contains(&format!("ARGS:{}", exe.canonicalize().unwrap().display())), "{c}");
    let prefix = r.launcher.store().prefix_for(&exe.canonicalize().unwrap()).unwrap().dir;
    assert!(c.contains(&format!("WINEPREFIX={}", prefix.display())), "{c}");
    assert!(prefix.join("system.reg").is_file(), "the prefix is a copy of the template");
    assert_eq!(r.made.load(Ordering::SeqCst), 1);
}

#[test]
fn the_other_kinds_go_to_wines_own_helpers() {
    let r = rig("kinds");
    for (name, want) in [("a.msi", "msiexec /i "), ("b.lnk", "start /unix "), ("c.bat", "cmd /c "), ("d.cmd", "cmd /c ")] {
        let f = program(&r.dir, name);
        r.launcher.run(&f).unwrap();
        let c = called(&r.dir, "wine");
        assert!(c.contains(&format!("ARGS:{want}{}", f.canonicalize().unwrap().display())), "{name}: {c}");
    }
}

#[test]
fn every_program_has_its_own_prefix_and_the_template_is_made_once() {
    let r = rig("own");
    let (a, b) = (program(&r.dir, "a.exe"), program(&r.dir, "b.exe"));
    r.launcher.run(&a).unwrap();
    let ca = called(&r.dir, "wine");
    r.launcher.run(&b).unwrap();
    let cb = called(&r.dir, "wine");
    let prefix_of = |c: &str| c.lines().find(|l| l.starts_with("WINEPREFIX=")).unwrap().to_string();
    assert_ne!(prefix_of(&ca), prefix_of(&cb));
    let again = r.launcher.run(&a).unwrap();
    assert!(!again.prefix_created, "the second run of a program reuses its prefix");
    assert_eq!(prefix_of(&called(&r.dir, "wine")), prefix_of(&ca));
    assert_eq!(r.made.load(Ordering::SeqCst), 1);
}

#[test]
fn what_the_runner_printed_goes_to_a_log_the_doctor_can_read() {
    let r = rig("log");
    let exe = program(&r.dir, "a.exe");
    let out = r.launcher.run(&exe).unwrap();
    let log = fs::read_to_string(&out.log).unwrap();
    assert!(log.contains("hello from wine") && log.contains("a warning"), "both streams: {log}");
    assert!(out.log.starts_with(r.dir.join("state")), "{}", out.log.display());
}

#[test]
fn a_run_is_noted_in_the_record_worked_or_not() {
    let r = rig("record");
    let exe = program(&r.dir, "a.exe");
    r.launcher.run(&exe).unwrap();
    fs::write(r.dir.join("CODE"), "3").unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert!(!out.ok && out.exit_code == Some(3));
    let rec = r.launcher.store().record(&exe.canonicalize().unwrap());
    assert_eq!(rec.runs.len(), 2);
    assert!(rec.runs[0].ok && !rec.runs[1].ok);
    assert_eq!(rec.runs[0].at, 1000);
    assert_eq!(rec.runs[0].runner, "wine");
}

#[test]
fn the_runner_that_worked_last_is_the_one_used_next() {
    let r = rig("pick");
    let exe = program(&r.dir, "game.exe");
    let canon = exe.canonicalize().unwrap();
    r.launcher.store().ensure_template(&Maker(r.made.clone())).unwrap();
    r.launcher.store().note_run(&canon, "wine", false, 10).unwrap();
    r.launcher.store().note_run(&canon, "proton-ge", true, 20).unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert_eq!(out.runner, Runner::ProtonGe);
    let c = called(&r.dir, "umu-run");
    assert!(c.contains(&format!("ARGS:{}", canon.display())), "{c}");
    assert!(c.contains(&format!("PROTONPATH={}", r.dir.join("GE-Proton-test").display())), "{c}");
    assert!(c.contains("GAMEID=umu-0"), "no database entry for a program that is not a known game: {c}");
    assert!(c.contains("UMU_RUNTIME_UPDATE=0"), "a launch must not go and look for a newer runtime: {c}");
    let prefix = r.launcher.store().prefix_for(&canon).unwrap().dir;
    assert!(c.contains(&format!("WINEPREFIX={}", prefix.display())), "{c}");
    assert!(called(&r.dir, "wine").is_empty(), "wine was not used");
}

#[test]
fn with_no_record_the_rule_picks_wine() {
    let r = rig("rule");
    let exe = program(&r.dir, "x.exe");
    assert_eq!(r.launcher.runner_for(&exe.canonicalize().unwrap()), Runner::Wine);
    // a record of a runner this build does not know is ignored, not obeyed
    r.launcher.store().ensure_template(&Maker(r.made.clone())).unwrap();
    r.launcher.store().note_run(&exe.canonicalize().unwrap(), "something-new", true, 5).unwrap();
    assert_eq!(r.launcher.runner_for(&exe.canonicalize().unwrap()), Runner::Wine);
}

#[test]
fn a_file_that_is_not_a_windows_program_or_is_missing_is_refused_in_a_plain_sentence() {
    let r = rig("refuse");
    let txt = program(&r.dir, "notes.txt");
    match r.launcher.run(&txt) {
        Err(LaunchError::NotAProgram(msg)) => assert!(msg.ends_with('.') && msg.is_ascii(), "{msg}"),
        other => panic!("{other:?}"),
    }
    match r.launcher.run(&r.dir.join("gone.exe")) {
        Err(LaunchError::Missing(msg)) => assert!(msg.ends_with('.'), "{msg}"),
        other => panic!("{other:?}"),
    }
    assert_eq!(r.made.load(Ordering::SeqCst), 0, "nothing was prepared for a file that was refused");
}

#[test]
fn a_relative_path_is_made_absolute_so_the_program_is_the_same_one() {
    let r = rig("rel");
    let exe = program(&r.dir, "rel.exe");
    let cwd = std::env::current_dir().unwrap();
    std::env::set_current_dir(exe.parent().unwrap()).unwrap();
    let out = r.launcher.run(Path::new("rel.exe"));
    std::env::set_current_dir(cwd).unwrap();
    out.unwrap();
    assert!(called(&r.dir, "wine").contains(&format!("ARGS:{}", exe.canonicalize().unwrap().display())));
}

#[test]
fn while_the_template_is_made_the_status_says_so_and_it_is_gone_after() {
    let dir = scratch("status");
    let state = dir.join("state");
    struct Watch(PathBuf);
    impl TemplateMaker for Watch {
        fn make(&self, d: &Path) -> Result<(), String> {
            let said = fs::read_to_string(&self.0).map_err(|e| format!("no status while making: {e}"))?;
            if said.trim() != "preparing" {
                return Err(format!("status was {said:?}"));
            }
            fs::write(d.join("system.reg"), "x").map_err(|e| e.to_string())
        }
    }
    let launcher = Launcher::new(Store::new(dir.join("store")))
        .with_wine(runner_script(&dir, "wine"))
        .with_state_dir(state.clone())
        .with_maker(Box::new(Watch(state.join("windows.status"))));
    let exe = program(&dir, "a.exe");
    launcher.run(&exe).unwrap();
    assert!(!state.join("windows.status").exists(), "nothing to say once it is done");
}

#[test]
fn a_runner_that_cannot_start_is_a_plain_error_and_a_failed_run_in_the_record() {
    let dir = scratch("nowine");
    let launcher = Launcher::new(Store::new(dir.join("store")))
        .with_wine(dir.join("no-such-wine"))
        .with_state_dir(dir.join("state"))
        .with_maker(Box::new(Maker(Default::default())));
    let exe = program(&dir, "a.exe");
    match launcher.run(&exe) {
        Err(LaunchError::Runner(msg)) => assert!(msg.ends_with('.') && msg.is_ascii(), "{msg}"),
        other => panic!("{other:?}"),
    }
    let rec = launcher.store().record(&exe.canonicalize().unwrap());
    assert!(rec.runs.last().is_some_and(|r| !r.ok), "a run that never started did not work: {:?}", rec.runs);
}
