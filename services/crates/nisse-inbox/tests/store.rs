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
