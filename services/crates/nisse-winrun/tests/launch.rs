// SPDX-License-Identifier: GPL-2.0-or-later
//! N-927c: the launcher. A double-click on a .exe, .msi, .lnk or .bat gives the file to `nisse-win-run`, which finds or makes the program's own prefix and runs the file
//! in it through the runner that the record or the rule picks, and notes how it went. Here the runners are stand-in scripts that write down how they were called.
mod common;

use std::fs;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU32, Ordering};
use std::sync::Arc;
use std::time::Duration;

use nisse_prefix::{Store, TemplateMaker};
use nisse_prefix::Run;
use nisse_winrun::{build_prompt, choose, parse_answer, Cannot, Consent, Doctor, FixRunner, Kind, LaunchError, Launcher, Proposer, Runner};

fn scratch(name: &str) -> PathBuf {
    let dir = PathBuf::from(env!("CARGO_TARGET_TMPDIR")).join(format!("winrun-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// AI Native holds ordinary notices back, and a failed double-click then said nothing at all (2026-12-26).
#[test]
fn a_notice_about_a_failed_program_is_one_that_shows_everywhere() {
    let args = nisse_winrun::notice_args("Windows Program Stopped", "Why.");
    assert!(args.contains(&"--urgency=critical".to_string()) && args.contains(&"--icon=nisse-assistant".to_string()), "{args:?}");
    assert_eq!(args[args.len() - 2..], ["Windows Program Stopped".to_string(), "Why.".to_string()]);
}

struct Maker(Arc<AtomicU32>);

impl TemplateMaker for Maker {
    fn make(&self, dir: &Path) -> Result<(), String> {
        self.0.fetch_add(1, Ordering::SeqCst);
        for d in ["system32", "syswow64"] {
            fs::create_dir_all(dir.join("drive_c/windows").join(d)).map_err(|e| e.to_string())?;
        }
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
    common::write_program(&path, &body);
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

/// 2026-12-26: Outlook's setup failed under Wine, was tried under Proton, and the second try's log was all that was left of the first.
#[test]
fn a_second_try_keeps_what_the_first_one_said() {
    let r = rig("log-both");
    let exe = program(&r.dir, "a.exe");
    fs::write(r.dir.join("CODE-wine"), "1").unwrap();
    let out = r.launcher.run(&exe).unwrap();
    let log = fs::read_to_string(&out.log).unwrap();
    assert!(log.contains("hello from wine") && log.contains("hello from umu-run"), "{log}");
    fs::write(r.dir.join("CODE-wine"), "0").unwrap();
    let again = r.launcher.run(&program(&r.dir, "b.exe")).unwrap();
    r.launcher.run(&program(&r.dir, "b.exe")).unwrap();
    let log = fs::read_to_string(&again.log).unwrap();
    assert_eq!(log.matches("hello from wine").count(), 1, "a new launch starts a new log: {log}");
}

/// Wine's .NET (Mono) needs a few libraries that Fedora keeps outside every Windows folder, where Wine does not look: no .NET program started.
#[test]
fn the_libraries_net_needs_are_put_into_the_programs_windows_folder() {
    let r = rig("mono");
    let (l64, l32) = (r.dir.join("mingw64"), r.dir.join("mingw32"));
    for (d, names) in [(&l64, ["iconv.dll", "other.dll"]), (&l32, ["libgcc_s_dw2-1.dll", "iconv.dll"])] {
        fs::create_dir_all(d).unwrap();
        for n in names {
            fs::write(d.join(n), format!("{} {n}", d.file_name().unwrap().to_string_lossy())).unwrap();
        }
    }
    let launcher = r.launcher.with_library_folders(l64, l32);
    let exe = program(&r.dir, "net.exe");
    launcher.run(&exe).unwrap();
    let c = launcher.store().prefix_for(&exe.canonicalize().unwrap()).unwrap().dir.join("drive_c/windows");
    assert_eq!(fs::read_to_string(c.join("system32/iconv.dll")).unwrap(), "mingw64 iconv.dll");
    assert_eq!(fs::read_to_string(c.join("syswow64/iconv.dll")).unwrap(), "mingw32 iconv.dll");
    assert!(c.join("syswow64/libgcc_s_dw2-1.dll").is_file());
    assert!(!c.join("system32/other.dll").exists(), "only what .NET needs");
    // one that a program or a fix put there stays
    fs::write(c.join("system32/iconv.dll"), "the program's own").unwrap();
    launcher.run(&exe).unwrap();
    assert_eq!(fs::read_to_string(c.join("system32/iconv.dll")).unwrap(), "the program's own");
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
    assert!(c.contains("UMU_RUNTIME_UPDATE=\n"), "the launcher leaves umu's runtime update to umu, which must fetch the Steam Runtime the first time: {c}");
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

// ---- N-927k: nisse's own Wine is a third engine, and every engine has its own copy of a program's folder

/// The rig with nisse's own Wine on the computer as well.
fn engine_rig(name: &str) -> Rig {
    let r = rig(name);
    let bin = r.dir.join("engine/bin");
    fs::create_dir_all(&bin).unwrap();
    let own = runner_script(&r.dir, "own-wine");
    common::write_program(&bin.join("wine"), &fs::read_to_string(&own).unwrap());
    let launcher = r.launcher.with_engine(r.dir.join("engine")).with_engine_maker(Box::new(Maker(r.made.clone())));
    Rig { launcher, ..r }
}

#[test]
fn nisses_own_wine_is_the_first_choice_where_it_is_installed_and_a_program_that_works_elsewhere_stays_there() {
    use Runner::{NisseWine as N, ProtonGe as P, Wine as W};
    let all = [N, P, W];
    assert_eq!(choose(&[], &all), N);
    assert_eq!(choose(&[run_at(1, "wine", true)], &all), W, "it worked under Fedora's Wine before ours came: it stays");
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "wine", false), run_at(3, "wine", false)], &all), N, "until it fails twice");
    assert_eq!(choose(&[run_at(1, "nisse-wine", false)], &all), P);
    assert_eq!(choose(&[run_at(1, "nisse-wine", false), run_at(2, "proton-ge", false)], &all), W);
    assert_eq!(choose(&[run_at(1, "nisse-wine", true)], &[P, W]), W, "ours was taken off the computer: its record is ignored, and the rule is Wine");
}

/// 2026-12-27: Office's installer was stopped after a few minutes, and the next double-click began to download all of it again under Proton.
#[test]
fn an_installer_that_was_stopped_halfway_goes_on_where_it_was() {
    let r = engine_rig("halfway");
    let exe = program(&r.dir, "big.exe");
    fs::write(r.dir.join("CODE-own-wine"), "1").unwrap();
    // a quick-fail window of zero: this run counts as one that lasted
    let l = r.launcher.with_quick_fail(Duration::from_millis(0));
    for _ in 0..3 {
        assert_eq!(l.run(&exe).unwrap().tried, vec![Runner::NisseWine]);
    }
    assert!(called(&r.dir, "umu-run").is_empty());
    assert_eq!(l.store().record(&exe.canonicalize().unwrap()).engine_dirs.len(), 1, "one folder, so what has arrived is still there");
}

#[test]
fn our_wine_is_called_with_its_own_server_and_makes_its_own_template() {
    let r = engine_rig("engine");
    let exe = program(&r.dir, "a.exe");
    let out = r.launcher.run(&exe).unwrap();
    assert_eq!(out.tried, vec![Runner::NisseWine]);
    assert!(called(&r.dir, "own-wine").contains(&format!("ARGS:{}", exe.canonicalize().unwrap().display())));
    let plan = r.launcher.plan(Runner::NisseWine, Kind::Msi, Path::new("/x/a.msi"), Path::new("/p"));
    assert_eq!(plan.program, r.dir.join("engine/bin/wine"));
    assert!(plan.env.contains(&("WINESERVER".to_string(), r.dir.join("engine/bin/wineserver").display().to_string())), "{:?}", plan.env);
    assert!(r.dir.join("store/template@nisse-wine").is_dir() && !r.dir.join("store/template").exists(), "Fedora's Wine made none");
}

#[test]
fn a_program_that_never_worked_is_tried_once_under_every_engine_in_order() {
    let r = engine_rig("three");
    let exe = program(&r.dir, "picky.exe");
    for (name, code) in [("own-wine", "1"), ("umu-run", "1"), ("wine", "1")] {
        fs::write(r.dir.join(format!("CODE-{name}")), code).unwrap();
    }
    let out = r.launcher.run(&exe).unwrap();
    assert!(!out.ok);
    assert_eq!(out.tried, vec![Runner::NisseWine, Runner::ProtonGe, Runner::Wine]);
    let log = fs::read_to_string(&out.log).unwrap();
    assert!(log.contains("== nisse-wine") && log.contains("== proton-ge") && log.contains("== wine"), "{log}");
}

#[test]
fn another_engine_never_opens_the_folder_a_program_works_in() {
    let r = engine_rig("copy");
    let exe = program(&r.dir, "mail.exe");
    let canon = exe.canonicalize().unwrap();
    r.launcher.run(&exe).unwrap();
    let folder = |name: &str| called(&r.dir, name).lines().find_map(|l| l.strip_prefix("WINEPREFIX=").map(PathBuf::from)).unwrap();
    let ours = folder("own-wine");
    fs::write(ours.join("drive_c/letters.txt"), "mine").unwrap();
    // two failures in a row: the next engine is tried, with what the program has
    fs::write(r.dir.join("CODE-own-wine"), "1").unwrap();
    r.launcher.run(&exe).unwrap();
    r.launcher.run(&exe).unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert_eq!(out.runner, Runner::ProtonGe);
    let theirs = folder("umu-run");
    assert_ne!(ours, theirs);
    assert_eq!(fs::read_to_string(theirs.join("drive_c/letters.txt")).unwrap(), "mine", "it came along");
    fs::write(theirs.join("drive_c/letters.txt"), "changed").unwrap();
    assert_eq!(fs::read_to_string(ours.join("drive_c/letters.txt")).unwrap(), "mine");
    assert_eq!(r.launcher.store().record(&canon).engine_dirs.len(), 2);
}

fn run_at(at: u64, runner: &str, ok: bool) -> Run {
    Run { at, runner: runner.into(), ok, lasted: false }
}

#[test]
fn the_rule_follows_what_worked_and_switches_after_two_failures_in_a_row() {
    use Runner::{ProtonGe as P, Wine as W};
    assert_eq!(choose(&[], &[W, P]), W, "nothing known: Wine");
    assert_eq!(choose(&[run_at(1, "wine", true)], &[W, P]), W);
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "proton-ge", true)], &[W, P]), P, "the newest success wins");
    assert_eq!(choose(&[run_at(1, "proton-ge", true), run_at(2, "wine", true)], &[W, P]), W);
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "wine", false)], &[W, P]), W, "one failure after a success is not a reason to switch");
    assert_eq!(choose(&[run_at(1, "wine", true), run_at(2, "wine", false), run_at(3, "wine", false)], &[W, P]), P, "two in a row: the other one is tried");
    assert_eq!(choose(&[run_at(1, "wine", false)], &[W, P]), P, "a runner that never worked and failed gives way to one not yet tried");
    assert_eq!(choose(&[run_at(1, "wine", false), run_at(2, "proton-ge", false)], &[W, P]), W, "both failed once: back to the rule");
    assert_eq!(choose(&[run_at(1, "wine", false), run_at(2, "wine", false)], &[W]), W, "no Proton on this computer: always Wine");
    assert_eq!(choose(&[run_at(1, "something-new", true)], &[W, P]), W, "a runner this build does not know is ignored");
    // a success after the failures starts the count again
    assert_eq!(choose(&[run_at(1, "wine", false), run_at(2, "wine", false), run_at(3, "wine", true)], &[W, P]), W);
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

// ---- N-927i: the doctor's AI part. When no rule of the list fits, a model reads the log and may name ONE fix of the same list; nothing else is ever run.

const UNCLEAR: &str = "wine: the application failed to initialize properly (0xc0000135) for C:\\Users\\bob\\game\\run.exe";

/// A runner that fails with a message no rule knows until the prefix has `fixed-<verb>`.
fn unclear_wine(dir: &Path, verb: &str) {
    let body = format!(
        "#!/bin/sh\nif [ ! -f \"$WINEPREFIX/fixed-{verb}\" ]; then echo '{msg}' >&2; exit 1; fi\necho started\nexit 0\n",
        msg = UNCLEAR
    );
    common::write_program(&dir.join("wine"), &body);
}

/// A model that answers with a fixed text and writes down what it was asked.
struct Model {
    answer: String,
    asked: Arc<std::sync::Mutex<Vec<String>>>,
}

impl Proposer for Model {
    fn ask(&self, prompt: &str) -> Result<String, String> {
        self.asked.lock().unwrap().push(prompt.to_string());
        if self.answer == "ERROR" {
            return Err("it cannot be reached".into());
        }
        Ok(self.answer.clone())
    }
}

struct Yes(bool, Arc<AtomicU32>);

impl Consent for Yes {
    fn allow_cloud(&self, _program: &Path) -> bool {
        self.1.fetch_add(1, Ordering::SeqCst);
        self.0
    }
}

type Asked = Arc<std::sync::Mutex<Vec<String>>>;

fn model(answer: &str) -> (Box<dyn Proposer>, Asked) {
    let asked: Asked = Arc::default();
    (Box::new(Model { answer: answer.into(), asked: asked.clone() }), asked)
}

/// A doctor rig whose program fails in a way no rule fits, until `vcrun2022` is made.
fn ai_rig(name: &str) -> (Rig, PathBuf) {
    let r = rig(name);
    unclear_wine(&r.dir, "vcrun2022");
    let fixes = r.dir.join("fixes.toml");
    fs::write(&fixes, FIXES).unwrap();
    let audit = r.dir.join("audit.jsonl");
    let tricks = FakeTricks { dir: r.dir.clone(), works: true, status: None };
    let launcher = r.launcher.without_retry().with_fixes(&fixes).with_fix_runner(Box::new(tricks)).with_audit_log(audit.clone()).with_home(PathBuf::from("C:\\Users\\bob"));
    (Rig { launcher, ..r }, audit)
}

#[test]
fn the_prompt_names_the_list_and_the_log_and_leaves_the_home_folder_out() {
    let d = Doctor::from_text(FIXES).unwrap();
    let long = format!("{}\nthe end {UNCLEAR}", "x".repeat(20000));
    let p = build_prompt(d.fixes(), &long, Some(Path::new("C:\\Users\\bob")));
    assert!(p.contains("vc2015-2022") && p.contains("d3dx9") && p.contains("Visual C++"), "every fix of the list, with its reason");
    assert!(p.contains("the end"), "the end of the log is what counts");
    assert!(!p.contains("C:\\Users\\bob"), "the person's home folder is not sent: {p}");
    assert!(p.contains("~"), "it is said as ~");
    assert!(p.len() < 9000, "the log is cut to its tail: {}", p.len());
    assert!(p.contains("none"), "the model may say none");
}

#[test]
fn only_a_fix_of_the_list_that_was_not_already_made_is_taken_from_an_answer() {
    let d = Doctor::from_text(FIXES).unwrap();
    let id = |a: &str, done: &[String]| parse_answer(a, d.fixes(), done).map(|f| f.id.clone());
    assert_eq!(id(r#"{"fix":"vc2015-2022"}"#, &[]), Some("vc2015-2022".into()));
    assert_eq!(id("  VC2015-2022\n", &[]), Some("vc2015-2022".into()), "a bare id, any case");
    assert_eq!(id("Sure! {\"fix\": \"d3dx9\", \"reason\": \"x\"} Hope that helps.", &[]), Some("d3dx9".into()), "the first JSON object in chatty text");
    assert_eq!(id(r#"{"fix":"none"}"#, &[]), None);
    assert_eq!(id("none", &[]), None);
    assert_eq!(id(r#"{"fix":"vc2015-2022; rm -rf ~"}"#, &[]), None, "a command line is not an id");
    assert_eq!(id(r#"{"fix":"winecfg"}"#, &[]), None, "not on the list");
    assert_eq!(id(r#"{"fix":"vc2015-2022"}"#, &["vcrun2022".to_string()]), None, "already made or tried");
    assert_eq!(id("", &[]), None);
    assert_eq!(id("vc2015-2022 and d3dx9", &[]), None, "more than one is not an answer");
}

#[test]
fn when_no_rule_fits_the_local_model_names_a_fix_and_the_audit_log_says_who_proposed_it() {
    let (r, audit) = ai_rig("ailocal");
    let (local, asked) = model(r#"{"fix":"vc2015-2022"}"#);
    let (cloud, cloud_asked) = model(r#"{"fix":"d3dx9"}"#);
    let asked_consent = Arc::new(AtomicU32::new(0));
    let launcher = r.launcher.with_local_proposer(local).with_cloud_proposer(cloud).with_consent(Box::new(Yes(true, asked_consent.clone())));
    let exe = program(&r.dir, "game.exe");
    let out = launcher.run(&exe).unwrap();
    assert!(out.ok && out.fixed == vec!["vcrun2022"], "{out:?}");
    assert_eq!(asked.lock().unwrap().len(), 1);
    assert!(cloud_asked.lock().unwrap().is_empty(), "the cloud is not reached when the local model had the answer");
    assert_eq!(asked_consent.load(Ordering::SeqCst), 0, "and nobody is asked");
    let recs = audit_records(&audit);
    let steps: Vec<_> = recs.iter().map(|x| x["detail"]["step"].as_str().unwrap().to_string()).collect();
    assert_eq!(steps, vec!["proposed", "apply", "result"], "{recs:?}");
    assert!(recs.iter().all(|x| x["detail"]["proposed_by"] == "local model"), "{recs:?}");
    assert_eq!(recs[2]["detail"]["result"], "kept");
}

#[test]
fn an_answer_that_is_not_a_fix_of_the_list_changes_nothing() {
    for answer in [r#"{"fix":"winecfg"}"#, r#"{"fix":"vc2015-2022; rm -rf ~"}"#, "none", "I do not know.", "ERROR"] {
        let (r, audit) = ai_rig("aibad");
        let (local, _) = model(answer);
        let launcher = r.launcher.with_local_proposer(local);
        let out = launcher.run(&program(&r.dir, "game.exe")).unwrap();
        assert!(!out.ok && out.fixed.is_empty(), "{answer}");
        assert!(!r.dir.join("winetricks.called").exists(), "nothing was made for {answer}");
        assert!(audit_records(&audit).iter().all(|x| x["detail"]["step"] != "apply"), "{answer}");
    }
}

#[test]
fn the_cloud_is_never_reached_without_a_yes_and_the_log_it_gets_has_no_home_folder() {
    // no yes: nothing is sent, and the audit log says it was not
    let (r, audit) = ai_rig("aino");
    let (local, _) = model("none");
    let (cloud, cloud_asked) = model(r#"{"fix":"vc2015-2022"}"#);
    let n = Arc::new(AtomicU32::new(0));
    let launcher = r.launcher.with_local_proposer(local).with_cloud_proposer(cloud).with_consent(Box::new(Yes(false, n.clone())));
    let out = launcher.run(&program(&r.dir, "game.exe")).unwrap();
    assert!(!out.ok);
    assert_eq!(n.load(Ordering::SeqCst), 1, "asked once");
    assert!(cloud_asked.lock().unwrap().is_empty(), "never sent");
    assert!(audit_records(&audit).iter().any(|x| x["detail"]["step"] == "not sent"), "{:?}", audit_records(&audit));

    // no consent given at all (no way to ask): the same as a no
    let (r, _) = ai_rig("ainoasker");
    let (cloud, cloud_asked) = model(r#"{"fix":"vc2015-2022"}"#);
    let out = r.launcher.with_cloud_proposer(cloud).run(&program(&r.dir, "game.exe")).unwrap();
    assert!(!out.ok && cloud_asked.lock().unwrap().is_empty());

    // a yes: the log goes, with the home folder left out, and the fix it names is made
    let (r, audit) = ai_rig("aiyes");
    let (cloud, cloud_asked) = model(r#"{"fix":"vc2015-2022"}"#);
    let launcher = r.launcher.with_cloud_proposer(cloud).with_consent(Box::new(Yes(true, Arc::default())));
    let out = launcher.run(&program(&r.dir, "game.exe")).unwrap();
    assert!(out.ok && out.fixed == vec!["vcrun2022"]);
    let sent = cloud_asked.lock().unwrap().clone();
    assert_eq!(sent.len(), 1);
    assert!(!sent[0].contains("C:\\Users\\bob") && sent[0].contains("0xc0000135"), "{}", sent[0]);
    let recs = audit_records(&audit);
    let steps: Vec<_> = recs.iter().map(|x| x["detail"]["step"].as_str().unwrap().to_string()).collect();
    assert_eq!(steps, vec!["sent", "proposed", "apply", "result"], "{recs:?}");
    assert!(recs.iter().all(|x| x["detail"]["proposed_by"] == "cloud model"), "{recs:?}");
    assert!(recs[0]["detail"]["bytes"].as_u64().unwrap() > 0 && recs[0]["detail"]["note"].as_str().unwrap().contains("yes"), "{}", recs[0]);
}

#[test]
fn a_rule_that_fits_keeps_the_models_out_and_says_rule() {
    let (r, audit) = doctor_rig("airule", true);
    let (local, asked) = model(r#"{"fix":"d3dx9"}"#);
    let launcher = r.launcher.with_local_proposer(local);
    let out = launcher.run(&program(&r.dir, "needy.exe")).unwrap();
    assert!(out.ok);
    assert!(asked.lock().unwrap().is_empty());
    assert!(audit_records(&audit).iter().all(|x| x["detail"]["proposed_by"] == "rule"));
}

#[test]
fn a_program_that_ran_for_a_while_before_it_stopped_is_not_sent_to_a_model() {
    let (r, _) = ai_rig("ailong");
    let (local, asked) = model(r#"{"fix":"vc2015-2022"}"#);
    let launcher = r.launcher.with_local_proposer(local).with_quick_fail(Duration::ZERO);
    let out = launcher.run(&program(&r.dir, "game.exe")).unwrap();
    assert!(!out.ok);
    assert!(asked.lock().unwrap().is_empty(), "its error is the person's own business");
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

// ---- N-927e: the compatibility doctor. A program that fails for a reason on the fixed list gets that one fix, inside its own prefix, as the person, and is started again.

const FIXES: &str = r#"
[[fix]]
id = "vc2015-2022"
verb = "vcrun2022"
needles = ["msvcp140", "vcruntime140"]
why = "The program asked for the Visual C++ 2015 to 2022 runtime, which this prefix did not have."

[[fix]]
id = "d3dx9"
verb = "d3dx9"
needles = ["d3dx9_"]
why = "The program asked for a DirectX 9 helper library, which this prefix did not have."
"#;

const NEEDS_VC: &str = "err:module:import_dll Library MSVCP140.dll (which is needed by L\"C:\\game.exe\") not found";

/// The line Outlook left (2026-12-26): Wine has its own small version of the library, and the program calls something it lacks.
#[test]
fn a_function_wines_own_library_lacks_counts_as_a_missing_library() {
    let list = Doctor::load(Path::new(concat!(env!("CARGO_MANIFEST_DIR"), "/../../../packaging/rpm/nisse-winrun/windows-fixes.toml")));
    let log = "wine: Call from 00006FBD6730ED9C (kernelbase.dll+0004ed9c) to unimplemented function vcruntime140.dll.__C_specific_handler_noexcept, aborting";
    assert_eq!(list.diagnose(log, &[]).iter().map(|f| f.verb.as_str()).collect::<Vec<_>>(), ["vcrun2022"]);
}

#[test]
fn the_doctor_finds_the_fix_for_what_the_log_says_and_nothing_else() {
    let d = Doctor::from_text(FIXES).unwrap();
    let verbs = |log: &str, done: &[String]| d.diagnose(log, done).iter().map(|f| f.verb.clone()).collect::<Vec<_>>();
    assert_eq!(verbs(NEEDS_VC, &[]), vec!["vcrun2022"]);
    assert_eq!(verbs("err:module:import_dll Library vcruntime140.dll (needed by x) not found", &[]), vec!["vcrun2022"], "any case, any of the names");
    assert!(verbs("loaded msvcp140.dll fine", &[]).is_empty(), "a name without a complaint is not a reason");
    assert!(verbs("nothing to see here", &[]).is_empty());
    let both = format!("{NEEDS_VC}\nerr:module:import_dll Library d3dx9_43.dll (needed by x) not found\n{NEEDS_VC}");
    assert_eq!(verbs(&both, &[]), vec!["vcrun2022", "d3dx9"], "in the list's order, each fix once");
    assert_eq!(verbs(&both, &["vcrun2022".to_string()]), vec!["d3dx9"], "a fix that was already made is not made again");
}

/// A runner that fails with a missing-library complaint until the prefix has `fixed-<verb>`.
fn needy_wine(dir: &Path, verb: &str) {
    let body = format!(
        "#!/bin/sh\n{{ echo \"ARGS:$*\"; echo \"WINEPREFIX=$WINEPREFIX\"; }} > \"{d}/wine.called\"\nif [ ! -f \"$WINEPREFIX/fixed-{verb}\" ]; then echo '{need}' >&2; exit 1; fi\necho started\nexit 0\n",
        d = dir.display(),
        need = NEEDS_VC.replace('\'', "")
    );
    common::write_program(&dir.join("wine"), &body);
}

/// A stand-in for winetricks: writes down what it was asked and leaves `fixed-<verb>` in the prefix (or fails).
struct FakeTricks {
    dir: PathBuf,
    works: bool,
    status: Option<PathBuf>,
}

impl FixRunner for FakeTricks {
    fn apply(&self, prefix: &Path, verb: &str, _wine: &Path) -> Result<(), String> {
        let said = fs::read_to_string(self.dir.join("winetricks.called")).unwrap_or_default();
        fs::write(self.dir.join("winetricks.called"), format!("{said}{verb} in {}\n", prefix.display())).unwrap();
        if let Some(s) = &self.status {
            assert_eq!(fs::read_to_string(s).unwrap_or_default().trim(), "fixing", "the status says so while a fix is made");
        }
        if !self.works {
            return Err("no network".into());
        }
        fs::write(prefix.join(format!("fixed-{verb}")), "").map_err(|e| e.to_string())
    }
}

fn doctor_rig(name: &str, works: bool) -> (Rig, PathBuf) {
    let r = rig(name);
    needy_wine(&r.dir, "vcrun2022");
    let fixes = r.dir.join("fixes.toml");
    fs::write(&fixes, FIXES).unwrap();
    let audit = r.dir.join("audit.jsonl");
    let tricks = FakeTricks { dir: r.dir.clone(), works, status: Some(r.dir.join("state/windows.status")) };
    let launcher = r.launcher.without_retry().with_fixes(&fixes).with_fix_runner(Box::new(tricks)).with_audit_log(audit.clone());
    (Rig { launcher, ..r }, audit)
}

fn audit_records(path: &Path) -> Vec<serde_json::Value> {
    fs::read_to_string(path).unwrap_or_default().lines().map(|l| serde_json::from_str(l).unwrap()).collect()
}

#[test]
fn a_program_that_needs_a_missing_runtime_runs_after_one_automatic_fix_and_the_audit_log_shows_it() {
    let (r, audit) = doctor_rig("fixok", true);
    let exe = program(&r.dir, "needy.exe");
    let canon = exe.canonicalize().unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert!(out.ok, "it runs after the fix");
    assert_eq!(out.fixed, vec!["vcrun2022"]);
    let prefix = r.launcher.store().prefix_for(&canon).unwrap().dir;
    assert_eq!(fs::read_to_string(r.dir.join("winetricks.called")).unwrap(), format!("vcrun2022 in {}\n", prefix.display()), "inside the program's own prefix");
    let rec = r.launcher.store().record(&canon);
    assert_eq!(rec.fixes.len(), 1);
    assert_eq!((rec.fixes[0].what.as_str(), rec.fixes[0].why.contains("Visual C++")), ("vcrun2022", true));
    assert_eq!(rec.runs.iter().map(|x| x.ok).collect::<Vec<_>>(), vec![false, true], "the failed run and the one after the fix");
    // the audit log says what changed, before and after
    let recs = audit_records(&audit);
    assert_eq!(recs.len(), 2, "{recs:?}");
    for rec in &recs {
        assert_eq!((rec["kind"].as_str(), rec["source"].as_str(), rec["actor"].as_str()), (Some("windows-fix"), Some("windows"), Some("nisse-windows")));
        assert_eq!(rec["detail"]["verb"], "vcrun2022");
        assert_eq!(rec["detail"]["prefix"], prefix.display().to_string());
        assert!(rec["detail"]["guard"].as_str().unwrap().contains("own prefix"), "{rec}");
    }
    assert_eq!(recs[0]["detail"]["step"], "apply");
    assert_eq!(recs[1]["detail"]["step"], "result");
    assert_eq!(recs[1]["detail"]["result"], "kept");
    assert!(!r.dir.join("state/windows.status").exists(), "nothing to say once it is done");
}

#[test]
fn a_fix_that_cannot_be_made_leaves_the_program_failed_and_nothing_kept() {
    let (r, audit) = doctor_rig("fixfail", false);
    let exe = program(&r.dir, "needy.exe");
    let out = r.launcher.run(&exe).unwrap();
    assert!(!out.ok && out.fixed.is_empty());
    assert!(r.launcher.store().record(&exe.canonicalize().unwrap()).fixes.is_empty());
    let recs = audit_records(&audit);
    assert_eq!(recs.last().unwrap()["detail"]["result"], "could not be made", "{recs:?}");
    assert_eq!(r.launcher.store().record(&exe.canonicalize().unwrap()).runs.len(), 1, "no second run after a fix that did not happen");
}

#[test]
fn a_fix_that_does_not_help_is_not_kept_and_is_not_made_again() {
    let r = rig("nohelp");
    needy_wine(&r.dir, "something-else"); // the fix leaves a different marker, so the program stays broken
    let fixes = r.dir.join("fixes.toml");
    fs::write(&fixes, FIXES).unwrap();
    let launcher = r.launcher.without_retry().with_fixes(&fixes).with_fix_runner(Box::new(FakeTricks { dir: r.dir.clone(), works: true, status: None })).with_audit_log(r.dir.join("audit.jsonl"));
    let exe = program(&r.dir, "stubborn.exe");
    let out = launcher.run(&exe).unwrap();
    assert!(!out.ok && out.fixed.is_empty());
    assert!(launcher.store().record(&exe.canonicalize().unwrap()).fixes.is_empty(), "only what worked is kept");
    assert_eq!(audit_records(&r.dir.join("audit.jsonl")).last().unwrap()["detail"]["result"], "did not help");
    // the next launch does not make the same fix again for nothing
    let before = fs::read_to_string(r.dir.join("winetricks.called")).unwrap();
    launcher.run(&exe).unwrap();
    assert_eq!(fs::read_to_string(r.dir.join("winetricks.called")).unwrap().lines().count(), before.lines().count(), "a fix that did not help is not tried a second time: {}", fs::read_to_string(r.dir.join("winetricks.called")).unwrap());
}

#[test]
fn a_fix_is_made_once_per_program_even_if_it_keeps_failing_for_other_reasons() {
    let (r, _) = doctor_rig("once", true);
    let exe = program(&r.dir, "a.exe");
    r.launcher.run(&exe).unwrap();
    // it breaks again, but for the same named reason: the verb is already in the record
    fs::remove_file(r.launcher.store().prefix_for(&exe.canonicalize().unwrap()).unwrap().dir.join("fixed-vcrun2022")).unwrap();
    let out = r.launcher.run(&exe).unwrap();
    assert!(!out.ok, "the doctor does not loop on a fix it has already made");
    assert_eq!(fs::read_to_string(r.dir.join("winetricks.called")).unwrap().lines().count(), 1);
}

#[test]
fn the_doctor_can_be_off_and_a_log_with_no_known_reason_gets_no_fix() {
    let r = rig("off");
    needy_wine(&r.dir, "vcrun2022");
    let fixes = r.dir.join("fixes.toml");
    fs::write(&fixes, FIXES).unwrap();
    let launcher = r.launcher.without_retry().with_fixes(&fixes).without_doctor().with_fix_runner(Box::new(FakeTricks { dir: r.dir.clone(), works: true, status: None }));
    let out = launcher.run(&program(&r.dir, "a.exe")).unwrap();
    assert!(!out.ok);
    assert!(!r.dir.join("winetricks.called").exists());
}

#[test]
fn the_list_the_package_ships_is_well_formed_and_its_verbs_are_plain_words() {
    let shipped = PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-fixes.toml");
    let text = fs::read_to_string(&shipped).unwrap_or_else(|e| panic!("{}: {e}", shipped.display()));
    assert!(text.is_ascii());
    let d = Doctor::from_text(&text).unwrap();
    assert!(d.fixes().len() >= 5, "the starting set");
    let mut seen = std::collections::HashSet::new();
    for f in d.fixes() {
        assert!(seen.insert(f.id.clone()), "duplicate id {}", f.id);
        assert!(f.verb.chars().all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == '_'), "{}: a verb is one word, never a command line", f.verb);
        assert!(!f.needles.is_empty() && f.needles.iter().all(|n| *n == n.to_lowercase() && n.is_ascii()), "{}: needles are lowercase", f.id);
        assert!(f.why.ends_with('.') && f.why.is_ascii() && f.why.len() < 200, "{}: {}", f.id, f.why);
    }
}

/// The real thing: real Wine makes a prefix, real winetricks installs a verb from the fixed list into it (it downloads from Microsoft: the network is needed).
/// cargo test -p nisse-winrun -- --ignored --nocapture
#[test]
#[ignore]
fn real_winetricks_installs_a_verb_of_the_list_into_a_real_prefix() {
    use nisse_prefix::WineBoot;
    use nisse_winrun::Winetricks;
    let dir = scratch("realtricks");
    let store = Store::new(dir.join("store"));
    store.ensure_template(&WineBoot::new()).unwrap();
    let prefix = store.prefix_for(Path::new("/home/user/Downloads/real.exe")).unwrap().dir;
    let dll = prefix.join("drive_c/windows/syswow64/d3dcompiler_43.dll");
    let dll64 = prefix.join("drive_c/windows/system32/d3dcompiler_43.dll");
    let size = |p: &Path| fs::metadata(p).map(|m| m.len()).unwrap_or(0);
    let before = (size(&dll), size(&dll64));
    let started = std::time::Instant::now();
    Winetricks::new().apply(&prefix, "d3dcompiler_43", Path::new("wine")).unwrap();
    let after = (size(&dll), size(&dll64));
    eprintln!("winetricks d3dcompiler_43 took {:?}; DLL sizes (32-bit, 64-bit) before {before:?}, after {after:?}", started.elapsed());
    // Wine ships a small stand-in of this library; the fix replaces it with Microsoft's
    assert!(after != before && after.0.max(after.1) > 0, "the library in the prefix changed: {before:?} -> {after:?}");
    // and every verb of the shipped list is a verb this winetricks knows
    let list = Doctor::load(&PathBuf::from(env!("CARGO_MANIFEST_DIR")).join("../../../packaging/rpm/nisse-winrun/windows-fixes.toml"));
    let known = String::from_utf8_lossy(&std::process::Command::new("winetricks").arg("list-all").output().unwrap().stdout).to_string();
    for f in list.fixes() {
        assert!(known.lines().any(|l| l.split_whitespace().next() == Some(f.verb.as_str())), "winetricks has no verb {}", f.verb);
    }
}

// ---- Bert, 2026-12-22 (question 1): a program that stopped with an error and matched no list entry still gets one plain, general sentence about anti-cheat

#[test]
fn the_general_failure_sentence_names_anti_cheat_and_the_status_list_and_no_game() {
    let s = nisse_winrun::GENERAL_FAILURE_NOTICE;
    assert!(s.is_ascii() && s.ends_with('.') && s.len() < 260, "{s}");
    assert!(s.contains("anti-cheat") && s.contains("areweanticheatyet.com"), "{s}");
    assert!(s.contains("online game"), "it is only a hint for an online game: {s}");
    for claim in ["will not", "cannot", "never works"] {
        assert!(!s.contains(claim), "no claim that any program cannot work: {s}");
    }
}
