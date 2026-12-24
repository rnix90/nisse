// SPDX-License-Identifier: GPL-2.0-or-later
// N-940d: the watch list and widget choices a paired phone shares.
use nisse_inbox::setup::{Choice, Choices, SharedSetup, WATCH, WIDGET};
use std::fs;
use std::path::PathBuf;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-setup-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    dir
}

#[test]
fn a_choice_is_kept_with_its_time() {
    let dir = scratch("keep");
    let mut s = SharedSetup::open(&dir).unwrap();
    assert!(s.choose("widget:schedule", true, 5));
    assert!(!s.choose("widget:schedule", true, 9), "the same choice again is not a new one");
    assert!(s.choose("watch:org.kde.konsole.desktop", true, 6));
    let s = SharedSetup::open(&dir).unwrap();
    assert_eq!(s.choices()["widget:schedule"], Choice { on: true, decided_ms: 5 });
    assert_eq!(s.with_prefix(WIDGET).into_iter().collect::<Vec<_>>(), [("schedule".to_string(), true)]);
    assert_eq!(s.with_prefix(WATCH).len(), 1);
}

#[test]
fn two_devices_end_up_the_same_whoever_asks_first() {
    let (mut a, mut b) = (SharedSetup::open(&scratch("a")).unwrap(), SharedSetup::open(&scratch("b")).unwrap());
    a.choose("widget:schedule", true, 5);
    b.choose("widget:schedule", false, 7);
    b.choose("watch:teams", true, 5);
    assert_eq!(a.merge(b.choices().clone(), 10), [("watch:teams".to_string(), true), ("widget:schedule".to_string(), false)]);
    assert!(b.merge(a.choices().clone(), 10).is_empty());
    assert_eq!(a.choices(), b.choices());
}

#[test]
fn a_stopped_watch_stays_stopped() {
    let (mut pc, mut phone) = (SharedSetup::open(&scratch("pc")).unwrap(), SharedSetup::open(&scratch("phone")).unwrap());
    pc.found_on("watch:teams");
    phone.merge(pc.choices().clone(), 1);
    assert!(pc.choose("watch:teams", false, 2));
    assert!(pc.merge(phone.choices().clone(), 3).is_empty(), "the phone's older yes does not bring it back");
}

#[test]
fn odd_keys_and_clocks_that_are_ahead_are_held_back() {
    let mut s = SharedSetup::open(&scratch("odd")).unwrap();
    let theirs: Choices = [("watch:../../x", 1), ("other:x", 1), ("watch:", 1), ("widget:todo", 99_999)]
        .into_iter()
        .map(|(k, t)| (k.to_string(), Choice { on: true, decided_ms: t }))
        .collect();
    assert_eq!(s.merge(theirs, 50), [("widget:todo".to_string(), true)]);
    assert_eq!(s.choices()["widget:todo"].decided_ms, 50);
    assert!(!s.choose("watch:a b", true, 1));
}
