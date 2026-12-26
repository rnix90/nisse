// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940 task 13: reading the windows of the watched apps and turning what is found into items, and the rule for which model may read them.
use std::cell::RefCell;
use std::fs;
use std::path::PathBuf;

use nisse_daemon::watch::{decide_mode, room_for_a_picture, parse_summary, note_all, look_once, picture_prompt, read_choice, read_once, summary_prompt, write_choice, CloudChoice, LocalModel, PictureReader, PollState, ReadMode, Summarizer};
use nisse_daemon::window_picture::{from_raw, Camera};
use nisse_inbox::watchlist::{WatchList, WindowReader};
use nisse_inbox::{State, Store};
use nisse_screen::frame::{png_decode, Frame};

/// A round as the daemon runs it: read, then note.
fn poll_once(list: &WatchList, reader: &dyn WindowReader, summarizer: &dyn Summarizer, store: &mut Store, state: &mut PollState, now_ms: u64) -> usize {
    let found = read_once(list, reader, summarizer, state, &|_| false);
    note_all(store, found, now_ms)
}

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

/// A window with sentences has more of them than the test is about; one without (a title) stays as short as it is.
fn as_shown(text: &str) -> String {
    if text.ends_with('.') {
        format!("{text} {}", "And more of the kind, as a window has. ".repeat(3))
    } else {
        text.to_string()
    }
}

impl Windows {
    fn new(items: &[(&str, &str)]) -> Windows {
        Windows { text: RefCell::new(items.iter().map(|(a, t)| (a.to_string(), as_shown(t))).collect()), asked: RefCell::new(Vec::new()) }
    }
    fn set(&self, app: &str, text: &str) {
        let mut t = self.text.borrow_mut();
        t.retain(|(a, _)| a != app);
        t.push((app.to_string(), as_shown(text)));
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

// ---- N-940f: apps that give no text are looked at

#[test]
fn a_model_that_copies_the_form_is_still_understood() {
    let said = |t: &str| parse_summary(t).map(|(a, b)| format!("{a}/{b}"));
    assert_eq!(said("SENDER | LINE: Dana Reed | Send the report by 5 PM.").as_deref(), Some("Dana Reed/Send the report by 5 PM."));
    assert_eq!(said("sender | line | Dana | Lunch?").as_deref(), Some("Dana/Lunch?"));
    assert_eq!(said("SENDER | LINE: NONE"), None);
    assert_eq!(said("Sender Services | Your parcel is here.").as_deref(), Some("Sender Services/Your parcel is here."));
}

/// Hands out drawn windows: a gray page with `lines` dark lines on it, or no window.
struct Drawn(RefCell<Option<usize>>);

fn page(lines: usize) -> Frame {
    let (w, h) = (1600u32, 1000u32);
    let mut rgb = vec![220u8; (w * h * 3) as usize];
    for n in 0..lines {
        for y in 40 + n * 60..40 + n * 60 + 20 {
            for x in 100..900 {
                rgb[(y * w as usize + x) * 3..][..3].fill(20);
            }
        }
    }
    Frame { w, h, rgb }
}

impl Camera for Drawn {
    fn picture(&self, _: &str) -> Option<Frame> {
        self.0.borrow().map(page)
    }
}

/// Answers with how often it was asked, and keeps the size of what it saw.
struct Eye(RefCell<Vec<(String, u32, u32)>>);

impl PictureReader for Eye {
    fn read_picture(&self, app_id: &str, png: &[u8]) -> Option<(String, String)> {
        let seen = png_decode(png).unwrap();
        self.0.borrow_mut().push((app_id.to_string(), seen.w, seen.h));
        Some(("Sam".into(), format!("Message {}", self.0.borrow().len())))
    }
}

#[test]
fn an_app_without_text_is_looked_at_and_one_with_text_is_not() {
    let (list, mut store, mut state) = setup("wordless", &["game", "titled", "mail"]);
    let windows = Windows::new(&[("mail", &"Dana asks for the report by five. ".repeat(4)), ("titled", "Untitled - Paint")]);
    poll_once(&list, &windows, &FirstSentence, &mut store, &mut state, 1000);
    let eye = Eye(RefCell::new(Vec::new()));
    let found = look_once(&Drawn(RefCell::new(Some(3))), &eye, &mut state, &mut |_, _| Some(false));
    let apps: Vec<&str> = found.iter().map(|f| f.0.as_str()).collect();
    assert_eq!(apps, ["game", "titled"], "a window that shows its title only is as good as silent");
    assert_eq!(eye.0.borrow()[0], ("game".into(), 1120, 700), "made smaller for a small computer");
    assert_eq!(note_all(&mut store, found, 1000), 2);
}

#[test]
fn a_window_is_looked_at_again_only_when_it_changed() {
    let (list, mut store, mut state) = setup("again", &["game"]);
    let nothing = Windows::new(&[]);
    let (camera, eye) = (Drawn(RefCell::new(Some(3))), Eye(RefCell::new(Vec::new())));
    let mut round = |camera: &Drawn| {
        poll_once(&list, &nothing, &FirstSentence, &mut store, &mut state, 1000);
        look_once(camera, &eye, &mut state, &mut |_, _| Some(false)).len()
    };
    assert_eq!(round(&camera), 1);
    assert_eq!(round(&camera), 0, "nothing changed");
    *camera.0.borrow_mut() = Some(4);
    assert_eq!(round(&camera), 1, "one new line is a change");
    *camera.0.borrow_mut() = None;
    assert_eq!(round(&camera), 0, "no window, or a minimized one");
}

#[test]
fn an_app_that_is_not_watched_is_never_looked_at() {
    let (list, mut store, mut state) = setup("unwatched", &[]);
    poll_once(&list, &Windows::new(&[]), &FirstSentence, &mut store, &mut state, 1000);
    let eye = Eye(RefCell::new(Vec::new()));
    assert!(look_once(&Drawn(RefCell::new(Some(3))), &eye, &mut state, &mut |_, _| Some(false)).is_empty());
    assert!(eye.0.borrow().is_empty());
}

#[test]
fn the_question_about_a_picture_wants_the_same_answer_as_the_one_about_text() {
    let question = picture_prompt("org.example.game");
    assert!(question.contains("org.example.game") && question.contains("SENDER | LINE") && question.contains("NONE"));
}

#[test]
fn kwins_rows_become_a_picture() {
    // two pixels a row and four spare bytes at its end: red, then blue; Qt's format 6 is blue, green, red, alpha
    let row = [0, 0, 255, 255, 255, 0, 0, 255, 9, 9, 9, 9];
    let bytes: Vec<u8> = row.iter().chain(&row).copied().collect();
    let frame = from_raw(&bytes, 2, 2, 12, 6).unwrap();
    assert_eq!(frame.rgb, [255, 0, 0, 0, 0, 255, 255, 0, 0, 0, 0, 255]);
    assert_eq!(from_raw(&bytes, 2, 2, 12, 18).unwrap().rgb[..3], [0, 0, 255], "format 18 is red, green, blue, alpha");
    assert!(from_raw(&bytes, 2, 2, 12, 24).is_none(), "a layout it does not know");
    assert!(from_raw(&bytes[..10], 2, 2, 12, 6).is_none(), "cut short");
    assert!(from_raw(&bytes, 2, 2, 4, 6).is_none(), "rows that overlap");
}

#[test]
fn a_calendar_is_not_asked_for_messages() {
    let (list, _store, mut state) = setup("calendar", &["mail", "plan"]);
    let windows = Windows::new(&[("mail", "Dana asked for the deck. More text."), ("plan", "Mon 28. Budget review.")]);
    let found = read_once(&list, &windows, &FirstSentence, &mut state, &|text| text.starts_with("Mon 28"));
    assert_eq!(found.iter().map(|f| f.0.as_str()).collect::<Vec<_>>(), ["mail"]);
    assert_eq!(state.texts.len(), 2, "its text is there for the Schedule");
    // nor is a picture of one: these two show their titles only, so both are looked at
    let (list, _store, mut state) = setup("calendar-picture", &["mail", "plan"]);
    read_once(&list, &Windows::new(&[("mail", "Mail"), ("plan", "Plan")]), &FirstSentence, &mut state, &|_| false);
    let eye = Eye(RefCell::new(Vec::new()));
    let found = look_once(&Drawn(RefCell::new(Some(3))), &eye, &mut state, &mut |app, png| Some(app == "plan" && !png.is_empty()));
    assert_eq!(found.iter().map(|f| f.0.as_str()).collect::<Vec<_>>(), ["mail"]);
    assert_eq!(eye.0.borrow().len(), 1);
}

#[test]
fn a_picture_the_model_did_not_answer_about_is_looked_at_again() {
    let (list, mut store, mut state) = setup("no-answer", &["game"]);
    poll_once(&list, &Windows::new(&[]), &FirstSentence, &mut store, &mut state, 1000);
    let eye = Eye(RefCell::new(Vec::new()));
    let same = Drawn(RefCell::new(Some(3)));
    assert!(look_once(&same, &eye, &mut state, &mut |_, _| None).is_empty());
    assert_eq!(look_once(&same, &eye, &mut state, &mut |_, _| Some(false)).len(), 1, "though nothing changed");
}

/// Makes something of anything, as a small model does.
struct Inventive;
impl Summarizer for Inventive {
    fn summarize(&self, _app_id: &str, text: &str) -> Option<(String, String)> {
        Some(("Chromium".into(), format!("{text}: There is a reminder for tomorrow at 3 PM.")))
    }
}

#[test]
fn a_title_is_not_summarized() {
    // seen on a live system: a browser gives its window's title and nothing else, and the model made a message of it
    let (list, _store, mut state) = setup("title", &["chromium-browser"]);
    let windows = Windows::new(&[("chromium-browser", "Chromium\nCalendar - Chromium")]);
    assert!(read_once(&list, &windows, &Inventive, &mut state, &|_| false).is_empty());
    let eye = Eye(RefCell::new(Vec::new()));
    assert_eq!(look_once(&Drawn(RefCell::new(Some(3))), &eye, &mut state, &mut |_, _| Some(false)).len(), 1, "its picture is read instead");
}

#[test]
fn a_picture_is_read_only_when_the_model_fits_beside_what_is_running() {
    let with = |kb: u64| format!("MemTotal:        3989504 kB\nMemFree:          105472 kB\nMemAvailable:    {kb} kB\nBuffers:  1 kB\n");
    assert!(!room_for_a_picture(&with(2_444_288), 0), "4 GB with a browser open: it swapped for ten minutes");
    assert!(room_for_a_picture(&with(4_400_000), 0), "6 GB");
    assert!(room_for_a_picture(&with(2_444_288), 1_900_000_000), "what the model holds already is its own");
    assert!(room_for_a_picture("", 0), "nothing known is no reason to stop");
}
