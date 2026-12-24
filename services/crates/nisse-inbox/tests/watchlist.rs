// SPDX-License-Identifier: GPL-2.0-or-later
// N-940 task 10: the apps the person put on the watch list, and the rule that only those are ever read.
use nisse_inbox::watchlist::{read_watched, WatchList, WindowReader};
use std::cell::RefCell;
use std::fs;
use std::path::PathBuf;

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-watch-{name}-{}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// Counts which apps it was asked to read and answers with a line of text for each.
struct Counting {
    asked: RefCell<Vec<String>>,
}

impl WindowReader for Counting {
    fn read(&self, app_id: &str) -> Option<String> {
        self.asked.borrow_mut().push(app_id.to_string());
        if app_id == "gone" {
            None
        } else {
            Some(format!("text of {app_id}"))
        }
    }
}

fn counting() -> Counting {
    Counting { asked: RefCell::new(Vec::new()) }
}

#[test]
fn only_listed_apps_are_read() {
    let mut w = WatchList::open(&scratch("only")).unwrap();
    w.add("org.kde.kmail2").unwrap();
    let r = counting();
    let got = read_watched(&w, &r);
    assert_eq!(*r.asked.borrow(), vec!["org.kde.kmail2".to_string()], "no other app was asked for");
    assert_eq!(got, vec![("org.kde.kmail2".to_string(), "text of org.kde.kmail2".to_string())]);
}

#[test]
fn an_empty_list_reads_nothing() {
    let w = WatchList::open(&scratch("empty")).unwrap();
    let r = counting();
    assert!(read_watched(&w, &r).is_empty());
    assert!(r.asked.borrow().is_empty());
}

#[test]
fn unwatch_stops_reading() {
    let mut w = WatchList::open(&scratch("unwatch")).unwrap();
    w.add("teams").unwrap();
    w.add("mail").unwrap();
    w.remove("teams").unwrap();
    let r = counting();
    read_watched(&w, &r);
    assert_eq!(*r.asked.borrow(), vec!["mail".to_string()]);
    assert!(!w.contains("teams"));
}

#[test]
fn an_app_with_no_window_text_is_skipped_not_an_error() {
    let mut w = WatchList::open(&scratch("gone")).unwrap();
    w.add("gone").unwrap();
    w.add("mail").unwrap();
    let got = read_watched(&w, &counting());
    assert_eq!(got.len(), 1);
    assert_eq!(got[0].0, "mail");
}

#[test]
fn the_list_survives_a_restart() {
    let dir = scratch("restart");
    {
        let mut w = WatchList::open(&dir).unwrap();
        w.add("teams").unwrap();
        w.add("mail").unwrap();
        w.remove("teams").unwrap();
    }
    let w = WatchList::open(&dir).unwrap();
    assert_eq!(w.list(), vec!["mail".to_string()]);
}

#[test]
fn adding_twice_keeps_one_and_the_list_is_sorted() {
    let mut w = WatchList::open(&scratch("dupe")).unwrap();
    w.add("zed").unwrap();
    w.add("alpha").unwrap();
    w.add("zed").unwrap();
    assert_eq!(w.list(), vec!["alpha".to_string(), "zed".to_string()]);
}

#[test]
fn a_damaged_file_starts_an_empty_list_and_is_not_a_crash() {
    let dir = scratch("damaged");
    fs::write(dir.join("watched.json"), "{ this is not json").unwrap();
    let mut w = WatchList::open(&dir).unwrap();
    assert!(w.list().is_empty());
    w.add("mail").unwrap();
    assert_eq!(WatchList::open(&dir).unwrap().list(), vec!["mail".to_string()]);
}

#[test]
fn an_app_id_that_is_not_an_app_id_is_refused() {
    let mut w = WatchList::open(&scratch("bad")).unwrap();
    for bad in ["", "   ", "has space", "new\nline", &"x".repeat(200)] {
        assert!(w.add(bad).is_err(), "{bad:?} must be refused");
    }
    assert!(w.list().is_empty());
}

#[test]
fn an_app_has_one_spelling_with_or_without_the_file_ending() {
    let dir = scratch("spelling");
    let mut w = WatchList::open(&dir).unwrap();
    w.add("org.kde.konsole.desktop").unwrap();
    w.add("org.kde.konsole").unwrap();
    assert_eq!(w.list(), ["org.kde.konsole"], "the window reader matches on the last word of the id");
    assert!(w.contains("org.kde.konsole.desktop"));
    w.remove("org.kde.konsole.desktop").unwrap();
    assert!(w.list().is_empty());
    fs::write(dir.join("watched.json"), "[\"org.kde.kate.desktop\"]").unwrap();
    assert_eq!(WatchList::open(&dir).unwrap().list(), ["org.kde.kate"], "a list written with the ending still works");
}
