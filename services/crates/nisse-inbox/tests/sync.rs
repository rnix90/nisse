// SPDX-License-Identifier: GPL-2.0-or-later
// N-940d: items in step with a paired phone. Ids agree across devices, every change has a revision to ask from, and a disagreement is settled the same way on both sides.
use nisse_inbox::sync::{apply, changes_since, resolve, Applied, MAX_PAGE};
use nisse_inbox::{day_of, item_id, Item, Kind, State, Store};
use std::fs;
use std::path::PathBuf;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-sync-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

const T: u64 = 1_798_070_400_000; // 2026-12-24 00:00:00 UTC

fn msg(text: &str, at_ms: u64) -> Item {
    Item { id: item_id("Teams", "Dana", day_of(at_ms), text), source: "Teams".into(), sender: "Dana".into(), summary: text.into(), at_ms, state: State::New, kind: Kind::Message, decided_ms: 0, label: None }
}

fn with(mut i: Item, state: State, decided_ms: u64) -> Item {
    i.state = state;
    i.decided_ms = decided_ms;
    i
}

// The known answers of the launcher's ItemIdTest (nisse-android): two devices agree on an item only if neither side ever changes these.
#[test]
fn ids_match_the_android_launcher() {
    assert_eq!(item_id("a", "b", 0, "c"), "683962235b868a01bd4945b74900c146");
    assert_eq!(item_id("org.example.chat", "Sam", 20_811, "Are we still on for lunch?"), "3aad657b144d9bc3f2d95c4424571dc0");
    assert_eq!(day_of(T), 20_811);
    assert_eq!(day_of(T - 1), 20_810);
}

#[test]
fn an_old_line_without_the_new_fields_still_reads() {
    let dir = scratch("old");
    fs::write(dir.join("items.jsonl"), "{\"id\":\"x\",\"source\":\"Mail\",\"sender\":\"Ann\",\"summary\":\"Invoice\",\"at_ms\":5,\"state\":\"todo\"}\n").unwrap();
    let s = Store::open(&dir).unwrap();
    let i = s.get("x").unwrap();
    assert_eq!((i.state, i.kind, i.decided_ms), (State::Todo, Kind::Message, 0));
    assert_eq!(changes_since(&s, 0, 0).items[0].rev, 1);
}

#[test]
fn a_line_of_a_later_version_is_not_guessed_at() {
    let dir = scratch("later");
    fs::write(dir.join("items.jsonl"), "{\"v\":2,\"id\":\"x\",\"source\":\"Mail\",\"sender\":\"Ann\",\"summary\":\"Invoice\",\"at_ms\":5,\"state\":\"new\"}\n").unwrap();
    assert!(Store::open(&dir).unwrap().get("x").is_none());
}

#[test]
fn a_last_line_cut_short_does_not_swallow_the_next_change() {
    let dir = scratch("cut");
    fs::write(dir.join("items.jsonl"), "{\"id\":\"x\",\"sour").unwrap();
    Store::open(&dir).unwrap().add(msg("kept", T));
    assert_eq!(Store::open(&dir).unwrap().list(&[State::New]).len(), 1);
}

#[test]
fn every_change_gets_the_next_revision_and_it_survives_a_restart() {
    let dir = scratch("rev");
    let (a, b) = (msg("a", T), msg("b", T + 1));
    {
        let mut s = Store::open(&dir).unwrap();
        s.add(a.clone());
        s.add(b.clone());
        s.set_state(&a.id, State::Archived, T + 5).unwrap();
    }
    let s = Store::open(&dir).unwrap();
    let page = changes_since(&s, 0, 0);
    let got: Vec<_> = page.items.iter().map(|c| (c.item.summary.as_str(), c.rev)).collect();
    assert_eq!(got, [("b", 2), ("a", 3)], "each item once, as it stands now, in the order of its last change");
    assert_eq!((page.next, page.has_more), (3, false));
    assert_eq!(page.items[1].item.decided_ms, T + 5);
    assert!(changes_since(&s, 3, 0).items.is_empty());
    assert_eq!(changes_since(&s, 3, 0).next, 3);
}

#[test]
fn pages_are_cut_and_lead_on() {
    let mut s = Store::open(&scratch("pages")).unwrap();
    for n in 0..5 {
        s.add(msg(&format!("m{n}"), T + n));
    }
    let first = changes_since(&s, 0, 2);
    assert_eq!((first.items.len(), first.next, first.has_more), (2, 2, true));
    let second = changes_since(&s, first.next, 10);
    assert_eq!((second.items.len(), second.next, second.has_more), (3, 5, false));
    assert!(changes_since(&s, 0, 1_000_000).items.len() <= MAX_PAGE);
}

#[test]
fn a_book_has_a_name_that_stays_and_a_new_book_has_another() {
    let (d1, d2) = (scratch("book1"), scratch("book2"));
    let first = Store::open(&d1).unwrap().book().to_string();
    assert_eq!(first.len(), 32);
    assert_eq!(Store::open(&d1).unwrap().book(), first);
    assert_ne!(Store::open(&d2).unwrap().book(), first, "a device that sees another name asks from the start again");
}

#[test]
fn the_rules_of_a_disagreement() {
    let i = msg("x", T);
    // any decision beats none, whichever side made it
    assert_eq!(resolve(&i, &with(i.clone(), State::Archived, 0)).unwrap().state, State::Archived);
    assert!(resolve(&with(i.clone(), State::Archived, 0), &i).is_none());
    // the later decision wins, also when it goes back to new
    assert_eq!(resolve(&with(i.clone(), State::Archived, 5), &with(i.clone(), State::New, 6)).unwrap().state, State::New);
    assert!(resolve(&with(i.clone(), State::Archived, 6), &with(i.clone(), State::Todo, 5)).is_none());
    // at the same moment: archived, then answered, then to-do
    assert_eq!(resolve(&with(i.clone(), State::Todo, 5), &with(i.clone(), State::Archived, 5)).unwrap().state, State::Archived);
    assert!(resolve(&with(i.clone(), State::Archived, 5), &with(i.clone(), State::Answered, 5)).is_none());
    // the same answer twice keeps the later time, so three devices end up the same
    assert_eq!(resolve(&with(i.clone(), State::Archived, 5), &with(i.clone(), State::Archived, 9)).unwrap().decided_ms, 9);
    assert!(resolve(&with(i.clone(), State::Archived, 9), &with(i.clone(), State::Archived, 9)).is_none());
}

// The three-device case that a "same state, nothing to do" rule gets wrong.
#[test]
fn any_order_of_arrival_ends_the_same() {
    let i = msg("x", T);
    let versions = [with(i.clone(), State::Archived, 1), with(i.clone(), State::Archived, 3), with(i.clone(), State::Todo, 2)];
    for order in [[0, 1, 2], [0, 2, 1], [1, 0, 2], [1, 2, 0], [2, 0, 1], [2, 1, 0]] {
        let mut now = i.clone();
        for n in order {
            now = resolve(&now, &versions[n]).unwrap_or(now);
        }
        assert_eq!((now.state, now.decided_ms), (State::Archived, 3), "{order:?}");
    }
}

#[test]
fn an_archive_on_the_phone_shows_here_and_back() {
    let (mut pc, mut phone) = (Store::open(&scratch("pc")).unwrap(), Store::open(&scratch("phone")).unwrap());
    let it = msg("Can you review the deck?", T);
    pc.add(it.clone());
    let to_items = |p: nisse_inbox::sync::Page| p.items.into_iter().map(|c| c.item).collect::<Vec<_>>();
    assert_eq!(apply(&mut phone, to_items(changes_since(&pc, 0, 0)), T + 10), Applied { added: 1, updated: 0, unchanged: 0, refused: 0 });
    phone.set_state(&it.id, State::Archived, T + 20).unwrap();
    assert_eq!(apply(&mut pc, to_items(changes_since(&phone, 0, 0)), T + 30).updated, 1);
    assert_eq!(pc.get(&it.id).unwrap().state, State::Archived);
    pc.set_state(&it.id, State::Todo, T + 40).unwrap();
    assert_eq!(apply(&mut phone, to_items(changes_since(&pc, 0, 0)), T + 50).updated, 1);
    assert_eq!(phone.get(&it.id).unwrap().state, State::Todo);
    // and it settles: the echo changes nothing
    assert_eq!(apply(&mut pc, to_items(changes_since(&phone, 0, 0)), T + 60).unchanged, 1);
}

#[test]
fn what_a_device_sends_is_checked() {
    let mut s = Store::open(&scratch("check")).unwrap();
    let mut bad_id = msg("a", T);
    bad_id.id = "../../etc".into();
    let mut empty = msg("b", T);
    empty.summary = " \n ".into();
    assert_eq!(apply(&mut s, vec![bad_id, empty], T).refused, 2);
    // a long or many-line text is one line of at most 160 characters here too: full text is never kept
    let mut long = msg("c", T);
    long.summary = format!("one\ntwo {}", "x".repeat(500));
    long.sender = "S".repeat(500);
    long.label = Some("L".repeat(500));
    let id = long.id.clone();
    assert_eq!(apply(&mut s, vec![long], T).added, 1);
    let kept = s.get(&id).unwrap();
    assert!(kept.summary.starts_with("one two x") && kept.summary.chars().count() == 160, "{}", kept.summary);
    assert!(kept.sender.chars().count() <= 80 && kept.label.as_ref().unwrap().chars().count() <= 80);
    // a clock that is ahead cannot win for ever
    let ahead = with(msg("d", T), State::Archived, T * 2);
    let id = ahead.id.clone();
    apply(&mut s, vec![ahead], T + 7);
    assert_eq!(s.get(&id).unwrap().decided_ms, T + 7);
}

#[test]
fn a_change_from_a_device_is_not_what_undo_takes_back() {
    let mut s = Store::open(&scratch("undo")).unwrap();
    let (a, b) = (msg("a", T), msg("b", T));
    s.add(a.clone());
    s.add(b.clone());
    s.set_state(&a.id, State::Archived, T + 1).unwrap();
    apply(&mut s, vec![with(b.clone(), State::Archived, T + 2)], T + 3);
    assert_eq!(s.undo_last(T + 4), Some(a.id.clone()));
    let undone = s.get(&a.id).unwrap();
    assert_eq!((undone.state, undone.decided_ms), (State::New, T + 4), "an undo is a decision too, so it reaches the phone");
}

#[test]
fn an_updated_notification_archives_only_what_the_person_left_alone() {
    let mut s = Store::open(&scratch("replace")).unwrap();
    let (a, b) = (msg("a", T), msg("b", T));
    s.add(a.clone());
    s.add(b.clone());
    s.set_state(&b.id, State::Todo, T + 1).unwrap();
    s.replaced(&a.id);
    s.replaced(&b.id);
    assert_eq!(s.get(&a.id).unwrap().state, State::Archived);
    assert_eq!(s.get(&a.id).unwrap().decided_ms, 0, "nobody decided this: any decision of the person's beats it");
    assert_eq!(s.get(&b.id).unwrap().state, State::Todo, "a to-do stays on the list");
}

#[test]
fn the_same_line_later_in_the_day_comes_back_after_an_archive() {
    let mut s = Store::open(&scratch("again")).unwrap();
    let it = msg("Are you there?", T);
    assert!(s.arrived(it.clone()));
    s.set_state(&it.id, State::Archived, T + 1000).unwrap();
    // the same notification reaching this device a little late is not a new message
    assert!(!s.arrived(msg("Are you there?", T + 60_000)));
    assert_eq!(s.get(&it.id).unwrap().state, State::Archived);
    // asked again an hour later, it is
    assert!(s.arrived(msg("Are you there?", T + 3_600_000)));
    let i = s.get(&it.id).unwrap();
    assert_eq!((i.state, i.at_ms, i.decided_ms), (State::New, T + 3_600_000, T + 3_600_000));
    // one still on the to-do list stays there
    s.set_state(&it.id, State::Todo, T + 3_700_000).unwrap();
    assert!(!s.arrived(msg("Are you there?", T + 9_000_000)));
    assert_eq!(s.get(&it.id).unwrap().state, State::Todo);
}
