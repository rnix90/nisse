// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 5: the items of the Actions column (New Messages, To-Do) and where they are kept.
use nisse_inbox::{item_id, Item, Kind, State, Store, StoreError};
use std::fs;
use std::path::PathBuf;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-inbox-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn item(source: &str, sender: &str, at_ms: u64, text: &str) -> Item {
    Item { id: item_id(source, sender, at_ms, text), source: source.into(), sender: sender.into(), summary: text.into(), at_ms, state: State::New, kind: Kind::Message, decided_ms: 0, label: None }
}

#[test]
fn the_same_notification_twice_is_one_item() {
    let mut s = Store::open(&scratch("dupe")).unwrap();
    assert!(s.add(item("Teams", "Dana", 1000, "Standup in 10 minutes")));
    assert!(!s.add(item("Teams", "Dana", 1000, "Standup in 10 minutes")), "the second is refused");
    assert_eq!(s.list(&[State::New]).len(), 1);
}

#[test]
fn ids_agree_between_devices_and_differ_by_content() {
    let a = item_id("Teams", "Dana", 1000, "hello");
    assert_eq!(a, item_id("Teams", "Dana", 1000, "hello"), "a stable id: two devices that saw the same thing agree");
    assert_ne!(a, item_id("Teams", "Dana", 1001, "hello"));
    assert_ne!(a, item_id("Teams", "Dana", 1000, "hello!"));
    assert_ne!(a, item_id("Mail", "Dana", 1000, "hello"));
    assert_eq!(a.len(), 32);
    assert!(a.chars().all(|c| c.is_ascii_hexdigit()));
}

#[test]
fn archive_hides_from_the_new_list() {
    let mut s = Store::open(&scratch("archive")).unwrap();
    let it = item("Mail", "Ann", 1, "Invoice");
    let id = it.id.clone();
    s.add(it);
    s.set_state(&id, State::Archived, 100).unwrap();
    assert!(s.list(&[State::New]).is_empty());
    assert_eq!(s.list(&[State::Archived]).len(), 1);
    assert_eq!(s.list(&[State::New, State::Archived, State::Todo, State::Answered]).len(), 1);
}

#[test]
fn undo_last_restores_the_state_before_the_last_change() {
    let mut s = Store::open(&scratch("undo")).unwrap();
    let it = item("Mail", "Ann", 1, "Invoice");
    let id = it.id.clone();
    s.add(it);
    s.set_state(&id, State::Todo, 100).unwrap();
    s.set_state(&id, State::Archived, 100).unwrap();
    assert_eq!(s.undo_last(200), Some(id.clone()));
    assert_eq!(s.get(&id).unwrap().state, State::Todo);
    assert_eq!(s.undo_last(200), Some(id.clone()));
    assert_eq!(s.get(&id).unwrap().state, State::New);
    assert_eq!(s.undo_last(200), None, "nothing left to undo");
}

#[test]
fn the_list_is_newest_first() {
    let mut s = Store::open(&scratch("order")).unwrap();
    s.add(item("Mail", "A", 10, "one"));
    s.add(item("Mail", "B", 30, "three"));
    s.add(item("Mail", "C", 20, "two"));
    let got: Vec<u64> = s.list(&[State::New]).iter().map(|i| i.at_ms).collect();
    assert_eq!(got, vec![30, 20, 10]);
}

#[test]
fn reopening_the_store_keeps_items_and_states() {
    let dir = scratch("reopen");
    let id;
    {
        let mut s = Store::open(&dir).unwrap();
        let it = item("Teams", "Dana", 5, "Lunch?");
        id = it.id.clone();
        s.add(it);
        s.set_state(&id, State::Todo, 100).unwrap();
    }
    let s = Store::open(&dir).unwrap();
    assert_eq!(s.get(&id).unwrap().state, State::Todo);
    assert_eq!(s.list(&[State::Todo]).len(), 1);
}

#[test]
fn a_corrupt_line_is_skipped_not_fatal() {
    let dir = scratch("corrupt");
    {
        let mut s = Store::open(&dir).unwrap();
        s.add(item("Mail", "Ann", 1, "kept"));
    }
    let file = dir.join("items.jsonl");
    let mut text = fs::read_to_string(&file).unwrap();
    text.push_str("this is not json\n{\"id\": 5}\n");
    fs::write(&file, text).unwrap();
    let s = Store::open(&dir).unwrap();
    assert_eq!(s.list(&[State::New]).len(), 1, "the good line survives the bad ones");
}

#[test]
fn an_unknown_id_is_an_error_not_a_panic() {
    let mut s = Store::open(&scratch("unknown")).unwrap();
    assert!(matches!(s.set_state("nope", State::Archived, 100), Err(StoreError::NotFound)));
    assert!(s.get("nope").is_none());
}

const DAY: u64 = 86_400_000;

#[test]
fn what_was_dealt_with_is_gone_for_good_after_seven_days() {
    // Bert, 2026-12-24: seven days after it was archived or answered, on the computer and on the launcher alike
    let dir = scratch("seven");
    let mut s = Store::open(&dir).unwrap();
    let now = 100 * DAY;
    for (n, text) in ["archived", "answered", "recent", "todo", "new", "replaced"].iter().enumerate() {
        s.add(item("Teams", "Dana", now - 20 * DAY + n as u64, text));
    }
    let ids: Vec<String> = s.list(&[State::New]).into_iter().rev().map(|i| i.id).collect();
    s.set_state(&ids[0], State::Archived, now - 7 * DAY).unwrap();
    s.set_state(&ids[1], State::Answered, now - 8 * DAY).unwrap();
    s.set_state(&ids[2], State::Archived, now - 7 * DAY + 1).unwrap();
    s.set_state(&ids[3], State::Todo, now - 15 * DAY).unwrap();
    s.replaced(&ids[5]); // the app took it back: no time of its own, so the day it came counts
    let before = nisse_inbox::sync::changes_since(&s, 0, 0).next;

    assert_eq!(s.forget_old(now).unwrap(), 3);
    assert_eq!(s.forget_old(now).unwrap(), 0, "once");
    for gone in [0, 1, 5] {
        assert!(s.get(&ids[gone]).is_none(), "{gone}");
    }
    for kept in [2, 3, 4] {
        assert!(s.get(&ids[kept]).is_some(), "{kept}");
    }
    let text = fs::read_to_string(dir.join("items.jsonl")).unwrap();
    assert!(!text.contains("answered\"") || !text.contains("\"summary\":\"answered\""), "not on the disk either: {text}");
    assert!(!text.contains("\"summary\":\"archived\""), "{text}");

    // a device remembers how far it got: numbers must go on, also after a restart
    let mut again = Store::open(&dir).unwrap();
    assert_eq!(again.list(&[State::New, State::Todo, State::Archived]).len(), 3);
    again.add(item("Mail", "Ann", now, "Invoice"));
    let news = nisse_inbox::sync::changes_since(&again, before, 0);
    assert_eq!(news.items.len(), 1, "the phone hears of the new one");
    assert_eq!(news.items[0].item.summary, "Invoice");
}

#[test]
fn a_device_cannot_bring_back_what_is_older_than_seven_days() {
    let mut s = Store::open(&scratch("back")).unwrap();
    let now = 100 * DAY;
    let mut old = item("Teams", "Dana", now - 9 * DAY, "Standup");
    old.state = State::Archived;
    old.decided_ms = now - 8 * DAY;
    let mut recent = item("Teams", "Dana", now - 9 * DAY, "Lunch");
    recent.state = State::Archived;
    recent.decided_ms = now - DAY;
    let done = nisse_inbox::sync::apply(&mut s, vec![old, recent], now);
    assert_eq!((done.added, done.unchanged, done.refused), (1, 1, 0));
    assert_eq!(s.list(&[State::Archived]).len(), 1);
}
