// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 11: "Change This" on the filesystem: the staged copy, the swap that shows it live, and every way back.
use nisse_inbox::change::{Change, ChangeManager};
use std::fs;
use std::path::{Path, PathBuf};

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-change-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn write(p: &Path, text: &str) {
    fs::create_dir_all(p.parent().unwrap()).unwrap();
    fs::write(p, text).unwrap();
}

fn read(p: &Path) -> String {
    fs::read_to_string(p).unwrap_or_default()
}

/// A root with one section "widgets" holding clock/Widget.qml = "v1".
fn root_with_widgets(name: &str) -> PathBuf {
    let root = scratch(name);
    write(&root.join("widgets/clock/Widget.qml"), "v1");
    root
}

#[test]
fn begin_refuses_traversal_and_odd_names() {
    let root = scratch("traversal");
    for bad in ["", "..", ".", "a/b", "a\\b", "../x", ".hidden", ".staged", "x\0y", &"a".repeat(80)] {
        assert!(Change::begin(&root, bad).is_err(), "{bad:?} must be refused");
    }
    assert!(!root.join(".staged").exists() || fs::read_dir(root.join(".staged")).unwrap().next().is_none(), "nothing was staged");
}

#[test]
fn begin_copies_the_live_folder_to_the_staged_one() {
    let root = root_with_widgets("begin");
    let c = Change::begin(&root, "widgets").unwrap();
    assert_eq!(read(&c.staged.join("clock/Widget.qml")), "v1");
    assert_eq!(c.live, root.join("widgets"));
    write(&c.staged.join("clock/Widget.qml"), "v2");
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1", "the live folder is untouched until commit");
}

#[test]
fn begin_on_a_section_with_no_folder_yet_stages_an_empty_one() {
    let root = scratch("fresh");
    let c = Change::begin(&root, "widgets").unwrap();
    assert!(c.staged.is_dir());
    assert_eq!(fs::read_dir(&c.staged).unwrap().count(), 0);
}

#[test]
fn commit_replaces_and_keeps_old() {
    let root = root_with_widgets("commit");
    let c = Change::begin(&root, "widgets").unwrap();
    write(&c.staged.join("clock/Widget.qml"), "v2");
    c.commit().unwrap();
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v2", "the new version is live");
    assert_eq!(read(&c.saved.join("clock/Widget.qml")), "v1", "the old one is kept");
    assert!(!c.staged.exists());
}

#[test]
fn revert_after_commit_restores_the_old_version() {
    let root = root_with_widgets("revert");
    let c = Change::begin(&root, "widgets").unwrap();
    write(&c.staged.join("clock/Widget.qml"), "v2");
    c.commit().unwrap();
    c.revert().unwrap();
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1");
    assert!(!c.saved.exists());
}

#[test]
fn revert_before_commit_just_drops_the_staged_copy() {
    let root = root_with_widgets("drop");
    let c = Change::begin(&root, "widgets").unwrap();
    write(&c.staged.join("clock/Widget.qml"), "v2");
    c.revert().unwrap();
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1");
    assert!(!c.staged.exists());
}

#[test]
fn undo_once_goes_back_one_step_only() {
    let root = root_with_widgets("undo");
    let c = Change::begin(&root, "widgets").unwrap();
    write(&c.staged.join("clock/Widget.qml"), "v2");
    c.commit().unwrap();
    c.keep().unwrap();
    assert!(Change::undo_once(&root, "widgets").unwrap());
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1");
    assert!(!Change::undo_once(&root, "widgets").unwrap(), "only one step is kept");
}

#[test]
fn a_new_change_replaces_the_one_step_of_undo() {
    let root = root_with_widgets("twice");
    for v in ["v2", "v3"] {
        let c = Change::begin(&root, "widgets").unwrap();
        write(&c.staged.join("clock/Widget.qml"), v);
        c.commit().unwrap();
        c.keep().unwrap();
    }
    assert!(Change::undo_once(&root, "widgets").unwrap());
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v2", "back one step, not to the start");
}

#[test]
fn a_crash_during_a_preview_is_undone_at_the_next_start() {
    let root = root_with_widgets("crash");
    let c = Change::begin(&root, "widgets").unwrap();
    write(&c.staged.join("clock/Widget.qml"), "v2");
    c.commit().unwrap(); // the preview is live and not yet kept
    drop(c);             // the daemon stops here
    let recovered = Change::recover(&root).unwrap();
    assert_eq!(recovered, vec!["widgets".to_string()]);
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1", "the saved version is loaded again");
    assert!(Change::recover(&root).unwrap().is_empty(), "nothing left to recover");
}

#[test]
fn a_kept_change_is_not_undone_by_recovery() {
    let root = root_with_widgets("kept");
    let c = Change::begin(&root, "widgets").unwrap();
    write(&c.staged.join("clock/Widget.qml"), "v2");
    c.commit().unwrap();
    c.keep().unwrap();
    assert!(Change::recover(&root).unwrap().is_empty());
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v2");
}

#[test]
fn unanswered_countdown_reverts() {
    let root = root_with_widgets("countdown");
    let mut m = ChangeManager::new(&root);
    let staged = m.begin("widgets").unwrap();
    write(&staged.join("clock/Widget.qml"), "v2");
    m.present(1_000, 15_000).unwrap();
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v2", "the preview is live");
    assert_eq!(m.tick(10_000).unwrap(), None, "9 seconds in: still waiting");
    assert_eq!(m.seconds_left(10_000), Some(6));
    assert_eq!(m.tick(16_000).unwrap(), Some("widgets".to_string()), "15 seconds with no answer: back to the old version");
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1");
    assert!(!m.is_open());
}

#[test]
fn answering_yes_keeps_and_no_reverts() {
    let root = root_with_widgets("answer");
    let mut m = ChangeManager::new(&root);
    let staged = m.begin("widgets").unwrap();
    write(&staged.join("clock/Widget.qml"), "v2");
    m.present(0, 15_000).unwrap();
    m.answer(true).unwrap();
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v2");
    assert_eq!(m.tick(99_000).unwrap(), None, "a kept change is not reverted by the clock");

    let staged = m.begin("widgets").unwrap();
    write(&staged.join("clock/Widget.qml"), "v3");
    m.present(0, 15_000).unwrap();
    m.answer(false).unwrap();
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v2");
}

#[test]
fn a_widget_that_fails_to_load_reverts() {
    let root = root_with_widgets("loadfail");
    let mut m = ChangeManager::new(&root);
    let staged = m.begin("widgets").unwrap();
    write(&staged.join("clock/Widget.qml"), "this is not qml {");
    m.present(0, 15_000).unwrap();
    assert!(m.load_failed().unwrap(), "the shell reported a problem: back at once");
    assert_eq!(read(&root.join("widgets/clock/Widget.qml")), "v1");
    assert!(!m.is_open());
    assert!(!m.load_failed().unwrap(), "nothing open, nothing to revert");
}

#[test]
fn only_one_change_is_open_at_a_time() {
    let root = root_with_widgets("one");
    let mut m = ChangeManager::new(&root);
    m.begin("widgets").unwrap();
    assert!(m.begin("widgets").is_err());
}

/// Puts `text` in the section through one whole change and answers it.
fn change_to(m: &mut ChangeManager, text: &str, keep: bool) {
    let staged = m.begin("widgets").unwrap();
    fs::write(staged.join("a.qml"), text).unwrap();
    m.present(0, 10_000).unwrap();
    m.answer(keep).unwrap();
}

#[test]
fn a_no_to_the_next_change_leaves_the_undo_of_the_last_one() {
    // seen 2026-12-24 on the live desktop: a kept change could not be undone any more once another one had been refused
    let dir = scratch("no-keeps-undo");
    let live = dir.join("widgets");
    fs::create_dir_all(&live).unwrap();
    fs::write(live.join("a.qml"), "shipped").unwrap();
    let mut m = ChangeManager::new(&dir);
    change_to(&mut m, "purple", true);
    change_to(&mut m, "green", false);
    assert_eq!(fs::read_to_string(live.join("a.qml")).unwrap(), "purple");
    assert!(Change::undo_once(&dir, "widgets").unwrap());
    assert_eq!(fs::read_to_string(live.join("a.qml")).unwrap(), "shipped");
    assert!(!Change::undo_once(&dir, "widgets").unwrap(), "still one step only");
}

#[test]
fn a_yes_makes_the_version_before_it_the_one_step_of_undo() {
    let dir = scratch("yes-one-step");
    let live = dir.join("widgets");
    fs::create_dir_all(&live).unwrap();
    fs::write(live.join("a.qml"), "shipped").unwrap();
    let mut m = ChangeManager::new(&dir);
    change_to(&mut m, "purple", true);
    change_to(&mut m, "green", true);
    assert!(Change::undo_once(&dir, "widgets").unwrap());
    assert_eq!(fs::read_to_string(live.join("a.qml")).unwrap(), "purple");
    assert!(!Change::undo_once(&dir, "widgets").unwrap());
}

#[test]
fn a_daemon_that_stops_during_a_preview_keeps_the_undo_too() {
    let dir = scratch("stop-keeps-undo");
    let live = dir.join("widgets");
    fs::create_dir_all(&live).unwrap();
    fs::write(live.join("a.qml"), "shipped").unwrap();
    let mut m = ChangeManager::new(&dir);
    change_to(&mut m, "purple", true);
    let staged = m.begin("widgets").unwrap();
    fs::write(staged.join("a.qml"), "green").unwrap();
    m.present(0, 10_000).unwrap();
    drop(m);
    assert_eq!(Change::recover(&dir).unwrap(), vec!["widgets".to_string()]);
    assert_eq!(fs::read_to_string(live.join("a.qml")).unwrap(), "purple");
    assert!(Change::undo_once(&dir, "widgets").unwrap());
    assert_eq!(fs::read_to_string(live.join("a.qml")).unwrap(), "shipped");
}
