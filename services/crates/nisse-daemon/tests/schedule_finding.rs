// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940i: finding events in the windows of watched apps: how a written day becomes a date, when a model is asked at all, what it is asked, and what of its answer is believed.
//! Times are the person's own, so the tests stand in a zone with summer time.
use std::cell::RefCell;
use std::sync::Once;

use nisse_daemon::days::{day_of, heading, times};
use nisse_daemon::local_time::{date_of, midnight, parse_clock, to_ms};
use nisse_daemon::schedule::{find_in_pictures, find_in_texts, is_a_calendar, others_time_off, parse, prompt, relevant, when, FindState, Judge, PictureJudge};
use nisse_inbox::schedule::{Caught, When};

const MIN: u64 = 60_000;
const HOUR: u64 = 60 * MIN;
const DAY: u64 = 24 * HOUR;

fn zone() {
    static ONCE: Once = Once::new();
    ONCE.call_once(|| std::env::set_var("TZ", "America/New_York"));
}

/// Friday, 2026-12-25, 14:05 in New York
fn now() -> u64 {
    zone();
    to_ms("2026-12-25", 14, 5).unwrap()
}

fn time(date: &str, h: u8, m: u8, minutes: u64) -> When {
    let start_ms = to_ms(date, h, m).unwrap();
    When::Time { start_ms, end_ms: if minutes == 0 { 0 } else { start_ms + minutes * MIN } }
}

fn day(date: &str) -> When {
    When::Days { first: date.into(), last: date.into() }
}

#[test]
fn local_dates_and_times_become_moments_and_back() {
    zone();
    assert_eq!(to_ms("2026-12-28", 10, 0), Some(1_798_470_000_000), "10 AM in New York is 15:00 UTC");
    assert_eq!(to_ms("2026-07-01", 10, 0), Some(1_782_914_400_000), "in summer it is 14:00 UTC");
    assert_eq!(date_of(1_798_470_000_000), "2026-12-28");
    assert_eq!(date_of(midnight("2026-12-28") - 1), "2026-12-27");
    for bad in ["2026-02-30", "2026-13-01", "26-1-1", "", "tomorrow", "2026-12-28x"] {
        assert_eq!(to_ms(bad, 10, 0), None, "{bad}");
    }
}

#[test]
fn a_time_is_read_as_people_write_it() {
    for (text, want) in [("15:00", (15, 0)), ("9:05", (9, 5)), ("3 PM", (15, 0)), ("3:30pm", (15, 30)), ("12 am", (0, 0)), ("12:15 PM", (12, 15)), (" 08:00 ", (8, 0)), ("7", (7, 0)), ("3 p.m.", (15, 0))] {
        assert_eq!(parse_clock(text), Some(want), "{text}");
    }
    for bad in ["", "25:00", "13 pm", "0 pm", "3:7", "3:75", "noon-ish", "-1", "1:2:3"] {
        assert_eq!(parse_clock(bad), None, "{bad}");
    }
}

#[test]
fn what_the_person_types_becomes_a_time_or_days() {
    zone();
    assert_eq!(when("2026-12-28", "", "10 am", "11:30"), Some(time("2026-12-28", 10, 0, 90)));
    assert_eq!(when("2026-12-28", "", "10:00", ""), Some(time("2026-12-28", 10, 0, 0)));
    assert_eq!(when("2026-12-28", "", "10:00", "10:00"), Some(time("2026-12-28", 10, 0, 0)), "no length is no end");
    assert_eq!(when("2026-12-28", "", "22:00", "1:00"), Some(time("2026-12-28", 22, 0, 180)), "past midnight");
    assert_eq!(when("2026-12-28", "", "", ""), Some(day("2026-12-28")));
    assert_eq!(when("2026-12-28", "2026-12-30", "", ""), Some(When::Days { first: "2026-12-28".into(), last: "2026-12-30".into() }));
    for (d, s, e) in [("2026-12-28", "soon", ""), ("2026-12-28", "10:00", "later"), ("someday", "", "")] {
        assert_eq!(when(d, "", s, e), None);
    }
}

#[test]
fn a_day_as_it_is_written_becomes_a_date() {
    let now = now();
    for (text, want) in [
        ("Mon 28", "2026-12-28"),
        ("Monday 28", "2026-12-28"),
        ("Tuesday, December 29", "2026-12-29"),
        ("Tue 29 Dec", "2026-12-29"),
        ("December 29th", "2026-12-29"),
        ("Jan 5", "2027-01-05"),
        ("January 5, 2027", "2027-01-05"),
        ("Fri 1", "2027-01-01"),
        ("Dec 24", "2026-12-24"),
        ("Nov 30", "2026-11-30"),
        ("Today", "2026-12-25"),
        ("tomorrow", "2026-12-26"),
        ("Friday", "2026-12-25"),
        ("Thursday", "2026-12-31"),
        ("2026-12-28", "2026-12-28"),
        ("[2026-12-28]", "2026-12-28"),
        ("Dec 28 [2026-12-28]", "2026-12-28"),
        ("12/28", "2026-12-28"),
        ("28/12", "2026-12-28"),
        ("The call is confirmed for Tuesday, December 29 at 11:00 AM. See you there.", "2026-12-29"),
    ] {
        assert_eq!(day_of(text, now).as_deref(), Some(want), "{text}");
    }
    for none in ["Mon 27", "Tuesday, December 28", "28", "1/2", "Budget review", "I may go", "the sun is out", "Dec 27, 2026 - Jan 2, 2027", "December 2026", "February 30", "", "10:00"] {
        assert_eq!(day_of(none, now), None, "{none}");
    }
}

#[test]
fn only_a_line_that_is_a_day_and_nothing_else_is_a_heading() {
    let now = now();
    for yes in ["Mon 28", "Tuesday, December 29", "Today", "Thursday", "Thursday, December 31, 2026"] {
        assert!(heading(yes, now).is_some(), "{yes}");
    }
    for no in ["Mon 28 offsite", "Your order of Dec 24", "10:00", "28", "Call on Tuesday, December 29", "Dec 27 - Jan 2"] {
        assert!(heading(no, now).is_none(), "{no}");
    }
}

#[test]
fn the_times_in_a_line_are_found() {
    assert_eq!(times("10:00 AM - 11:30 AM"), ["10:00 am", "11:30 am"]);
    assert_eq!(times("from 14:00 to 3 PM, or 4pm, 5 p.m."), ["14:00", "3 pm", "4pm", "5 pm"]);
    for none in ["Invoice 4411", "version 2.10", "I am 30", "100:200", "28 people"] {
        assert!(times(none).is_empty(), "{none}");
    }
}

const WEEK: &str = "December 27, 2026 - January 2, 2027\nSun 27\nMon 28\n10:00 AM - 11:00 AM\nBudget review\nConference Room 4\n2:00 PM - 2:30 PM\n1:1 with Dana\nRepeats weekly\nTue 29\nAll day\n\
Dana Reed - PTO\n9:00 AM - 9:30 AM\nTeam sync\n12:00 PM - 1:00 PM\nLunch\nWed 30\nAll day\nOffsite in Boston\n9:00 AM - 9:30 AM\nTeam sync\nThu 31\nAll day\nSam birthday";
const CHAT: &str = "Project chat\nDana Reed 2:14 PM\nDid you see the numbers?\nSam Ortiz 3:01 PM\nThe client call is confirmed for Tuesday, December 29 at 11:00 AM. See you there.\nYou 3:02 PM\nGreat.";

/// What the packed-in model really answered to the week (qwen3-vl:2b-instruct, 2026-12-25), with its mistakes: everything repeats, and a birthday has the time of the event after it.
const ANSWER: &str = r#"[{"title":"Budget review","day":"2026-12-28","start":"10:00 AM","end":"11:00 AM","recurring":true,"kind":"meeting"},
{"title":"1:1 with Dana","day":"2026-12-28","start":"2:00 PM","end":"2:30 PM","recurring":true,"kind":"meeting"},
{"title":"Dana Reed - PTO","day":"2026-12-29","start":"all day","end":"","recurring":false,"kind":"trip"},
{"title":"Team sync","day":"2026-12-29","start":"9:00 AM","end":"9:30 AM","recurring":true,"kind":"meeting"},
{"title":"Lunch","day":"2026-12-29","start":"12:00 PM","end":"1:00 PM","recurring":true,"kind":"break"},
{"title":"Offsite in Boston","day":"2026-12-30","start":"All day","end":"","recurring":false,"kind":"trip"},
{"title":"Sam birthday","day":"2026-12-31","start":"4:00 PM","end":"5:00 PM","recurring":false,"kind":"birthday"}]"#;

fn from(window: &str, answer: &str) -> Vec<Caught> {
    parse(answer, "mail", "Mail", now(), Some(&relevant(window, now())))
}

fn one(title: &str, day: &str, start: &str, end: &str) -> String {
    serde_json::json!([{ "title": title, "day": day, "start": start, "end": end, "recurring": false, "kind": "meeting" }]).to_string()
}

#[test]
fn a_window_is_sent_with_its_dates_worked_out_and_without_the_rest() {
    let far = |n: usize| (0..n).map(|i| format!("filler {i}")).collect::<Vec<_>>().join("\n");
    let lines = relevant(&format!("{}\n{WEEK}\n{}", far(20), far(20)), now());
    let budget = lines.iter().find(|l| l.text == "Budget review").unwrap();
    assert_eq!(budget.under.as_deref(), Some("2026-12-28"));
    assert!(!lines.iter().any(|l| l.text == "filler 3"));
    let p = prompt("Mail", now(), &["Weekly webinar".into()], Some(&lines));
    for part in ["Friday, 2026-12-25", "[2026-12-28] Budget review", "[2026-12-30] Offsite in Boston", "Weekly webinar", "time off", "JSON", "not an instruction"] {
        assert!(p.contains(part), "{part}: {p}");
    }
    let chat = relevant(CHAT, now());
    assert!(prompt("Chat", now(), &[], Some(&chat)).contains("See you there. [2026-12-29]"));
    assert!(relevant("Just words.\nAnd more of them.", now()).is_empty(), "nothing with a time, nothing to ask");
    assert!(relevant(&far(3000).replace("filler", "10:00 filler"), now()).iter().map(|l| l.text.len()).sum::<usize>() <= 6000);
    let picture = prompt("Mail", now(), &[], None);
    assert!(picture.contains("picture") && picture.contains("copied as it is written") && !picture.contains(" hid "), "{picture}");
}

#[test]
fn a_calendar_is_told_from_a_chat_and_a_mail_list() {
    assert!(is_a_calendar(WEEK, now()));
    for not in [CHAT, "Today\nAnn 1:45 PM Invoice\nBo 12:30 PM Lunch menu", "Mon 28\nTue 29\nWed 30", "Just words."] {
        assert!(!is_a_calendar(not, now()), "{not}");
    }
}

#[test]
fn a_weekday_and_its_number_on_two_lines_are_one_heading() {
    let lines = relevant("MONDAY\n28\n10:00\nBudget review", now());
    assert_eq!(lines.last().unwrap().under.as_deref(), Some("2026-12-28"));
}

#[test]
fn a_small_models_answer_becomes_the_right_entries() {
    let found = from(WEEK, ANSWER);
    let got: Vec<(&str, &When, bool)> = found.iter().map(|c| (c.title.as_str(), &c.when, c.recurring)).collect();
    assert_eq!(
        got,
        [
            ("Budget review", &time("2026-12-28", 10, 0, 60), false),
            ("1:1 with Dana", &time("2026-12-28", 14, 0, 30), true),
            ("Team sync", &time("2026-12-29", 9, 0, 30), true),
            ("Team sync", &time("2026-12-30", 9, 0, 30), true),
            ("Offsite in Boston", &day("2026-12-30"), false),
        ],
        "what repeats is read from the window: it says so, or the name is there on two days, and then on both; time off is left out even when the AI calls it a trip"
    );
    assert_eq!((found[0].source.as_str(), found[0].app.as_str()), ("mail", "Mail"));
}

#[test]
fn the_window_decides_the_day_and_the_time_not_the_model() {
    assert_eq!(from(WEEK, &one("Budget review", "2026-12-27", "4:00 PM", ""))[0].when, time("2026-12-28", 10, 0, 60));
    assert_eq!(from(WEEK, &one("Team sync", "2026-12-28", "", "")).len(), 2, "named once, it is there on two days");
    // the name before the time
    let names_first = "Mon 28\nBudget review\n10:00 - 11:00\nTeam sync\n14:00 - 14:30\nTue 29\nCheckup\n9:00";
    let all = serde_json::json!([{"title":"Budget review","start":"14:00","kind":"meeting"},{"title":"Team sync","start":"10:00","kind":"meeting"},{"title":"Checkup","start":"","kind":"appointment"}]).to_string();
    let found = from(names_first, &all);
    assert_eq!(found.iter().map(|c| &c.when).collect::<Vec<_>>(), [&time("2026-12-28", 10, 0, 60), &time("2026-12-28", 14, 0, 30), &time("2026-12-29", 9, 0, 0)]);
    // on one line
    assert_eq!(from("Mon 28\n10:00 - 11:00 Budget review\nTue 29\n9:00 Checkup", &one("Budget review", "", "", ""))[0], from(WEEK, &one("Budget review", "", "", ""))[0]);
}

#[test]
fn a_line_that_names_its_day_gives_it_and_its_time() {
    let call = from(CHAT, &one("client call", "2026-12-29", "11:00", ""));
    assert_eq!((call.len(), &call[0].when), (1, &time("2026-12-29", 11, 0, 0)));
    assert!(from(CHAT, &one("client call", "2026-12-28", "11:00", "")).is_empty(), "no line near it says that day");
    assert!(from(CHAT, &one("client call", "2026-12-29", "2:14 PM", "")).is_empty(), "that is when a message was sent");
    assert!(from(CHAT, &one("Project chat", "2026-12-25", "2:14 PM", "")).is_empty());
    let mail = "Your appointment is booked\nLakeside Dental\nDec 23, 4:12 PM\nHello, your cleaning is booked for Thursday, January 7 at 8:30 AM.\nPlease come early.";
    for title in ["Your appointment is booked", "Dental Cleaning"] {
        assert_eq!(from(mail, &one(title, "(2027-01-07)", "8:30 AM", ""))[0].when, time("2027-01-07", 8, 30, 0), "{title}");
    }
    assert!(from(mail, &one("Eye exam", "2027-01-07", "8:30 AM", "")).is_empty());
}

#[test]
fn rooms_captions_and_what_is_cancelled_are_not_events() {
    let window = "Mon 28\nTeam Calendar\nAll day\nKim - Travel day\n10:00 - 11:00\nBudget review\nRoom 4\n13:00 - 14:00\nSam: dentist\nTue 29\n11:00 - 12:00\nCanceled: Design review";
    let names = ["Team Calendar", "Travel day", "Room 4", "Budget review", "dentist", "Design review"];
    let all = serde_json::Value::from_iter(names.map(|t| serde_json::json!({"title": t, "day": "2026-12-28", "start": "10:00", "kind": "meeting"}))).to_string();
    let titles: Vec<String> = from(window, &all).into_iter().map(|c| c.title).collect();
    assert_eq!(titles, ["Budget review", "Sam: dentist"], "whose dentist it is stays readable");
    let neighbors = from("Mon 28\n9:30 - 10:00\nStandup\nOccurs every weekday\n13:00 - 14:00\nInterview", r#"[{"title":"Standup","kind":"meeting"},{"title":"Interview","kind":"meeting"}]"#);
    assert_eq!(neighbors.iter().map(|c| c.recurring).collect::<Vec<_>>(), [true, false], "what is said of one is not said of the next");
}

#[test]
fn what_the_window_does_not_say_is_not_believed() {
    for title in ["Lunch with the mayor", "view", "Mon 28", ""] {
        assert!(from(WEEK, &one(title, "2026-12-28", "10:00 AM", "")).is_empty(), "{title}");
    }
    for bad in ["", "There are no events.", "[]", r#"[{"title":"Budget review"}]"#, r#"[{"title":"Budget review","day":"2026-12-28","start":"10:00 AM"}]"#] {
        assert!(from(WEEK, bad).is_empty(), "{bad}");
    }
    let hidden = r#"[{"title":"Budget review","day":"2026-12-28","start":"10:00 AM","kind":"unwanted"}]"#;
    assert!(from(WEEK, hidden).is_empty(), "the AI says it is like one the person hid");
}

#[test]
fn an_answer_that_was_cut_short_gives_what_it_holds() {
    assert_eq!(from(WEEK, &ANSWER[..ANSWER.find("\"Dana Reed").unwrap()]).len(), 2);
    let odd = r#"Sure: {"title":"Budget review","day":"2026-12-28","start":"10:00 AM","kind":"meeting","note":"a } in a string"} and that is all"#;
    assert_eq!(from(WEEK, odd).len(), 1);
}

/// What the same model answered to a picture of a week: the days as written, "2:00 - 2:30 PM" without its PM, and two day names as events.
const SEEN: &str = r#"[{"title":"Budget review","day":"Mon 28","start":"10:00","end":"11:00 AM","recurring":false,"kind":"meeting"},
{"title":"1:1 with Dana","day":"Mon 28","start":"2:00","end":"2:30","recurring":true,"kind":"meeting"},
{"title":"Dana Reed - PTO","day":"Tue 29","start":"all day","end":"","recurring":false,"kind":"time off"},
{"title":"Client call","day":"Tuesday, December 29","start":"11:00","end":"12:30 PM","recurring":false,"kind":"meeting"},
{"title":"Shift","day":"Wed 30","start":"02:00","end":"","recurring":false,"kind":"appointment"},
{"title":"Dinner","day":"Mon 29","start":"7:00 PM","end":"","recurring":false,"kind":"appointment"},
{"title":"Fri 1","day":"Fri 1","start":"","end":"","recurring":false,"kind":"meeting"}]"#;

#[test]
fn a_pictures_days_and_times_are_made_whole() {
    let found = parse(SEEN, "teams", "Teams", now(), None);
    let got: Vec<(&str, &When)> = found.iter().map(|c| (c.title.as_str(), &c.when)).collect();
    assert_eq!(
        got,
        [
            ("Budget review", &time("2026-12-28", 10, 0, 60)),
            ("1:1 with Dana", &time("2026-12-28", 14, 0, 30)),
            ("Client call", &time("2026-12-29", 11, 0, 90)),
            ("Shift", &time("2026-12-30", 2, 0, 0)),
        ],
        "a Monday the 29th does not exist here, and a day is not an event"
    );
    assert!(found[1].recurring);
}

#[test]
fn somebody_elses_time_off_is_known_by_its_words() {
    for others in ["Dana - PTO", "Sam OOO", "Kim out of office", "Lee: Annual Leave", "Ana on leave until Friday", "PTO: Dana", "Bo sick leave", "Out of Office - Dana", "Kim WFH", "Lee working from home", "Kim - Travel day"] {
        assert!(others_time_off(others), "{others}");
    }
    for own in ["PTO", "My PTO", "Out of office", "Annual leave", "Vacation in Rome", "Budget review", "Photo shoot", "PTO day", "Leave for the airport"] {
        assert!(!others_time_off(own), "{own}");
    }
}

/// Answers with a fixed text and keeps the questions.
struct Says(RefCell<Vec<String>>, Option<String>);
impl Says {
    fn new(answer: Option<&str>) -> Says {
        Says(RefCell::default(), answer.map(str::to_string))
    }
    fn asked(&self) -> usize {
        self.0.borrow().len()
    }
}
impl Judge for Says {
    fn judge(&self, prompt: String) -> Option<String> {
        self.0.borrow_mut().push(prompt);
        self.1.clone()
    }
}
impl PictureJudge for Says {
    fn judge_picture(&self, prompt: &str, _png: &[u8]) -> Option<String> {
        self.0.borrow_mut().push(prompt.into());
        self.1.clone()
    }
}

fn window(text: &str) -> Vec<(String, String)> {
    vec![("mail".to_string(), text.to_string())]
}

#[test]
fn a_model_is_asked_only_about_windows_with_times_that_changed_and_not_too_often() {
    let now = now();
    let ai = Says::new(Some(ANSWER));
    let mut state = FindState::default();
    let mut round = |text: &str, at: u64| find_in_texts(&window(text), &ai, &[], &mut state, at, 5 * MIN).len();
    assert_eq!(round("Just words here.", now), 0);
    assert_eq!(ai.asked(), 0, "no times, no question");
    assert_eq!(round(WEEK, now), 5);
    assert_eq!(round(WEEK, now + HOUR), 0);
    assert_eq!(ai.asked(), 1, "the same view is not read twice");
    round(&format!("{WEEK}\n15:00 Checkup"), now + HOUR + MIN);
    assert_eq!(ai.asked(), 2);
    round(&format!("{WEEK}\n16:00 Checkup"), now + HOUR + 2 * MIN);
    assert_eq!(ai.asked(), 2, "a minute later is too soon");
    round(&format!("{WEEK}\n16:00 Checkup"), now + HOUR + 7 * MIN);
    assert_eq!(ai.asked(), 3, "but it is not forgotten");
    round(&format!("{WEEK}\n16:00 Checkup"), now + DAY);
    assert_eq!(ai.asked(), 4, "the next day tomorrow is another day");
}

#[test]
fn an_ai_that_does_not_answer_is_asked_again_later() {
    let now = now();
    let ai = Says::new(None);
    let mut state = FindState::default();
    for (at, asked) in [(now, 1), (now + MIN, 1), (now + 6 * MIN, 2)] {
        assert!(find_in_texts(&window(WEEK), &ai, &[], &mut state, at, 5 * MIN).is_empty());
        assert_eq!(ai.asked(), asked);
    }
}

#[test]
fn a_window_without_text_is_read_from_its_picture() {
    let eye = Says::new(Some(SEEN));
    let found = find_in_pictures(&[("teams".to_string(), vec![1, 2, 3])], &eye, &["Weekly webinar".into()], now());
    assert_eq!((found.len(), found[0].source.as_str()), (4, "teams"));
    assert!(eye.0.borrow()[0].contains("Weekly webinar"));
}
