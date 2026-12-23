// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 6: a desktop notification becomes an item; the payloads are the real ones seen in the live spike (docs/ai-native-shell-spike.md).
use nisse_inbox::notify::{to_item, Notification, Tracker};
use nisse_inbox::{State, Store};
use std::fs;

fn n(app: &str, replaces: u32, summary: &str, body: &str) -> Notification {
    Notification { app: app.into(), replaces_id: replaces, summary: summary.into(), body: body.into() }
}

fn store(name: &str) -> Store {
    let dir = std::env::temp_dir().join(format!("nisse-notify-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    Store::open(&dir).unwrap()
}

#[test]
fn html_body_is_stripped_to_one_line() {
    let it = to_item(&n("Teams", 0, "Dana", "<?xml version=\"1.0\"?><html>Standup in 10 minutes</html>"), 1000).unwrap();
    assert_eq!(it.summary, "Standup in 10 minutes");
    assert_eq!(it.sender, "Dana");
    assert_eq!(it.source, "Teams");
    assert_eq!(it.at_ms, 1000);
    assert_eq!(it.state, State::New);
    let it = to_item(&n("Mail", 0, "Ann", "Fish &amp; chips<br/>for <b>lunch</b>,\n  &lt;noon&gt;"), 1).unwrap();
    assert_eq!(it.summary, "Fish & chips for lunch, <noon>");
}

#[test]
fn an_empty_notification_is_dropped() {
    assert!(to_item(&n("Teams", 0, "", ""), 1).is_none());
    assert!(to_item(&n("Teams", 0, "   ", "<html> </html>"), 1).is_none());
}

#[test]
fn a_title_alone_becomes_the_line_with_the_app_as_sender() {
    let it = to_item(&n("Calendar", 0, "Standup at 9:30", ""), 1).unwrap();
    assert_eq!(it.sender, "Calendar");
    assert_eq!(it.summary, "Standup at 9:30");
}

#[test]
fn a_long_body_is_cut_to_160_characters() {
    let long = "word ".repeat(100);
    let it = to_item(&n("Teams", 0, "Dana", &long), 1).unwrap();
    assert!(it.summary.chars().count() <= 160, "{}", it.summary.chars().count());
    assert!(it.summary.ends_with("..."));
    let multibyte = "\u{e9}".repeat(300); // two-byte characters: the cut must not split one
    assert!(to_item(&n("Teams", 0, "Dana", &multibyte), 1).unwrap().summary.chars().count() <= 160);
}

#[test]
fn our_own_notifications_are_ignored() {
    for app in ["nisse-panel", "nisse", "NISSE", "nisse-daemon"] {
        assert!(to_item(&n(app, 0, "Needs you", "An approval is waiting"), 1).is_none(), "{app}");
    }
}

#[test]
fn an_app_updating_its_notification_does_not_duplicate_it() {
    let mut s = store("replace");
    let mut t = Tracker::default();
    t.call(":1.5", 1, n("Teams", 0, "Dana", "1 new message"));
    let first = t.reply(":1.5", 1, 7, &mut s, 1000).unwrap();
    t.call(":1.5", 2, n("Teams", 7, "Dana", "2 new messages")); // replaces_id 7: the same notification, updated
    let second = t.reply(":1.5", 2, 7, &mut s, 2000).unwrap();
    assert_ne!(first, second);
    let new: Vec<String> = s.list(&[State::New]).iter().map(|i| i.summary.clone()).collect();
    assert_eq!(new, vec!["2 new messages".to_string()], "one in the New list, the updated text");
    assert_eq!(s.get(&first).unwrap().state, State::Archived, "the old text is out of the way");
}

#[test]
fn a_reply_with_no_call_and_a_dropped_notification_do_nothing() {
    let mut s = store("odd");
    let mut t = Tracker::default();
    assert!(t.reply(":1.5", 99, 5, &mut s, 1).is_none(), "a reply we never saw the call for");
    t.call(":1.5", 1, n("nisse-panel", 0, "x", "y"));
    assert!(t.reply(":1.5", 1, 6, &mut s, 1).is_none(), "our own notification");
    assert!(s.list(&[State::New]).is_empty());
}

#[test]
fn the_same_serial_from_two_apps_is_not_mixed_up() {
    let mut s = store("serials");
    let mut t = Tracker::default();
    t.call(":1.5", 1, n("Teams", 0, "Dana", "from teams"));
    t.call(":1.9", 1, n("Mail", 0, "Ann", "from mail"));
    t.reply(":1.9", 1, 3, &mut s, 10).unwrap();
    t.reply(":1.5", 1, 4, &mut s, 20).unwrap();
    let mut sources: Vec<String> = s.list(&[State::New]).iter().map(|i| i.source.clone()).collect();
    sources.sort();
    assert_eq!(sources, vec!["Mail".to_string(), "Teams".to_string()]);
}
