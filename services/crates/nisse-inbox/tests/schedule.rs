// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940i: the entries of the Schedule box: found in watched windows or added by the person, hidden by them, and the same on a paired device.
use nisse_inbox::schedule::{Caught, Entry, EntryState, Origin, Schedule, When};
use std::fs;
use std::path::PathBuf;

const HOUR: u64 = 3_600_000;
const DAY: u64 = 24 * HOUR;
/// 2026-12-28 15:00 UTC, a Monday
const MON: u64 = 1_798_470_000_000;
const NOW: u64 = MON - 2 * DAY;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-schedule-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

fn open(name: &str) -> Schedule {
    Schedule::open(&scratch(name)).unwrap()
}

fn at(title: &str, start_ms: u64) -> Caught {
    Caught { source: "mail".into(), app: "Mail".into(), title: title.into(), when: When::Time { start_ms, end_ms: start_ms + HOUR }, recurring: false }
}

fn weekly(title: &str, start_ms: u64) -> Caught {
    Caught { recurring: true, ..at(title, start_ms) }
}

fn days(title: &str, first: &str, last: &str) -> Caught {
    Caught { when: When::Days { first: first.into(), last: last.into() }, ..at(title, 0) }
}

fn titles(s: &Schedule) -> Vec<String> {
    s.upcoming(NOW, "2026-12-26", &|_| NOW).iter().map(|e| e.title.clone()).collect()
}

fn only(s: &Schedule) -> Entry {
    let all = s.since(0, 0).entries;
    assert_eq!(all.len(), 1, "{all:?}");
    all[0].entry.clone()
}

#[test]
fn what_was_caught_is_an_entry_once_however_often_it_is_seen() {
    let mut s = open("once");
    assert_eq!(s.note(vec![at("Budget review", MON)], NOW), 1);
    assert_eq!(s.note(vec![at("Budget review", MON)], NOW + 1000), 0);
    assert_eq!(s.note(vec![at("budget  Review!", MON)], NOW + 2000), 0, "the same words");
    let e = only(&s);
    assert_eq!((e.title.as_str(), e.start_ms, e.end_ms, e.origin, e.app.as_str()), ("Budget review", MON, MON + HOUR, Origin::Caught, "Mail"));
    assert_eq!(e.id.len(), 32);
}

#[test]
fn two_apps_that_show_one_meeting_make_one_entry() {
    let mut s = open("two-apps");
    s.note(vec![at("Budget review", MON)], NOW);
    assert_eq!(s.note(vec![Caught { source: "chat".into(), app: "Chat".into(), ..at("Budget review", MON) }], NOW), 0);
}

#[test]
fn a_meeting_that_moved_is_the_same_entry_and_two_of_one_name_are_two() {
    let mut s = open("moved");
    s.note(vec![at("Focus call", MON)], NOW);
    assert_eq!(s.note(vec![at("Focus call", MON + HOUR)], NOW + 5), 1);
    let e = only(&s);
    assert_eq!((e.start_ms, e.changed_ms), (MON + HOUR, NOW + 5));
    assert_eq!(s.note(vec![at("Focus call", MON + HOUR), at("Focus call", MON + 4 * HOUR)], NOW), 1, "both are on the screen, so neither moved");
    assert_eq!(s.since(0, 0).entries.len(), 2);
    assert_eq!(s.note(vec![at("Focus call", MON + 7 * DAY)], NOW), 3, "next week's is another one, and now all three are known to repeat");
    assert!(s.since(0, 0).entries.iter().all(|c| c.entry.recurring));
}

#[test]
fn an_end_and_a_repeat_once_seen_are_not_lost_again() {
    let mut s = open("sticky");
    s.note(vec![weekly("Team sync", MON)], NOW);
    let less = Caught { recurring: false, when: When::Time { start_ms: MON, end_ms: 0 }, ..at("Team sync", 0) };
    assert_eq!(s.note(vec![less], NOW), 0);
    let e = only(&s);
    assert!(e.recurring && e.end_ms == MON + HOUR);
}

#[test]
fn a_time_gone_by_without_an_end_is_no_event() {
    let mut s = open("sent");
    let sent = |start_ms| Caught { when: When::Time { start_ms, end_ms: 0 }, ..at("Invoice", 0) };
    assert_eq!(s.note(vec![sent(NOW - 10 * 60_000)], NOW), 0, "a mail that came ten minutes ago");
    assert_eq!(s.note(vec![sent(NOW + HOUR)], NOW), 1);
    assert_eq!(s.note(vec![sent(NOW + HOUR)], NOW + HOUR + 60_000), 0);
    assert_eq!(s.since(0, 0).entries.len(), 1, "one that was known before it began stays");
}

#[test]
fn what_is_over_is_not_noted_and_not_listed() {
    let mut s = open("over");
    assert_eq!(s.note(vec![at("Yesterday", NOW - DAY), days("Old trip", "2026-12-20", "2026-12-22")], NOW), 0);
    s.note(vec![at("Now on", NOW - HOUR / 2), days("Trip", "2026-12-25", "2026-12-26"), at("Later", MON)], NOW);
    assert_eq!(titles(&s), ["Now on", "Trip", "Later"]);
    assert_eq!(s.upcoming(NOW + HOUR, "2026-12-27", &|_| MON).len(), 1, "the call and the trip are over");
}

#[test]
fn all_day_entries_stand_before_the_times_of_their_day() {
    let mut s = open("order");
    let midnight = MON - 15 * HOUR;
    s.note(vec![at("Call", MON), days("Offsite", "2026-12-28", "2026-12-29"), at("Early", midnight)], NOW);
    let got: Vec<String> = s.upcoming(NOW, "2026-12-26", &|_| midnight).into_iter().map(|e| e.title).collect();
    assert_eq!(got, ["Offsite", "Early", "Call"]);
}

#[test]
fn the_person_adds_an_entry() {
    let mut s = open("add");
    let id = s.add("  Dentist ", When::Time { start_ms: MON, end_ms: 0 }, NOW).unwrap();
    let e = only(&s);
    assert_eq!((e.id.as_str(), e.title.as_str(), e.origin, e.source.as_str(), e.app.as_str()), (id.as_str(), "Dentist", Origin::Person, "", ""));
    assert_ne!(s.add("Dentist", When::Time { start_ms: MON, end_ms: 0 }, NOW).unwrap(), id, "asked for twice is two");
    assert!(s.add("  ", When::Time { start_ms: MON, end_ms: 0 }, NOW).is_none());
    assert!(s.add("Trip", When::Days { first: "2026-13-01".into(), last: "2026-13-01".into() }, NOW).is_none());
    assert!(s.add("Trip", When::Days { first: "2026-12-30".into(), last: "2026-12-28".into() }, NOW).is_none(), "it ends before it starts");
    assert_eq!(s.note(vec![at("Dentist", MON)], NOW), 0, "seen in an app afterwards it is the same one");
}

#[test]
fn hide_takes_one_away_and_it_stays_away() {
    let mut s = open("hide");
    s.note(vec![at("Webinar", MON), at("Budget review", MON)], NOW);
    let id = s.since(0, 0).entries.iter().find(|c| c.entry.title == "Webinar").unwrap().entry.id.clone();
    assert!(s.set_hidden(&id, true, NOW));
    assert_eq!(titles(&s), ["Budget review"]);
    assert_eq!(s.note(vec![at("Webinar", MON)], NOW + 1), 0);
    assert_eq!(s.note(vec![at("Webinar", MON + HOUR)], NOW + 1), 1, "it moved");
    assert_eq!(titles(&s), ["Budget review"], "and is still hidden");
    assert!(s.set_hidden(&id, false, NOW + 2));
    assert_eq!(titles(&s).len(), 2);
    assert!(!s.set_hidden("nope", true, NOW));
}

#[test]
fn hide_on_a_repeating_one_hides_all_of_them_now_and_later() {
    let mut s = open("series");
    s.note(vec![weekly("Office hours", MON), weekly("Office hours", MON + 7 * DAY), weekly("Team sync", MON)], NOW);
    let id = s.since(0, 0).entries[0].entry.id.clone();
    s.set_hidden(&id, true, NOW);
    assert_eq!(titles(&s), ["Team sync"]);
    assert_eq!(s.note(vec![at("Office Hours", MON + 14 * DAY)], NOW), 0, "a later one never comes, even when it does not look repeated");
    // long after all of those are over
    s.forget_old(MON + 60 * DAY).unwrap();
    assert_eq!(s.note(vec![weekly("Office hours", MON + 70 * DAY)], MON + 60 * DAY), 0);
    let same_name_elsewhere = Caught { source: "chat".into(), app: "Chat".into(), ..weekly("Office hours", MON + 71 * DAY) };
    assert_eq!(s.note(vec![same_name_elsewhere], MON + 60 * DAY), 1, "another app's is another series");
}

#[test]
fn undo_brings_the_whole_series_back() {
    let mut s = open("undo");
    s.note(vec![weekly("Office hours", MON), weekly("Office hours", MON + 7 * DAY)], NOW);
    let id = s.since(0, 0).entries[1].entry.id.clone();
    s.set_hidden(&id, true, NOW);
    assert!(titles(&s).is_empty());
    s.set_hidden(&id, false, NOW + 1);
    assert_eq!(titles(&s).len(), 2);
    assert_eq!(s.note(vec![weekly("Office hours", MON + 14 * DAY)], NOW), 1);
}

#[test]
fn hides_teach_the_judge_and_an_entry_the_person_deletes_does_not() {
    let mut s = open("teach");
    s.note(vec![at("Webinar", MON)], NOW);
    let caught = only(&s).id;
    let own = s.add("Dentist", When::Time { start_ms: MON, end_ms: 0 }, NOW).unwrap();
    s.set_hidden(&caught, true, NOW);
    s.set_hidden(&own, true, NOW);
    assert_eq!(s.hidden_titles(10), ["Webinar"]);
    s.set_hidden(&caught, false, NOW + 1);
    assert!(s.hidden_titles(10).is_empty(), "an undo is unlearned");
}

#[test]
fn a_restart_keeps_everything_and_a_broken_file_starts_a_new_book() {
    let dir = scratch("restart");
    let mut s = Schedule::open(&dir).unwrap();
    s.note(vec![weekly("Office hours", MON), at("Budget review", MON)], NOW);
    let id = s.since(0, 0).entries[0].entry.id.clone();
    s.set_hidden(&id, true, NOW);
    let (book, page) = (s.book().to_string(), s.since(0, 0));
    drop(s);
    let mut s = Schedule::open(&dir).unwrap();
    assert_eq!((s.book(), s.since(0, 0)), (book.as_str(), page));
    assert_eq!(s.hidden_titles(10), ["Office hours"]);
    assert_eq!(s.note(vec![weekly("Office hours", MON + 7 * DAY)], NOW), 0);
    drop(s);
    fs::write(dir.join("schedule.json"), "{ cut sho").unwrap();
    let s = Schedule::open(&dir).unwrap();
    assert_ne!(s.book(), book);
    assert!(s.since(0, 0).entries.is_empty());
    assert!(dir.join("schedule.json.broken").exists(), "kept, not thrown away");
}

#[test]
fn pages_follow_the_changes() {
    let mut s = open("pages");
    s.note(vec![at("A", MON), at("B", MON), at("C", MON)], NOW);
    let first = s.since(0, 2);
    assert!(first.has_more && first.entries.len() == 2);
    let rest = s.since(first.next, 2);
    assert!(!rest.has_more && rest.entries.len() == 1);
    let a = first.entries[0].entry.id.clone();
    s.set_hidden(&a, true, NOW);
    let news = s.since(rest.next, 0);
    assert_eq!((news.entries.len(), news.entries[0].entry.id.as_str(), news.entries[0].entry.state), (1, a.as_str(), EntryState::Hidden));
    assert_eq!(s.since(news.next, 0).next, news.next);
}

fn sent(title: &str) -> Entry {
    Entry {
        id: "a".repeat(32),
        title: title.into(),
        all_day: false,
        start_ms: MON,
        end_ms: 0,
        first_day: String::new(),
        last_day: String::new(),
        origin: Origin::Person,
        source: String::new(),
        app: String::new(),
        recurring: false,
        state: EntryState::Shown,
        decided_ms: 0,
        changed_ms: NOW,
    }
}

#[test]
fn a_device_adds_changes_and_hides() {
    let mut s = open("device");
    assert_eq!(s.apply(vec![sent("Dentist")], NOW).added, 1);
    assert_eq!(s.apply(vec![sent("Dentist")], NOW).unchanged, 1);
    assert_eq!(s.apply(vec![Entry { start_ms: MON + HOUR, changed_ms: NOW + 5, ..sent("Dentist, moved") }], NOW + 5).updated, 1);
    assert_eq!((only(&s).title.as_str(), only(&s).start_ms), ("Dentist, moved", MON + HOUR));
    assert_eq!(s.apply(vec![Entry { changed_ms: NOW + 4, ..sent("Late news") }], NOW + 5).unchanged, 1);
    // a hide that carries older words changes the state alone
    assert_eq!(s.apply(vec![Entry { state: EntryState::Hidden, decided_ms: NOW + 6, ..sent("Dentist") }], NOW + 6).updated, 1);
    assert_eq!((only(&s).title.as_str(), only(&s).state), ("Dentist, moved", EntryState::Hidden));
}

#[test]
fn a_hide_on_a_device_takes_the_series_with_it_here() {
    let mut s = open("device-series");
    s.note(vec![weekly("Office hours", MON), weekly("Office hours", MON + 7 * DAY)], NOW);
    let mut one = s.since(0, 0).entries[0].entry.clone();
    one.state = EntryState::Hidden;
    one.decided_ms = NOW + 1;
    assert_eq!(s.apply(vec![one.clone()], NOW + 2).updated, 1);
    assert!(titles(&s).is_empty());
    assert!(s.since(0, 0).entries.iter().all(|c| c.entry.decided_ms == NOW + 1), "with the time the person did it");
    assert_eq!(s.note(vec![weekly("Office hours", MON + 14 * DAY)], NOW + 3), 0);
    assert_eq!(s.hidden_titles(5), ["Office hours"]);
    let before = s.since(0, 0);
    s.apply(vec![one], NOW + 4);
    assert_eq!(s.since(0, 0), before, "sent again it changes nothing");
}

#[test]
fn any_order_of_arrival_ends_the_same() {
    let day = "2026-12-28".to_string();
    let versions = [
        sent("A"),
        sent("B"),
        Entry { start_ms: MON + HOUR, ..sent("B") },
        Entry { changed_ms: NOW - 1, state: EntryState::Hidden, decided_ms: NOW - 5, ..sent("C") },
        Entry { changed_ms: NOW - 2, state: EntryState::Shown, decided_ms: NOW - 5, ..sent("D") },
        Entry { changed_ms: NOW - 2, decided_ms: NOW - 4, all_day: true, start_ms: 0, first_day: day.clone(), last_day: day, ..sent("E") },
    ];
    let mut ends = Vec::new();
    for turn in 0..versions.len() {
        for reverse in [false, true] {
            let mut order = versions.to_vec();
            order.rotate_left(turn);
            if reverse {
                order.reverse();
            }
            let mut s = open(&format!("orders-{turn}-{reverse}"));
            for v in order {
                s.apply(vec![v], NOW);
            }
            ends.push(only(&s));
        }
    }
    assert!(ends.iter().all(|e| *e == ends[0]), "{ends:?}");
    assert_eq!((ends[0].title.as_str(), ends[0].start_ms, ends[0].state), ("B", MON + HOUR, EntryState::Shown));
}

#[test]
fn what_a_device_sends_is_held_to_the_format() {
    let mut s = open("checked");
    let bad = [
        Entry { id: "short".into(), ..sent("A") },
        Entry { id: "A".repeat(32), ..sent("A") },
        Entry { title: " \n ".into(), ..sent("A") },
        Entry { start_ms: 0, ..sent("A") },
        Entry { all_day: true, ..sent("A") },
        Entry { all_day: true, first_day: "2026-02-30".into(), last_day: "2026-02-30".into(), ..sent("A") },
    ];
    let n = bad.len() as u32;
    assert_eq!(s.apply(bad.to_vec(), NOW).refused, n);
    let title = format!("<b>One</b>\n{}", "x".repeat(400));
    let messy = Entry { end_ms: 5, source: "mail".into(), app: "Mail".into(), decided_ms: NOW * 2, changed_ms: NOW * 2, ..sent(&title) };
    assert_eq!(s.apply(vec![messy], NOW).added, 1);
    let e = only(&s);
    assert!(e.title.starts_with("One x") && e.title.chars().count() <= 160);
    assert_eq!((e.end_ms, e.source.as_str(), e.app.as_str()), (0, "", ""), "an end before the start is none; the person's own names no app");
    assert_eq!((e.decided_ms, e.changed_ms), (NOW, NOW), "no time is ahead");
}

#[test]
fn an_entry_is_forgotten_seven_days_after_it_ended_or_was_hidden() {
    let mut s = open("forget");
    s.note(vec![at("Call", MON), days("Trip", "2026-12-28", "2026-12-30"), at("Hidden late", MON + DAY)], NOW);
    let late = s.since(0, 0).entries.iter().find(|c| c.entry.title == "Hidden late").unwrap().entry.id.clone();
    s.set_hidden(&late, true, MON + 5 * DAY);
    assert_eq!(s.forget_old(MON + HOUR + 7 * DAY - 1).unwrap(), 0);
    assert_eq!(s.forget_old(MON + HOUR + 7 * DAY).unwrap(), 1);
    let trip_over = MON - 15 * HOUR + 3 * DAY;
    assert_eq!(s.forget_old(trip_over + 7 * DAY).unwrap(), 1, "the day after its last day, at midnight UTC");
    let rev = s.since(0, 0).next;
    assert_eq!(s.forget_old(MON + 12 * DAY).unwrap(), 1);
    assert_eq!(s.apply(vec![Entry { end_ms: MON + HOUR, ..sent("Call") }], MON + 20 * DAY).unchanged, 1, "taken back from nobody");
    s.note(vec![at("New", MON + 30 * DAY)], MON + 20 * DAY);
    assert!(s.since(rev, 0).entries[0].rev > rev, "a number is never used twice");
}

#[test]
fn the_format_on_the_wire() {
    let mut s = open("wire");
    s.note(vec![days("Offsite", "2026-12-28", "2026-12-29")], NOW);
    let page = serde_json::to_value(s.since(0, 0)).unwrap();
    let mut e = page["entries"][0].clone();
    e["id"] = "x".into();
    assert_eq!(
        e,
        serde_json::json!({"v":1,"id":"x","title":"Offsite","all_day":true,"start_ms":0,"end_ms":0,"first_day":"2026-12-28","last_day":"2026-12-29",
            "origin":"caught","source":"mail","app":"Mail","recurring":false,"state":"shown","decided_ms":0,"changed_ms":NOW,"rev":1})
    );
    // what may be left out, and a field from a later version
    let small = format!(r#"{{"v":1,"id":"{}","title":"T","start_ms":{MON},"origin":"person","state":"shown","color":"red"}}"#, "b".repeat(32));
    assert_eq!(s.apply(vec![serde_json::from_str(&small).unwrap()], NOW).added, 1);
}
