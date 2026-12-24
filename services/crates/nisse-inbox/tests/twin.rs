// SPDX-License-Identifier: GPL-2.0-or-later
// N-940e: a message the computer's app and the tablet's app both saw is one row, and what the person does to it is done to both copies.
use nisse_inbox::twin::twins;
use nisse_inbox::{item_id, sync, Item, Kind, State, Store};
use std::fs;
use std::path::PathBuf;

const T: u64 = 1_800_000_000_000;

fn msg(label: Option<&str>, sender: &str, line: &str, at_ms: u64) -> Item {
    let source = label.map_or("Teams", |_| "com.microsoft.teams");
    Item { id: item_id(source, sender, at_ms, line), source: source.into(), sender: sender.into(), summary: line.into(), at_ms, state: State::New, kind: Kind::Message, decided_ms: 0, label: label.map(String::from) }
}
fn here(sender: &str, line: &str, at_ms: u64) -> Item {
    msg(None, sender, line, at_ms)
}
fn tablet(sender: &str, line: &str, at_ms: u64) -> Item {
    msg(Some("Teams"), sender, line, at_ms)
}

fn store(name: &str) -> Store {
    let dir: PathBuf = std::env::temp_dir().join(format!("nisse-twin-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    Store::open(&dir).unwrap()
}

#[test]
fn the_rule_is_the_launchers() {
    let long = "The meeting moved to three o'clock on Friday";
    for (a, b, same) in [
        (here("Sam", "Lunch at noon?", T), tablet("sam", "lunch at  noon", T + 5_000), true),
        (here("Sam Lee", "On my way", T), tablet("Sam", "Sam: on my way", T + 5_000), true),
        (here("Sam Lee", "On my way", T), tablet("Sam", "on my way", T + 600_001), false), // a first name is enough only at the same time
        (here("Sam", long, T), tablet("Sam", &format!("{long}, see you there"), T), true),
        (here("Sam", "ok", T), tablet("Sam", "ok then", T), false),
        (here("Sam", "Lunch at noon?", T), tablet("Alex", "Lunch at noon?", T), false),
        (here("Sam", "Lunch at noon?", T), tablet("Sam", "Lunch at one?", T), false),
        (here("Sam", "Lunch at noon?", T), tablet("Sam", "Lunch at noon?", T + 86_400_001), false),
        (here("Sam", "Lunch at noon?", T), here("Sam", "lunch at noon", T), false), // two on one computer are its own business
        (here("Sam", "...", T), tablet("Sam", "!!!", T), false),
        (here("Sam", "Note: buy milk", T), tablet("Sam", "buy milk", T), false),
    ] {
        assert_eq!(twins(&a, &b), same, "{} / {}", a.summary, b.summary);
        assert_eq!(twins(&b, &a), same, "either way round");
    }
}

#[test]
fn both_copies_are_one_row_and_one_action() {
    let mut s = store("row");
    let (a, b, other) = (here("Sam Lee", "On my way", T), tablet("Sam", "Sam: On my way", T + 4_000), tablet("Ann", "Invoice", T));
    s.arrived(a.clone());
    sync::apply(&mut s, vec![b.clone(), other.clone()], T + 10_000);
    let shown: Vec<String> = s.list(&[State::New]).into_iter().map(|i| i.id).collect();
    assert_eq!(shown, vec![a.id.clone(), other.id.clone()], "the computer's own copy is the one shown: it can be opened here");

    s.set_state(&a.id, State::Archived, T + 20_000).unwrap();
    assert_eq!(s.get(&b.id).unwrap().state, State::Archived);
    assert_eq!(s.list(&[State::New]).len(), 1);
    let sent = sync::changes_since(&s, 0, 0).items;
    assert_eq!(sent.iter().filter(|c| c.item.state == State::Archived).count(), 2, "the tablet hears of both");

    assert_eq!(s.undo_last(T + 30_000).unwrap(), a.id, "one undo brings both back");
    assert!([&a.id, &b.id].iter().all(|id| s.get(id).unwrap().state == State::New));
    assert_eq!(s.list(&[State::New]).len(), 2);
}

#[test]
fn a_copy_that_comes_after_the_answer_is_answered_too() {
    let mut s = store("late");
    let a = here("Sam", "Are you there?", T);
    s.arrived(a.clone());
    s.set_state(&a.id, State::Answered, T + 60_000).unwrap();
    let late = tablet("Sam", "Are you there?", T + 120_000);
    sync::apply(&mut s, vec![late.clone()], T + 130_000);
    let it = s.get(&late.id).unwrap();
    assert_eq!((it.state, it.decided_ms), (State::Answered, T + 60_000));

    // the other way round: dealt with on the tablet before the computer's app showed it
    let mut done = tablet("Ann", "Invoice", T);
    done.state = State::Archived;
    done.decided_ms = T + 5_000;
    sync::apply(&mut s, vec![done], T + 6_000);
    let own = here("Ann", "Invoice", T + 60_000);
    assert!(!s.arrived(own.clone()), "nothing new for the person");
    assert_eq!(s.get(&own.id).unwrap().state, State::Archived);

    // much later it is a new message; and one the person brought back stays
    let again = tablet("Sam", "Are you there?", T + 60_000 + 700_000 + 1);
    sync::apply(&mut s, vec![again.clone()], T + 900_000);
    assert_eq!(s.get(&again.id).unwrap().state, State::New);
    let mut back = tablet("Sam", "are you there", T + 1_000);
    back.decided_ms = T + 90_000;
    sync::apply(&mut s, vec![back.clone()], T + 900_000);
    assert_eq!(s.get(&back.id).unwrap().state, State::New);
}
