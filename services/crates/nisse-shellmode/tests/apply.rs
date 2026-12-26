// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 2: applying the mode: reading the screen, writing the shell package, restarting plasmashell only when it changed. External programs are stand-in scripts.
#![cfg(unix)]
use nisse_shellmode::{apply, follow, prepare, screen_width, tell_if_narrow, Paths, Shell};
use std::fs;
use std::os::unix::fs::PermissionsExt;
use std::path::{Path, PathBuf};
use std::sync::{Mutex, MutexGuard};

/// One rig at a time: a script being written in one test is held open by a program another test starts at that moment, and then cannot be run ("Text file busy").
static ONE_AT_A_TIME: Mutex<()> = Mutex::new(());

struct Rig {
    dir: PathBuf,
    _turn: Option<MutexGuard<'static, ()>>,
}

fn script(path: &Path, body: &str) {
    fs::write(path, format!("#!/bin/sh\n{body}\n")).unwrap();
    fs::set_permissions(path, fs::Permissions::from_mode(0o755)).unwrap();
}

impl Rig {
    fn new(name: &str, screen_json: &str) -> Rig {
        let turn = ONE_AT_A_TIME.lock().unwrap_or_else(|e| e.into_inner());
        Rig { _turn: Some(turn), ..Rig::another(name, screen_json) }
    }
    /// A second rig in a test that has its turn already.
    fn another(name: &str, screen_json: &str) -> Rig {
        let dir = std::env::temp_dir().join(format!("nisse-shellmode-{name}-{}", std::process::id()));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(dir.join("system")).unwrap();
        fs::create_dir_all(dir.join("user")).unwrap();
        fs::create_dir_all(dir.join("state")).unwrap();
        fs::write(dir.join("screen.json"), screen_json).unwrap();
        script(&dir.join("kscreen"), &format!("cat '{}'", dir.join("screen.json").display()));
        script(&dir.join("kwrite"), &format!("echo \"$@\" >> '{}'", dir.join("kwrite.log").display()));
        script(&dir.join("plasma"), &format!("echo \"$@\" >> '{}'", dir.join("plasma.log").display()));
        script(&dir.join("kread"), &format!("case \"$*\" in *ButtonsOnLeft*) cat '{}' 2>/dev/null || echo MS ;; *) cat '{}' 2>/dev/null || echo IAX ;; esac", dir.join("left").display(), dir.join("layout").display()));
        script(&dir.join("systemctl"), &format!("echo \"$@\" >> '{}'; [ ! -e '{}' ]", dir.join("systemctl.log").display(), dir.join("no-unit").display()));
        script(&dir.join("busctl"), &format!("echo \"$@\" >> '{}'", dir.join("busctl.log").display()));
        Rig { dir, _turn: None }
    }
    fn paths(&self) -> Paths {
        Paths {
            system_dir: self.dir.join("system"),
            user_dir: self.dir.join("user"),
            state_dir: self.dir.join("state"),
            kwriteconfig: self.dir.join("kwrite").display().to_string(),
            plasmashell: self.dir.join("plasma").display().to_string(),
            systemctl: self.dir.join("systemctl").display().to_string(),
            screen_probe: self.dir.join("kscreen").display().to_string(),
            busctl: self.dir.join("busctl").display().to_string(),
            kreadconfig: self.dir.join("kread").display().to_string(),
        }
    }
    fn log(&self, name: &str) -> String {
        // a detached child writes the file shortly after the call returns
        for _ in 0..50 {
            if let Ok(t) = fs::read_to_string(self.dir.join(name)) {
                return t;
            }
            std::thread::sleep(std::time::Duration::from_millis(40));
        }
        String::new()
    }
}

fn outputs(widths: &[(u32, bool, f64)]) -> String {
    let items: Vec<String> = widths
        .iter()
        .map(|(w, enabled, scale)| format!("{{\"enabled\":{enabled},\"scale\":{scale},\"size\":{{\"width\":{w},\"height\":800}}}}"))
        .collect();
    format!("{{\"outputs\":[{}]}}", items.join(","))
}

#[test]
fn apply_switches_and_restarts_once() {
    let rig = Rig::new("once", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    let a = apply(&p);
    assert_eq!(a.shell, Shell::AiNative);
    assert!(a.changed);
    assert!(rig.log("kwrite.log").contains("--file plasmashellrc --group Shell --key ShellPackage org.nisse.shell"), "{}", rig.log("kwrite.log"));
    assert!(rig.log("systemctl.log").contains("--user restart plasma-plasmashell.service"));
    assert!(!rig.dir.join("plasma.log").exists(), "not started a second time by hand");
    let again = apply(&p);
    assert!(!again.changed, "a second apply changes nothing");
    assert_eq!(fs::read_to_string(rig.dir.join("systemctl.log")).unwrap().lines().count(), 1, "plasmashell is restarted once, not twice");
}

#[test]
fn small_screen_falls_back() {
    let rig = Rig::new("small", &outputs(&[(1024, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    let a = apply(&p);
    assert_eq!(a.shell, Shell::Traditional);
    assert!(!a.changed, "the desktop shell was already the active one: nothing to restart");
    assert!(!rig.dir.join("plasma.log").exists());
}

#[test]
fn probe_failure_is_not_ai_native() {
    let rig = Rig::new("fail", "not json");
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    assert_eq!(screen_width(&p), None);
    assert_eq!(apply(&p).shell, Shell::Traditional);
}

#[test]
fn narrowest_enabled_output_decides_and_scale_counts() {
    let rig = Rig::new("wide", &outputs(&[(1920, true, 1.0), (1366, true, 1.0), (800, false, 1.0)]));
    assert_eq!(screen_width(&rig.paths()), Some(1366), "a disabled output is ignored; the narrowest enabled one decides");
    let hidpi = Rig::another("hidpi", &outputs(&[(3840, true, 2.0)]));
    assert_eq!(screen_width(&hidpi.paths()), Some(1920), "the width is in logical pixels (the size divided by the scale)");
}

#[test]
fn person_overrides_system() {
    let rig = Rig::new("person", &outputs(&[(1920, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    fs::write(p.user_dir.join("ai-native"), "off\n").unwrap();
    assert_eq!(apply(&p).shell, Shell::Traditional);
    fs::write(p.user_dir.join("ai-native"), "on\n").unwrap();
    assert_eq!(apply(&p).shell, Shell::AiNative);
}

#[test]
fn no_system_answer_means_traditional_without_ai_native() {
    let rig = Rig::new("none", &outputs(&[(1920, true, 1.0)]));
    assert_eq!(apply(&rig.paths()).shell, Shell::Traditional, "without the install answer nisse is the desktop it was");
}

#[test]
fn set_writes_the_user_file() {
    let rig = Rig::new("set", &outputs(&[(1920, true, 1.0)]));
    let p = rig.paths();
    p.set_user_preference(true).unwrap();
    assert_eq!(fs::read_to_string(p.user_dir.join("ai-native")).unwrap().trim(), "on");
    p.set_user_preference(false).unwrap();
    assert_eq!(fs::read_to_string(p.user_dir.join("ai-native")).unwrap().trim(), "off");
    p.set_system_answer("handheld").unwrap();
    assert_eq!(p.system_choice().map(|c| c.base), Some(nisse_shellmode::Base::Handheld));
    assert!(p.set_system_answer("nonsense").is_err(), "an answer that is not one of the three is refused");
}

#[test]
fn the_panel_is_pinned_in_ai_native_and_unpinned_elsewhere() {
    let wide = Rig::new("pin-wide", &outputs(&[(1920, true, 1.0)]));
    let p = wide.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    apply(&p);
    assert!(wide.log("busctl.log").contains("--user call org.nisse.Panel /org/nisse/Panel org.nisse.Panel SetPinned b true"), "{}", wide.log("busctl.log"));
    let small = Rig::another("pin-small", &outputs(&[(1024, true, 1.0)]));
    let q = small.paths();
    fs::write(q.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    apply(&q);
    assert!(small.log("busctl.log").contains("SetPinned b false"), "{}", small.log("busctl.log"));
    assert!(!small.log("busctl.log").contains("SetPinned b true"));
}

#[test]
fn a_panel_that_is_not_running_does_not_break_apply() {
    let rig = Rig::new("pin-missing", &outputs(&[(1920, true, 1.0)]));
    let mut p = rig.paths();
    p.busctl = "/nonexistent/busctl".to_string();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    let a = apply(&p);
    assert_eq!(a.shell, Shell::AiNative, "the shell still switches when the panel cannot be reached");
}

// N-940b: the title-bar watch button. In AI Native the title bar gets the button (the pin slot, "S", added to Breeze's layout) and KWin runs the script that turns a press into
// WatchApp; anywhere else both are taken away again. Done once per change, and never over a title-bar layout the person made.
#[test]
fn ai_native_turns_the_watch_button_on_once_and_the_desktop_turns_it_off() {
    let rig = Rig::new("watchbutton", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    apply(&p);
    let writes = rig.log("kwrite.log");
    assert!(writes.contains("--file kwinrc --group Plugins --key nisse-watch-buttonEnabled true"), "{writes}");
    assert!(writes.contains("--file kwinrc --group org.kde.kdecoration2 --key ButtonsOnRight SIAX"), "{writes}");
    assert!(writes.contains("--file kwinrc --group org.kde.kdecoration2 --key ButtonsOnLeft M"), "the pin is not drawn twice: {writes}");
    let calls = rig.log("busctl.log");
    assert!(calls.contains("org.kde.KWin /KWin org.kde.KWin reconfigure"), "{calls}");
    assert!(calls.contains("org.kde.KWin /Scripting org.kde.kwin.Scripting loadScript ss /usr/share/kwin/scripts/nisse-watch-button/contents/code/main.js nisse-watch-button"), "{calls}");
    assert!(calls.contains("org.kde.KWin /Scripting org.kde.kwin.Scripting start"), "{calls}");
    // a second apply changes nothing
    apply(&p);
    assert_eq!(rig.log("kwrite.log").matches("ButtonsOnRight").count(), 1, "the layout is written once");
    assert_eq!(rig.log("busctl.log").matches("loadScript").count(), 1, "the script is loaded once");

    // the person turns AI Native off: the button and the script go
    p.set_user_preference(false).unwrap();
    fs::write(rig.dir.join("layout"), "SIAX\n").unwrap();
    fs::write(rig.dir.join("left"), "M\n").unwrap();
    apply(&p);
    let writes = rig.log("kwrite.log");
    assert!(writes.contains("--key nisse-watch-buttonEnabled false"), "{writes}");
    assert!(writes.contains("--key ButtonsOnRight IAX"), "{writes}");
    assert!(writes.contains("--key ButtonsOnLeft MS"), "{writes}");
    assert!(rig.log("busctl.log").contains("org.kde.kwin.Scripting unloadScript s nisse-watch-button"), "{}", rig.log("busctl.log"));
}

#[test]
fn a_title_bar_layout_the_person_made_is_left_alone() {
    let rig = Rig::new("watchlayout", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(rig.dir.join("layout"), "MFIAX\n").unwrap();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    apply(&p);
    let writes = rig.log("kwrite.log");
    assert!(!writes.contains("ButtonsOnRight"), "their layout is theirs: {writes}");
    assert!(!rig.log("busctl.log").contains("loadScript"), "no button, so no script");
}

#[test]
fn a_left_side_layout_the_person_made_is_left_alone_too() {
    let rig = Rig::new("watchleft", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(rig.dir.join("left"), "MF\n").unwrap();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    apply(&p);
    assert!(!rig.log("kwrite.log").contains("ButtonsOn"), "{}", rig.log("kwrite.log"));
}

#[test]
fn the_desktop_never_touches_the_title_bar() {
    let rig = Rig::new("watchdesktop", &outputs(&[(1024, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "traditional\n").unwrap();
    apply(&p);
    assert!(!rig.log("kwrite.log").contains("ButtonsOnRight"));
    assert!(!rig.log("busctl.log").contains("Scripting"));
}

#[test]
fn without_plasmas_unit_the_shell_is_replaced_by_hand() {
    let rig = Rig::new("nounit", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(rig.dir.join("no-unit"), "").unwrap();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    assert!(apply(&p).changed);
    assert!(rig.log("plasma.log").contains("--replace"));
}

// Found 2026-12-25 on a fresh install: the first login started KDE's desktop, and four seconds later the mode manager started it again with the other package. It was still
// starting, and KDE showed its crash window over the first desktop a person ever sees. The package is now written before the desktop starts (ExecStartPre of its unit).
#[test]
fn prepare_writes_the_package_and_starts_nothing() {
    let rig = Rig::new("prepare", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    assert!(prepare(&p));
    assert!(rig.log("kwrite.log").contains("--file plasmashellrc --group Shell --key ShellPackage org.nisse.shell"));
    assert!(!rig.dir.join("systemctl.log").exists() && !rig.dir.join("plasma.log").exists(), "nothing is started or restarted");
    assert!(!rig.dir.join("busctl.log").exists(), "the panel and the title bar wait for the session");
    let a = apply(&p);
    assert!(a.shell == Shell::AiNative && !a.changed, "the running session has nothing left to switch");
    assert!(!rig.dir.join("systemctl.log").exists());
    assert!(!prepare(&p), "the second time there is nothing to write");
}

#[test]
fn prepare_leaves_a_screen_it_cannot_read_as_it_was() {
    let rig = Rig::new("prepare-blind", "not json");
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    fs::write(p.state_dir.join("shell.active"), "org.nisse.shell\n").unwrap();
    assert!(!prepare(&p));
    assert!(!rig.dir.join("kwrite.log").exists());
}

#[test]
fn a_switch_the_start_missed_waits_until_the_desktop_has_started() {
    let rig = Rig::new("follow", &outputs(&[(1280, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    let waited = std::cell::Cell::new(0);
    let wait = || {
        assert!(!rig.dir.join("systemctl.log").exists(), "waited before the restart, not after");
        waited.set(waited.get() + 1);
    };
    follow(&p, wait);
    assert_eq!(waited.get(), 1);
    assert!(rig.log("systemctl.log").contains("--user restart plasma-plasmashell.service"));
    follow(&p, wait);
    assert_eq!(waited.get(), 1, "with nothing to switch it does not wait: the panel is pinned at once");
    let blind = Rig::another("follow-blind", "not json");
    follow(&blind.paths(), || panic!("a screen that cannot be read changes nothing"));
}

// Bert's mini PC, 2026-12-26: AI Native was picked at setup, the screen is 1024 wide, and the ordinary desktop came up without a word.
#[test]
fn a_screen_too_narrow_for_ai_native_is_said_once_with_the_reason() {
    let rig = Rig::new("narrow", &outputs(&[(1024, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "ai-native\n").unwrap();
    let mut said: Vec<(String, String)> = Vec::new();
    let width = follow(&p, || ());
    assert_eq!(width, Some(1024));
    tell_if_narrow(&p, width, false, |t, w| said.push((t.into(), w.into())));
    assert_eq!(said.len(), 1);
    assert_eq!(said[0].0, "AI Native Can't Start on This Screen");
    for part in ["1024", "1080", "Traditional Desktop"] {
        assert!(said[0].1.contains(part), "{part}: {}", said[0].1);
    }
    tell_if_narrow(&p, width, false, |t, w| said.push((t.into(), w.into())));
    assert_eq!(said.len(), 1, "the next look, and the next login, do not repeat it");
    tell_if_narrow(&p, width, true, |t, w| said.push((t.into(), w.into())));
    assert_eq!(said.len(), 2, "pressing the AI Native switch does");
    tell_if_narrow(&p, None, false, |t, w| said.push((t.into(), w.into())));
    tell_if_narrow(&p, Some(1280), false, |t, w| said.push((t.into(), w.into())));
    assert_eq!(said.len(), 2, "a wide screen, or one that cannot be read, is not a reason to speak");
    tell_if_narrow(&p, width, false, |t, w| said.push((t.into(), w.into())));
    assert_eq!(said.len(), 3, "AI Native went away again, so it is said again");
}

#[test]
fn who_did_not_ask_for_ai_native_is_told_nothing() {
    let rig = Rig::new("narrow-off", &outputs(&[(1024, true, 1.0)]));
    let p = rig.paths();
    fs::write(p.system_dir.join("shell-mode"), "traditional\n").unwrap();
    tell_if_narrow(&p, Some(1024), true, |_, _| panic!("said to a person who chose the desktop"));
    fs::write(p.system_dir.join("shell-mode"), "handheld\n").unwrap();
    fs::write(p.user_dir.join("ai-native"), "on\n").unwrap();
    let mut words = String::new();
    tell_if_narrow(&p, Some(1024), false, |_, w| words = w.into());
    assert!(words.contains("Handheld") && !words.contains("Traditional"), "{words}");
}
