// SPDX-License-Identifier: GPL-2.0-or-later
// N-925a: the Windows-like and Unix-like experiences: the system's default, a person's own choice over it, and what runs at login.
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::atomic::{AtomicU32, Ordering};

use nisse_experience::{Experience, Paths, Source};

static N: AtomicU32 = AtomicU32::new(0);

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-experience-{}-{}-{}", name, std::process::id(), N.fetch_add(1, Ordering::SeqCst)));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn paths(dir: &Path) -> Paths {
    Paths { system: dir.join("etc/nisse/experience"), user: dir.join("home/config/nisse/experience"), state: dir.join("home/state/nisse"), hooks: dir.join("hooks") }
}

#[test]
fn the_two_experiences_have_their_words_and_ids() {
    assert_eq!(Experience::parse("windows-like"), Some(Experience::WindowsLike));
    assert_eq!(Experience::parse("unix-like"), Some(Experience::UnixLike));
    assert_eq!(Experience::parse("Windows-like"), None, "ids are exact");
    assert_eq!(Experience::parse("linux"), None);
    assert_eq!(Experience::parse(""), None);
    assert_eq!(Experience::WindowsLike.title(), "Windows-like Experience");
    assert_eq!(Experience::UnixLike.title(), "Unix-like Experience");
    assert_eq!(Experience::UnixLike.id(), "unix-like");
}

#[test]
fn with_nothing_chosen_a_person_has_the_unix_like_experience_which_is_what_nisse_is_today() {
    let d = scratch("default");
    assert_eq!(paths(&d).effective(), (Experience::UnixLike, Source::Default));
}

#[test]
fn the_systems_answer_is_the_default_for_everyone_and_a_persons_own_choice_wins() {
    let d = scratch("layers");
    let p = paths(&d);
    p.set_system(Experience::WindowsLike).unwrap();
    assert_eq!(p.effective(), (Experience::WindowsLike, Source::System));
    p.set_user(Experience::UnixLike).unwrap();
    assert_eq!(p.effective(), (Experience::UnixLike, Source::User), "the person's own choice wins over the system's");
    // a second person on the same computer has no file of their own and gets the system's
    let other = Paths { user: d.join("other/config/nisse/experience"), state: d.join("other/state/nisse"), ..paths(&d) };
    assert_eq!(other.effective(), (Experience::WindowsLike, Source::System), "two people keep different ones");
}

#[test]
fn a_damaged_file_is_ignored_not_trusted_and_not_a_crash() {
    let d = scratch("damaged");
    let p = paths(&d);
    fs::create_dir_all(p.user.parent().unwrap()).unwrap();
    fs::write(&p.user, "pink\n").unwrap();
    fs::create_dir_all(p.system.parent().unwrap()).unwrap();
    fs::write(&p.system, "windows-like\n").unwrap();
    assert_eq!(p.effective(), (Experience::WindowsLike, Source::System), "an unknown word in the person's file falls to the system's");
    fs::write(&p.system, "\u{0}\u{1}garbage").unwrap();
    assert_eq!(p.effective(), (Experience::UnixLike, Source::Default));
}

#[test]
fn a_file_is_one_word_with_a_newline_written_all_at_once() {
    let d = scratch("write");
    let p = paths(&d);
    p.set_user(Experience::WindowsLike).unwrap();
    assert_eq!(fs::read_to_string(&p.user).unwrap(), "windows-like\n");
    p.set_system(Experience::UnixLike).unwrap();
    assert_eq!(fs::read_to_string(&p.system).unwrap(), "unix-like\n");
    assert_eq!(fs::metadata(&p.system).unwrap().permissions().mode() & 0o777, 0o644, "readable by every person on the computer");
    let leftovers: Vec<_> = fs::read_dir(p.system.parent().unwrap()).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().to_string()).collect();
    assert_eq!(leftovers, vec!["experience"], "no temporary file is left");
}

fn hook(dir: &Path, name: &str, body: &str) {
    fs::create_dir_all(dir).unwrap();
    let f = dir.join(name);
    fs::write(&f, format!("#!/bin/sh\n{body}\n")).unwrap();
    fs::set_permissions(&f, fs::Permissions::from_mode(0o755)).unwrap();
}

#[test]
fn applying_records_the_experience_and_runs_every_hook_in_name_order_with_its_id() {
    let d = scratch("apply");
    let p = paths(&d);
    let log = d.join("hooks.log");
    hook(&p.hooks, "20-second", &format!("echo \"20 $1 $NISSE_EXPERIENCE\" >> {}", log.display()));
    hook(&p.hooks, "10-first", &format!("echo \"10 $1 $NISSE_EXPERIENCE\" >> {}", log.display()));
    fs::write(p.hooks.join("README"), "not a program").unwrap(); // not executable: left alone
    p.set_system(Experience::WindowsLike).unwrap();
    let report = p.apply();
    assert_eq!(report.experience, Experience::WindowsLike);
    assert_eq!(report.ran, vec!["10-first", "20-second"]);
    assert!(report.failed.is_empty());
    assert_eq!(fs::read_to_string(&log).unwrap(), "10 windows-like windows-like\n20 windows-like windows-like\n");
    assert_eq!(fs::read_to_string(p.state.join("experience.active")).unwrap(), "windows-like\n");
}

#[test]
fn a_hook_that_fails_is_reported_and_the_others_still_run() {
    let d = scratch("failing");
    let p = paths(&d);
    let log = d.join("hooks.log");
    hook(&p.hooks, "10-bad", "echo oops >&2; exit 3");
    hook(&p.hooks, "20-good", &format!("echo ran >> {}", log.display()));
    let report = p.apply();
    assert_eq!(report.ran, vec!["20-good"]);
    assert_eq!(report.failed.len(), 1);
    assert_eq!(report.failed[0].0, "10-bad");
    assert!(report.failed[0].1.contains("oops") || report.failed[0].1.contains("3"), "{:?}", report.failed);
    assert_eq!(fs::read_to_string(&log).unwrap(), "ran\n");
}

#[test]
fn no_hooks_folder_is_fine() {
    let d = scratch("nohooks");
    let report = paths(&d).apply();
    assert!(report.ran.is_empty() && report.failed.is_empty());
}

// ---- the program itself, as a person and as the choices engine run it

fn run(d: &Path, args: &[&str]) -> (i32, String, String) {
    let out = Command::new(env!("CARGO_BIN_EXE_nisse-experience"))
        .args(args)
        .env("NISSE_EXPERIENCE_SYSTEM", d.join("etc/nisse/experience"))
        .env("NISSE_EXPERIENCE_USER", d.join("home/config/nisse/experience"))
        .env("NISSE_EXPERIENCE_STATE", d.join("home/state/nisse"))
        .env("NISSE_EXPERIENCE_HOOKS", d.join("hooks"))
        .output()
        .unwrap();
    (out.status.code().unwrap_or(-1), String::from_utf8_lossy(&out.stdout).to_string(), String::from_utf8_lossy(&out.stderr).to_string())
}

#[test]
fn the_program_sets_and_reads_a_persons_choice() {
    let d = scratch("cli-user");
    assert_eq!(run(&d, &["status"]), (0, "unix-like\n".into(), String::new()));
    assert_eq!(run(&d, &["set", "windows-like"]).0, 0);
    assert_eq!(run(&d, &["status"]).1, "windows-like\n");
    let (code, _, err) = run(&d, &["set", "pink"]);
    assert_eq!(code, 2);
    assert!(err.contains("windows-like") && err.contains("unix-like"), "the error names the two: {err}");
    assert_eq!(run(&d, &["status"]).1, "windows-like\n", "a refused word changed nothing");
}

#[test]
fn the_program_serves_the_choices_engine_with_the_systems_answer() {
    let d = scratch("cli-system");
    assert_eq!(run(&d, &["system-status"]).1, "unix-like\n", "nothing written yet: the default, which is what the engine compares against");
    assert_eq!(run(&d, &["system", "windows-like"]).0, 0);
    assert_eq!(run(&d, &["system-status"]).1, "windows-like\n");
    assert_eq!(run(&d, &["status"]).1, "windows-like\n", "a person with no choice of their own gets it");
    assert_eq!(run(&d, &["set", "unix-like"]).0, 0);
    assert_eq!(run(&d, &["system-status"]).1, "windows-like\n", "a person's choice does not change the system's answer");
    assert_eq!(run(&d, &["system", "pink"]).0, 2);
}

#[test]
fn the_program_applies_and_says_what_it_did_in_one_line() {
    let d = scratch("cli-apply");
    let h = d.join("hooks");
    hook(&h, "10-mark", &format!("echo $1 > {}", d.join("seen").display()));
    let (code, out, _) = run(&d, &["apply"]);
    assert_eq!(code, 0);
    assert_eq!(out, "unix-like: 1 hook ran.\n");
    assert_eq!(fs::read_to_string(d.join("seen")).unwrap(), "unix-like\n");
    let (code, _, _) = run(&d, &["nonsense"]);
    assert_eq!(code, 2);
    assert_eq!(run(&d, &[]).0, 2);
}

// ---- the AI's line (N-925e)

#[test]
fn the_unix_like_experience_adds_nothing_to_the_ai_prompt_and_the_windows_like_one_a_short_line() {
    use nisse_experience::prompt_line;
    assert_eq!(prompt_line(Experience::UnixLike), None, "Unix-like is nisse as it is: the prompt is unchanged");
    let line = prompt_line(Experience::WindowsLike).unwrap();
    assert!(line.is_ascii() && line.len() < 700, "short and ASCII: {}", line.len());
    for must in ["drive letters", "real Linux path", "C:\\Users", "which is"] {
        assert!(line.contains(must), "the line must say {must}: {line}");
    }
    assert!(line.ends_with('.'));
}
