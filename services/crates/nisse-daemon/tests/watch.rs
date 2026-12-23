// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 13: reading the windows of the watched apps and turning what is found into items, and the rule for which model may read them.
use std::cell::RefCell;
use std::fs;
use std::path::PathBuf;

use nisse_daemon::watch::{decide_mode, parse_summary, poll_once, read_choice, summary_prompt, write_choice, CloudChoice, LocalModel, PollState, ReadMode, Summarizer};
use nisse_inbox::watchlist::{WatchList, WindowReader};
use nisse_inbox::{State, Store};

fn scratch(name: &str) -> PathBuf {
    let dir = std::env::temp_dir().join(format!("nisse-watch-poll-{}-{name}", std::process::id()));
    let _ = fs::remove_dir_all(&dir);
    fs::create_dir_all(&dir).unwrap();
    dir
}

/// Window text per app, changeable between polls.
struct Windows {
    text: RefCell<Vec<(String, String)>>,
    asked: RefCell<Vec<String>>,
}

impl Windows {
    fn new(items: &[(&str, &str)]) -> Windows {
        Windows { text: RefCell::new(items.iter().map(|(a, t)| (a.to_string(), t.to_string())).collect()), asked: RefCell::new(Vec::new()) }
    }
    fn set(&self, app: &str, text: &str) {
        let mut t = self.text.borrow_mut();
        t.retain(|(a, _)| a != app);
        t.push((app.to_string(), text.to_string()));
    }
}

impl WindowReader for Windows {
    fn read(&self, app_id: &str) -> Option<String> {
        self.asked.borrow_mut().push(app_id.to_string());
        self.text.borrow().iter().find(|(a, _)| a == app_id).map(|(_, t)| t.clone())
    }
}

/// Summarizes to the first sentence, as the plan's fake does; None for text with no sentence.
struct FirstSentence;
impl Summarizer for FirstSentence {
    fn summarize(&self, _app_id: &str, text: &str) -> Option<(String, String)> {
        let line = text.split('.').next()?.trim();
        if line.is_empty() {
            None
        } else {
            Some(("Window".to_string(), line.to_string()))
        }
    }
}

fn setup(name: &str, apps: &[&str]) -> (WatchList, Store, PollState) {
    let dir = scratch(name);
    let mut list = WatchList::open(&dir.join("inbox")).unwrap();
    for a in apps {
        list.add(a).unwrap();
    }
    (list, Store::open(&dir.join("inbox")).unwrap(), PollState::default())
}

#[test]
fn poll_adds_an_item_per_new_text() {
    let (list, mut store, mut state) = setup("new", &["teams", "mail"]);
    let windows = Windows::new(&[("teams", "Dana asked for the deck. More text."), ("mail", "Invoice 4411 is due. Pay soon.")]);
    let added = poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 1000);
    assert_eq!(added, 2);
    let items = store.list(&[State::New]);
    assert_eq!(items.len(), 2);
    assert!(items.iter().any(|i| i.source == "teams" && i.summary == "Dana asked for the deck"));
    assert!(items.iter().any(|i| i.source == "mail" && i.summary == "Invoice 4411 is due"));
}

#[test]
fn unchanged_text_adds_nothing() {
    let (list, mut store, mut state) = setup("same", &["mail"]);
    let windows = Windows::new(&[("mail", "Invoice 4411 is due. Pay soon.")]);
    assert_eq!(poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 1000), 1);
    assert_eq!(poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 31_000), 0, "the same window twice is one item");
    windows.set("mail", "Invoice 4412 is due. Pay soon.");
    assert_eq!(poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 61_000), 1, "changed text is read again");
}

#[test]
fn a_fresh_start_does_not_repeat_what_was_already_seen() {
    let (list, mut store, mut state) = setup("restart", &["mail"]);
    let windows = Windows::new(&[("mail", "Invoice 4411 is due. Pay soon.")]);
    poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 1000);
    let mut fresh = PollState::default(); // the daemon restarted: the item id is the same, so the store refuses the second
    assert_eq!(poll_once(&list, &windows, &FirstSentence, &mut store, &mut fresh, 1000), 0);
    assert_eq!(store.list(&[State::New]).len(), 1);
}

#[test]
fn unlisted_app_is_never_read() {
    let (list, mut store, mut state) = setup("unlisted", &["mail"]);
    let windows = Windows::new(&[("mail", "Hello there. Bye."), ("banking", "Balance is 100. Secret.")]);
    poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 1000);
    assert_eq!(*windows.asked.borrow(), vec!["mail".to_string()]);
    assert!(store.list(&[State::New]).iter().all(|i| i.source != "banking"));
}

#[test]
fn text_that_gives_no_summary_adds_nothing() {
    let (list, mut store, mut state) = setup("nosummary", &["mail"]);
    let windows = Windows::new(&[("mail", "")]);
    assert_eq!(poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 1000), 0);
}

#[test]
fn a_capable_machine_reads_locally_whatever_was_said_about_the_cloud() {
    for choice in [CloudChoice::Unasked, CloudChoice::Yes, CloudChoice::No] {
        assert_eq!(decide_mode(LocalModel::Capable, choice), ReadMode::Local);
    }
}

#[test]
fn small_machine_without_a_yes_never_polls_the_cloud() {
    assert_eq!(decide_mode(LocalModel::Slow, CloudChoice::Unasked), ReadMode::AskFirst, "nothing is read until the person has been asked once");
    assert_eq!(decide_mode(LocalModel::None, CloudChoice::Unasked), ReadMode::AskFirst);
    assert!(!ReadMode::AskFirst.reads());
}

#[test]
fn cloud_only_after_yes() {
    assert_eq!(decide_mode(LocalModel::Slow, CloudChoice::Yes), ReadMode::Cloud);
    assert_eq!(decide_mode(LocalModel::None, CloudChoice::Yes), ReadMode::Cloud);
    assert_ne!(decide_mode(LocalModel::Slow, CloudChoice::No), ReadMode::Cloud);
    assert_ne!(decide_mode(LocalModel::None, CloudChoice::No), ReadMode::Cloud);
}

#[test]
fn a_refusal_reads_slowly_with_what_runs_or_not_at_all() {
    assert_eq!(decide_mode(LocalModel::Slow, CloudChoice::No), ReadMode::SlowLocal);
    assert_eq!(decide_mode(LocalModel::None, CloudChoice::No), ReadMode::Off, "notifications only");
    assert!(ReadMode::SlowLocal.reads() && !ReadMode::Off.reads());
    assert!(ReadMode::SlowLocal.interval_secs() > ReadMode::Local.interval_secs(), "slower, so a small computer is not kept busy");
    assert_eq!(ReadMode::Local.interval_secs(), 30);
}

#[test]
fn a_model_answer_becomes_a_sender_and_a_line() {
    assert_eq!(parse_summary("Dana | Asked for the deck by 3"), Some(("Dana".to_string(), "Asked for the deck by 3".to_string())));
    assert_eq!(parse_summary("\n  Dana Smith |  Standup moved to 10  \nsecond line ignored"), Some(("Dana Smith".to_string(), "Standup moved to 10".to_string())));
    assert_eq!(parse_summary("```\nAnn | Invoice due\n```"), Some(("Ann".to_string(), "Invoice due".to_string())), "a fenced answer still reads");
}

#[test]
fn nothing_to_report_adds_nothing() {
    for none in ["NONE", "none", "None.", "  NONE \n", "", "   ", "| ", "Dana |", "| text without a sender"] {
        assert_eq!(parse_summary(none), None, "{none:?}");
    }
    assert_eq!(parse_summary("I could not find anything that needs you."), None, "an answer not in the form is dropped, not guessed at");
}

#[test]
fn the_answer_is_cut_to_item_size() {
    let long = format!("{} | {}", "S".repeat(200), "word ".repeat(100));
    let (sender, line) = parse_summary(&long).unwrap();
    assert!(sender.chars().count() <= 60);
    assert!(line.chars().count() <= 160);
}

#[test]
fn the_prompt_carries_the_text_the_app_and_the_form_of_the_answer() {
    let p = summary_prompt("org.kde.kmail2", "Dana: can you review the deck?");
    assert!(p.contains("org.kde.kmail2") && p.contains("Dana: can you review the deck?"));
    assert!(p.contains("NONE"), "it says how to answer when nothing needs the person");
    assert!(p.contains("SENDER | LINE"));
    let big = summary_prompt("x.y", &"a".repeat(50_000));
    assert!(big.len() < 8_000, "the window text is cut: {}", big.len());
}

#[test]
fn the_cloud_answer_is_kept_in_a_file() {
    let dir = scratch("choice");
    let file = dir.join("cloud-watching");
    assert_eq!(read_choice(&file), CloudChoice::Unasked, "no file, not asked");
    write_choice(&file, CloudChoice::Yes).unwrap();
    assert_eq!(read_choice(&file), CloudChoice::Yes);
    write_choice(&file, CloudChoice::No).unwrap();
    assert_eq!(read_choice(&file), CloudChoice::No);
    fs::write(&file, "maybe").unwrap();
    assert_eq!(read_choice(&file), CloudChoice::Unasked, "anything else is not an answer");
}
