// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927c: the launcher. A double-click on a .exe, .msi, .lnk or .bat gives the file to `nisse-win-run`, which finds or makes the program's own prefix and runs the file
//! in it through the runner that the record or the rule picks, and notes how it went. Here the runners are stand-in scripts that write down how they were called.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Arc;

use nisse_prefix::{Store, TemplateMaker};
use nisse_prefix::Run;
use nisse_winrun::{choose, Cannot, Kind, LaunchError, Launcher, Runner};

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
        "#!/bin/sh\n{{ echo \"ARGS:$*\"; echo \"WINEPREFIX=$WINEPREFIX\"; echo \"PROTONPATH=$PROTONPATH\"; echo \"GAMEID=$GAMEID\"; echo \"UMU_RUNTIME_UPDATE=$UMU_RUNTIME_UPDATE\"; }} > \"{d}/{name}.called\"\necho \"hello from {name}\"\necho \"a warning\" >&2\ncode=0; [ -f \"{d}/CODE-{name}\" ] && code=$(cat \"{d}/CODE-{name}\")\nexit $code\n",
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
    let launcher = r.launcher.without_retry();
    let exe = program(&r.dir, "a.exe");
    launcher.run(&exe).unwrap();
    fs::write(r.dir.join("CODE-wine"), "3").unwrap();
    let out = launcher.run(&exe).unwrap();
    assert!(!out.ok && out.exit_code == Some(3));
    let rec = launcher.store().record(&exe.canonicalize().unwrap());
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

fn run_at(at: u64, runner: &str, ok: bool) -> Run {
    Run { at, runner: runner.into(), ok }
}

#[test]
fn the_rule_follows_what_worked_and_switches_after_two_failures_in_a_row() {
    use Runner::{ProtonGe as P, Wine as W};
    assert_eq!(choose(&[], true), W, "nothing known: Wine");
    assert_eq!(choose(&[run_at(1, "wine", true)], true), W);
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "proton-ge", true)], true), P, "the newest success wins");
    assert_eq!(choose(&[run_at(1, "proton-ge", true), run_at(2, "wine", true)], true), W);
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "wine", false)], true), W, "one failure after a success is not a reason to switch");
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "wine", false), run_at(3, "wine", false)], true), P, "two in a row: the other one is tried");
    assert_eq!(choose(&[run_at(1, "wine", false)], true), P, "a runner that never worked and failed gives way to one not yet tried");
    assert_eq!(choose(&[run_at(1, "wine", false), run_at(2, "proton-ge", false)], true), W, "both failed once: back to the rule");
    assert_eq!(choose(&[run_at(1, "wine", false), run_at(2, "wine", false)], false), W, "no Proton on this computer: always Wine");
    assert_eq!(choose(&[run_at(1, "something-new", true)], true), W, "a runner this build does not know is ignored");
    // a success after the failures starts the count again
    assert_eq!(choose(&[run_at(1, "wine", false), run_at(2, "wine", false), run_at(3, "wine", true)], true), W);
}

#[test]
fn a_program_that_fails_under_wine_is_started_again_under_proton_and_the_choice_is_remembered() {
    let r = rig("retry");
    let exe = program(&r.dir, "picky.exe");
    let canon = exe.canonicalize().unwrap();
    fs::write(r.dir.join("CODE-wine"), "1").unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert!(out.ok, "the second runner worked, so the launch worked");
    assert_eq!(out.runner, Runner::ProtonGe);
    assert_eq!(out.tried, vec![Runner::Wine, Runner::ProtonGe]);
    assert!(called(&r.dir, "umu-run").contains(&format!("ARGS:{}", canon.display())));
    let rec = r.launcher.store().record(&canon);
    assert_eq!(rec.runs.iter().map(|x| (x.runner.as_str(), x.ok)).collect::<Vec<_>>(), vec![("wine", false), ("proton-ge", true)]);
    // the next double-click goes straight to the one that worked, with no failed first try
    fs::remove_file(r.dir.join("wine.called")).unwrap();
    let again = r.launcher.run(&exe).unwrap();
    assert_eq!(again.tried, vec![Runner::ProtonGe]);
    assert!(!r.dir.join("wine.called").exists(), "Wine was not tried again");
}

#[test]
fn when_both_runners_fail_it_stops_after_one_retry_and_says_so() {
    let r = rig("bothfail");
    let exe = program(&r.dir, "broken.exe");
    fs::write(r.dir.join("CODE-wine"), "1").unwrap();
    fs::write(r.dir.join("CODE-umu-run"), "2").unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert!(!out.ok);
    assert_eq!(out.tried, vec![Runner::Wine, Runner::ProtonGe], "two tries, not a loop");
    assert_eq!(r.launcher.store().record(&exe.canonicalize().unwrap()).runs.len(), 2);
}

#[test]
fn a_program_that_worked_before_is_not_started_a_second_time_when_it_ends_with_an_error() {
    let r = rig("noretry");
    let exe = program(&r.dir, "fine.exe");
    let canon = exe.canonicalize().unwrap();
    r.launcher.run(&exe).unwrap();
    fs::write(r.dir.join("CODE-wine"), "1").unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert!(!out.ok);
    assert_eq!(out.tried, vec![Runner::Wine], "it worked under Wine before: a person who closed it with an error does not get a second window");
    assert_eq!(r.launcher.store().record(&canon).runs.len(), 2);
}

#[test]
fn a_program_that_ran_for_a_long_time_is_not_started_again() {
    let r = rig("long");
    let exe = program(&r.dir, "long.exe");
    fs::write(r.dir.join("CODE-wine"), "1").unwrap();
    // a quick-fail window of zero: nothing counts as having failed quickly
    let out = r.launcher.with_quick_fail(std::time::Duration::from_millis(0)).run(&exe).unwrap();
    assert!(!out.ok);
    assert_eq!(out.tried, vec![Runner::Wine]);
}

#[test]
fn without_proton_on_the_computer_there_is_no_retry() {
    let dir = scratch("noproton");
    let launcher = Launcher::new(Store::new(dir.join("store")))
        .with_wine(runner_script(&dir, "wine"))
        .with_state_dir(dir.join("state"))
        .without_proton()
        .with_maker(Box::new(Maker(Default::default())));
    let exe = program(&dir, "a.exe");
    fs::write(dir.join("CODE-wine"), "1").unwrap();
    let out = launcher.run(&exe).unwrap();
    assert!(!out.ok);
    assert_eq!(out.tried, vec![Runner::Wine]);
}

// ---- N-927f: what cannot work here, said plainly instead of failing silently

const LIST: &str = r#"
[[entry]]
id = "kernel-anticheat"
title = "Not Supported Here"
markers = ["fakevanguard.exe", "FakeShield"]
blocks = true
notice = "This program uses a protection that needs a driver in the computer's own core, and Windows programs cannot load one here."

[[entry]]
id = "maybe-anticheat"
title = "May Not Work Here"
markers = ["MaybeGuard"]
blocks = false
notice = "This program has a protection that only works here when its maker allows it, and it may be why the program stopped."
"#;

fn with_list(name: &str) -> (Rig, PathBuf) {
    let r = rig(name);
    let list = r.dir.join("cannot.toml");
    fs::write(&list, LIST).unwrap();
    (r, list)
}

#[test]
fn the_list_is_read_and_a_broken_one_counts_as_empty() {
    let r = rig("listparse");
    let ok = r.dir.join("a.toml");
    fs::write(&ok, LIST).unwrap();
    let list = Cannot::load(&ok);
    assert_eq!(list.entries().len(), 2);
    assert!(list.entries()[0].blocks && !list.entries()[1].blocks);
    fs::write(&ok, "this is [not toml").unwrap();
    assert!(Cannot::load(&ok).entries().is_empty(), "a damaged list must not stop a program from starting");
    assert!(Cannot::load(&r.dir.join("missing.toml")).entries().is_empty());
}

#[test]
fn a_program_with_a_blocking_marker_next_to_it_is_refused_with_the_notice_and_nothing_is_started() {
    let (r, list) = with_list("block");
    let launcher = r.launcher.with_cannot_list(list);
    let exe = program(&r.dir, "Game.exe");
    fs::write(exe.parent().unwrap().join("FakeVanguard.EXE"), "x").unwrap(); // any case
    match launcher.run(&exe) {
        Err(LaunchError::CannotWork { title, notice }) => {
            assert_eq!(title, "Not Supported Here");
            assert!(notice.contains("driver") && notice.ends_with('.') && notice.is_ascii(), "{notice}");
        }
        other => panic!("{other:?}"),
    }
    assert_eq!(r.made.load(Ordering::SeqCst), 0, "no template, no prefix");
    assert!(called(&r.dir, "wine").is_empty() && called(&r.dir, "umu-run").is_empty(), "no runner was started");
    assert!(launcher.store().record(&exe.canonicalize().unwrap()).runs.is_empty());
}

#[test]
fn a_marker_one_folder_down_counts_too() {
    let (r, list) = with_list("deeper");
    let launcher = r.launcher.with_cannot_list(list);
    let exe = program(&r.dir, "Game.exe");
    fs::create_dir_all(exe.parent().unwrap().join("fakeshield")).unwrap(); // a folder, other case
    assert!(matches!(launcher.run(&exe), Err(LaunchError::CannotWork { .. })));
}

#[test]
fn a_marker_two_folders_down_or_beside_the_folder_is_not_looked_for() {
    let (r, list) = with_list("far");
    let launcher = r.launcher.with_cannot_list(list);
    let exe = program(&r.dir, "Game.exe");
    fs::create_dir_all(exe.parent().unwrap().join("a/b")).unwrap();
    fs::write(exe.parent().unwrap().join("a/b/FakeVanguard.exe"), "x").unwrap();
    fs::write(exe.parent().unwrap().parent().unwrap().join("FakeVanguard.exe"), "x").unwrap();
    assert!(launcher.run(&exe).unwrap().ok, "the scan stays in the program's own folder and one level down");
}

#[test]
fn an_advisory_marker_lets_the_program_start_and_adds_the_notice_only_if_it_fails() {
    let (r, list) = with_list("advisory");
    let launcher = r.launcher.with_cannot_list(list);
    let exe = program(&r.dir, "Game.exe");
    fs::create_dir_all(exe.parent().unwrap().join("MaybeGuard")).unwrap();
    let worked = launcher.run(&exe).unwrap();
    assert!(worked.ok && worked.notice.is_none(), "no notice when it worked");
    fs::write(r.dir.join("CODE-wine"), "1").unwrap();
    fs::write(r.dir.join("CODE-umu-run"), "1").unwrap();
    let failed = launcher.run(&exe).unwrap();
    assert!(!failed.ok);
    let n = failed.notice.expect("a notice after a failure");
    assert!(n.contains("protection") && n.ends_with('.'), "{n}");
}

#[test]
fn a_program_with_no_marker_is_not_touched_by_the_list() {
    let (r, list) = with_list("clean");
    let launcher = r.launcher.with_cannot_list(list);
    let out = launcher.run(&program(&r.dir, "Plain.exe")).unwrap();
    assert!(out.ok && out.notice.is_none());
}

#[test]
fn the_list_the_package_ships_is_well_formed() {
    let shipped = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-cannot-work.toml");
    let text = fs::read_to_string(&shipped).unwrap_or_else(|e| panic!("{}: {e}", shipped.display()));
    assert!(text.is_ascii());
    toml_parses(&text);
    for e in Cannot::load(&shipped).entries() {
        assert!(!e.id.is_empty() && !e.markers.is_empty(), "{}", e.id);
        assert!(e.notice.ends_with('.') && e.notice.is_ascii() && e.notice.len() < 200, "{}: {}", e.id, e.notice);
        assert!(e.title.is_ascii() && !e.title.ends_with('.') && e.title.split(' ').all(|w| w.chars().next().is_some_and(|c| c.is_uppercase())), "headline case: {}", e.title);
    }
}

fn toml_parses(text: &str) {
    // the list is read by the launcher with the same parser; here only that the text is valid TOML at all
    let r = Cannot::from_text(text);
    assert!(r.is_ok(), "{:?}", r.err());
}
