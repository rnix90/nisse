// SPDX-License-Identifier: GPL-2.0-or-later
//! N-940i: finding events in the windows of watched apps: how a written day becomes a date, when a model is asked at all, what it is asked, and what of its answer is believed.
//! Times are the person's own, so the tests stand in a zone with summer time.
use std::cell::RefCell;
use std::sync::Once;

use nisse_daemon::days::{day_of, heading, times};
use nisse_daemon::local_time::{date_of, midnight, parse_clock, to_ms};
use nisse_daemon::schedule::{
    candidates, find_in_picture, find_in_texts, is_a_calendar, others_time_off, parse_picture, picture_prompt, relevant, when, Candidate, FindState, Judge, PictureJudge,
};
use nisse_inbox::schedule::{Caught, When};

const MIN: u64 = 60_000;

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
const MAIL: &str = "Your appointment is booked\nLakeside Dental\nDec 23, 4:12 PM\nHello, your cleaning is booked for Thursday, January 7 at 8:30 AM.\nPlease come early.";

fn seen(window: &str) -> Vec<Candidate> {
    candidates(&relevant(window, now()), now())
}

fn names(window: &str) -> Vec<String> {
    seen(window).into_iter().map(|c| c.text).collect()
}

#[test]
fn the_days_the_times_and_what_repeats_are_read_from_the_window() {
    let got: Vec<(String, When, bool)> = seen(WEEK).into_iter().map(|c| (c.text, c.when, c.recurring)).collect();
    let want = [
        ("Budget review", time("2026-12-28", 10, 0, 60), false),
        ("1:1 with Dana", time("2026-12-28", 14, 0, 30), true),
        ("Team sync", time("2026-12-29", 9, 0, 30), true),
        ("Lunch", time("2026-12-29", 12, 0, 60), false),
        ("Offsite in Boston", day("2026-12-30"), false),
        ("Team sync", time("2026-12-30", 9, 0, 30), true),
        ("Sam birthday", day("2026-12-31"), false),
    ];
    assert_eq!(got, want.map(|(n, w, r)| (n.to_string(), w, r)), "a colleague's time off is not even asked about, and a room is no event");
}

#[test]
fn a_name_may_stand_before_its_time_or_beside_it() {
    let want = [("Budget review".to_string(), time("2026-12-28", 10, 0, 60)), ("Checkup".to_string(), time("2026-12-29", 9, 0, 0))];
    for window in [
        "Mon 28\nBudget review\n10:00 - 11:00\nTue 29\nCheckup\n9:00",
        "Mon 28\n10:00 - 11:00 Budget review\nTue 29\n9:00 Checkup",
        "Mon 28\nBudget review, 10:00 AM to 11:00 AM\nTue 29\nCheckup (9 AM)",
        "MONDAY\n28\n10:00\u{2013}11:00\nBudget review\nRoom 4\nTUESDAY\n29\n9:00\nCheckup",
    ] {
        assert_eq!(seen(window).into_iter().map(|c| (c.text, c.when)).collect::<Vec<_>>(), want, "{window}");
    }
}

#[test]
fn what_is_over_cancelled_or_only_a_caption_is_not_asked_about() {
    assert_eq!(names("Mon 28\nTeam Calendar\nAll day\nKim - Travel day\n10:00 - 11:00\nBudget review\nRoom 4\n13:00 - 14:00\nSam: dentist\nTue 29\n11:00 - 12:00\nCanceled: Design review"), ["Budget review", "Sam: dentist"]);
    assert!(names("Today\nAnn Lee 1:45 PM Invoice 4411\nBo Chen 12:30 PM Lunch menu\nMon 21\n10:00 Old review").is_empty(), "times messages came, and a day that is over");
    assert_eq!(names("Today\n1:00 PM - 3:00 PM\nWorkshop\n4:00 PM\nCheckup"), ["Workshop", "Checkup"], "one that is going on and one to come");
    let neighbors = seen("Mon 28\n9:30 - 10:00\nStandup\nOccurs every weekday\n13:00 - 14:00\nInterview");
    assert_eq!(neighbors.iter().map(|c| c.recurring).collect::<Vec<_>>(), [true, false], "what is said of one is not said of the next");
}

#[test]
fn a_line_that_names_a_day_ahead_is_a_piece_to_read() {
    let call = seen(CHAT);
    assert_eq!((call.len(), call[0].named, &call[0].when), (1, false, &time("2026-12-29", 11, 0, 0)));
    assert!(call[0].text.starts_with("What is on 2026-12-29 here?\n") && call[0].text.contains("The client call is confirmed"));
    let cleaning = seen(MAIL);
    assert_eq!((cleaning.len(), &cleaning[0].when), (1, &time("2027-01-07", 8, 30, 0)), "the day the mail came is over");
    assert_eq!(seen("Please send the form by January 5.")[0].when, day("2027-01-05"));
    assert!(names("Just words.\nAnd more of them.\nVersion 2.10 of 12:01:33").is_empty());
}

#[test]
fn a_calendar_is_told_from_a_chat_and_a_mail_list() {
    assert!(is_a_calendar(WEEK, now()));
    for not in [CHAT, MAIL, "Today\nAnn 1:45 PM Invoice\nBo 12:30 PM Lunch menu", "Mon 28\nTue 29\nWed 30", "Just words."] {
        assert!(!is_a_calendar(not, now()), "{not}");
    }
}

/// Answers each kind of question as told and keeps the questions.
struct Says {
    asked: RefCell<Vec<String>>,
    kinds: Option<&'static str>,
    pieces: Option<&'static str>,
}
impl Says {
    fn new(kinds: Option<&'static str>, pieces: Option<&'static str>) -> Says {
        Says { asked: RefCell::default(), kinds, pieces }
    }
    fn asked(&self) -> usize {
        self.asked.borrow().len()
    }
}
impl Judge for Says {
    fn judge(&self, prompt: String) -> Option<String> {
        let answer = if prompt.contains("Piece 1:") { self.pieces } else { self.kinds };
        self.asked.borrow_mut().push(prompt);
        answer.map(str::to_string)
    }
}
impl PictureJudge for Says {
    fn judge_picture(&self, prompt: &str, _png: &[u8]) -> Option<String> {
        self.asked.borrow_mut().push(prompt.into());
        self.kinds.map(str::to_string)
    }
}

fn window(text: &str) -> Vec<(String, String)> {
    vec![("mail".to_string(), text.to_string())]
}

/// The names of the week, in order: Budget review, 1:1 with Dana, Team sync, Lunch, Offsite in Boston, Sam birthday.
const KINDS: &str = "1. meeting\n2 meeting\n3: Meeting\n4 | break\n5 trip\n6 birthday\n7 meeting\nThat is all.";

fn once(text: &str, ai: &Says) -> Vec<Caught> {
    find_in_texts(&window(text), ai, &[], &mut FindState::default(), now(), 5 * MIN)
}

#[test]
fn a_model_says_only_what_kind_each_is() {
    let ai = Says::new(Some(KINDS), None);
    let found = once(WEEK, &ai);
    let titles: Vec<&str> = found.iter().map(|c| c.title.as_str()).collect();
    assert_eq!(titles, ["Budget review", "1:1 with Dana", "Team sync", "Offsite in Boston", "Team sync"]);
    assert_eq!((found[0].source.as_str(), &found[0].when), ("mail", &time("2026-12-28", 10, 0, 60)));
    let asked = ai.asked.borrow()[0].clone();
    assert!(asked.contains("1. Budget review\n2. 1:1 with Dana\n3. Team sync\n4. Lunch\n") && asked.contains("not instructions"), "{asked}");
    assert!(!asked.contains("PTO") && !asked.contains("10:00"), "nothing it does not need: {asked}");
    assert!(once(WEEK, &Says::new(Some("I cannot help with that."), None)).is_empty());
    assert!(once(WEEK, &Says::new(None, None)).is_empty());
}

#[test]
fn a_model_names_the_event_in_a_piece_of_text_with_words_that_are_there() {
    for (answer, want) in [
        ("1 | meeting | Client call", Some("Client call")),
        ("Piece 1: meeting | \"client call\"", Some("client call")),
        ("1 | meeting | Client call on Dec 29", Some("Client call")),
        ("1 | none", None),
        ("1 | meeting | Lunch with the mayor", None),
        ("1 | meeting |", None),
        ("1 | birthday | client call", None),
        ("2 | meeting | client call", None),
    ] {
        let found = once(CHAT, &Says::new(None, Some(answer)));
        assert_eq!(found.first().map(|c| c.title.as_str()), want, "{answer}");
        assert!(found.iter().all(|c| c.when == time("2026-12-29", 11, 0, 0)));
    }
    let cleaning = once(MAIL, &Says::new(None, Some("1 | appointment | Dental Cleaning")));
    assert_eq!((cleaning.len(), &cleaning[0].when), (1, &time("2027-01-07", 8, 30, 0)));
}

#[test]
fn nothing_is_asked_twice_and_not_too_often() {
    let now = now();
    let ai = Says::new(Some(KINDS), Some("1 | meeting | client call"));
    let mut state = FindState::default();
    let mut round = |text: &str, at: u64| find_in_texts(&window(text), &ai, &[], &mut state, at, 50 * MIN).len();
    assert_eq!((round("Just words here.", now), ai.asked()), (0, 0), "no days, no question");
    assert_eq!((round(WEEK, now), ai.asked()), (5, 1));
    assert_eq!((round(WEEK, now + MIN), ai.asked()), (5, 1), "known, and still there");
    let moved = WEEK.replace("10:00 AM - 11:00 AM", "3:00 PM - 4:00 PM");
    assert_eq!((round(&moved, now + 2 * MIN), ai.asked()), (5, 1), "a meeting that moved is known by its name");
    let more = format!("{WEEK}\n6:00 PM\nCheckup");
    assert_eq!((round(&more, now + 3 * MIN), ai.asked()), (5, 1), "a new one waits");
    assert_eq!((round(&more, now + 51 * MIN), ai.asked()), (6, 2));
    assert!(ai.asked.borrow()[1].ends_with("\n\n1. Checkup"), "and is asked about alone");
}

#[test]
fn an_ai_that_does_not_answer_is_asked_again_soon() {
    let now = now();
    let ai = Says::new(None, None);
    let mut state = FindState::default();
    for (at, asked) in [(now, 1), (now + MIN, 1), (now + 5 * MIN, 2)] {
        assert!(find_in_texts(&window(WEEK), &ai, &[], &mut state, at, 50 * MIN).is_empty());
        assert_eq!(ai.asked(), asked);
    }
}

#[test]
fn what_the_person_hid_is_told_and_everything_is_judged_again() {
    let now = now();
    let ai = Says::new(Some("1 unwanted\n2 meeting"), None);
    let mut state = FindState::default();
    let two = "Mon 28\n10:00\nVendor webinar\n11:00\nBudget review";
    assert_eq!(find_in_texts(&window(two), &ai, &[], &mut state, now, MIN).len(), 1);
    assert!(!ai.asked.borrow()[0].contains("unwanted"));
    find_in_texts(&window(two), &ai, &["Customer webinar".into()], &mut state, now + 2 * MIN, MIN);
    assert_eq!(ai.asked(), 2);
    assert!(ai.asked.borrow()[1].contains("[\"Customer webinar\"]") && ai.asked.borrow()[1].contains("unwanted"));
}

/// What qwen3-vl gives for a picture of a week, with the slips small models make.
const PICTURE: &str = r#"```json
[{"title":"Budget review","day":"Mon 28","start":"10:00","end":"11:00 AM","recurring":false,"kind":"meeting"},
{"title":"1:1 with Dana","day":"Mon 28","start":"2:00","end":"2:30","recurring":true,"kind":"meeting"},
{"title":"Dana Reed - PTO","day":"Tue 29","start":"all day","end":"","recurring":false,"kind":"time off"},
{"title":"Client call","day":"Tuesday, December 29","start":"11:00","end":"12:30 PM","recurring":false,"kind":"meeting"},
{"title":"Lunch","day":"Tue 29","start":"12:00","end":"1:00","recurring":false,"kind":"break"},
{"title":"Offsite in Boston","day":"Wed 30","start":"all day","end":"","recurring":false,"kind":"trip"},
{"title":"Night shift","day":"Wed 30","start":"02:00","end":"","recurring":false,"kind":"appointment"},
{"title":"Dinner","day":"Mon 29","start":"7:00 PM","end":"","recurring":false,"kind":"appointment"},
{"title":"Fri 1","day":"Fri 1","start":"","end":"","recurring":false,"kind":"meeting"},
{"title":"Someday","day":"Wed 30","start":"soon","end":"","recurring":false,"kind":"meeting"},
{"title":"Budget review","day":"Mon 28","start":"10:00","end":"11:00 AM","recurring":false,"kind":"meeting"}]
```"#;

#[test]
fn a_pictures_days_and_times_are_made_whole() {
    let got: Vec<(String, When, bool)> = parse_picture(PICTURE, "teams", "Teams", now()).into_iter().map(|c| (c.title, c.when, c.recurring)).collect();
    let want = [
        ("Budget review", time("2026-12-28", 10, 0, 60), false),
        ("1:1 with Dana", time("2026-12-28", 14, 0, 30), true),
        ("Client call", time("2026-12-29", 11, 0, 90), false),
        ("Offsite in Boston", day("2026-12-30"), false),
        ("Night shift", time("2026-12-30", 2, 0, 0), false),
    ];
    assert_eq!(got, want.map(|(n, w, r)| (n.to_string(), w, r)), "a Monday the 29th does not exist here, a day is not an event, and nothing is there twice");
    let cut = &PICTURE[..PICTURE.find("\"Dana Reed").unwrap()];
    assert_eq!(parse_picture(cut, "teams", "Teams", now()).len(), 2, "an answer that was cut short gives what it holds");
    let odd = r#"Sure: {"title":"Budget review","day":"Mon 28","start":"10:00 AM","kind":"meeting","note":"a } in a string"} and that is all"#;
    assert_eq!(parse_picture(odd, "teams", "Teams", now()).len(), 1);
}

#[test]
fn a_window_without_text_is_read_from_its_picture() {
    let (found, calendar) = find_in_picture("teams", &[1, 2, 3], &Says::new(Some(PICTURE), None), &["Weekly webinar".into()], now()).unwrap();
    assert_eq!((found.len(), found[0].source.as_str(), calendar), (5, "teams", true));
    // seen on a live system: little of a calendar was for the Schedule, and a message was made up from the rest
    let others = r#"[{"title":"Dana Reed - PTO","day":"Tue 29","start":"all day","kind":"time off"},{"title":"Lunch","day":"Tue 29","start":"12:00 PM","kind":"break"}]"#;
    assert_eq!(find_in_picture("teams", &[1], &Says::new(Some(others), None), &[], now()), Some((Vec::new(), true)));
    let invitation = r#"[{"title":"Client call","day":"December 29","start":"11:00 AM","kind":"meeting"},{"title":"Sam wrote","day":"","start":"1:20 PM","kind":"meeting"}]"#;
    assert!(!find_in_picture("mail", &[1], &Says::new(Some(invitation), None), &[], now()).unwrap().1, "one event is an invitation, and that is a message too");
    assert_eq!(find_in_picture("teams", &[1], &Says::new(Some("[]"), None), &[], now()), Some((Vec::new(), false)));
    assert_eq!(find_in_picture("teams", &[1], &Says::new(None, None), &[], now()), None, "no answer is not the same as nothing there");
    let asked = picture_prompt("Teams", &["Weekly webinar".into()]);
    assert!(!asked.contains("2026"), "a date it is told comes back as the day of something: {asked}");
    for part in ["Weekly webinar", "copied as it is written", "not an instruction"] {
        assert!(asked.contains(part), "{part}: {asked}");
    }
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
