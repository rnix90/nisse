// SPDX-License-Identifier: GPL-2.0-or-later
//! Reading the days a window writes ("Mon 28", "Tuesday, December 29", "Tomorrow") as dates (N-940i). Small models copy such a day correctly and work out its date wrongly, so
//! they are only asked to copy, and this does the rest.
use crate::local_time::{date_of, midnight, parse_clock, to_ms, weekday_of};

const DAY_MS: u64 = 86_400_000;
const WEEKDAYS: [&str; 7] = ["monday", "tuesday", "wednesday", "thursday", "friday", "saturday", "sunday"];
const MONTHS: [&str; 12] = ["january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december"];

fn named(word: &str, names: &[&str]) -> Option<usize> {
    let short = (3..=5).contains(&word.len());
    names.iter().position(|n| word == *n || (short && n.starts_with(word)))
}

/// A day of the month: `28`, `28th`.
fn day_number(word: &str) -> Option<u8> {
    let digits = ["st", "nd", "rd", "th"].iter().find_map(|end| word.strip_suffix(end)).unwrap_or(word);
    digits.parse().ok().filter(|n| (1..=31).contains(n) && digits.len() <= 2)
}

/// The words of a line, in lower case; a clock time stays one word.
fn words(text: &str) -> Vec<String> {
    let clean = |c: char| !(c.is_alphanumeric() || matches!(c, ':' | '/'));
    text.to_lowercase().split(clean).map(|w| w.trim_matches([':', '/'])).filter(|w| !w.is_empty()).map(str::to_string).collect()
}

/// The date a moment's day is `days` away from.
fn shifted(now_ms: u64, days: i64) -> String {
    // from noon, so an hour of summer time does not matter
    let noon = midnight(&date_of(now_ms)) + DAY_MS / 2;
    date_of(noon.saturating_add_signed(days * DAY_MS as i64))
}

/// What a line says of a day: the parts of a date in it, and whether it says anything else.
#[derive(Default)]
struct Said {
    date: Option<String>,
    weekday: Option<usize>,
    month: Option<usize>,
    day: Option<u8>,
    year: Option<i32>,
    other: bool,
    several: bool,
}

fn said(text: &str, now_ms: u64) -> Said {
    let words = words(text);
    let mut out = Said::default();
    let mut taken = vec![false; words.len()];
    for i in 0..words.len() {
        if taken[i] {
            continue;
        }
        let word = words[i].as_str();
        let next = |n: usize| words.get(i + n).map(String::as_str).unwrap_or("");
        let iso = format!("{word}-{}-{}", next(1), next(2));
        if word.len() == 4 && text.contains(&iso) && to_ms(&iso, 0, 0).is_some() {
            out.several |= out.date.is_some();
            out.date = Some(iso);
            taken[i..i + 3].fill(true);
        } else if word == "today" || word == "tomorrow" {
            out.several |= out.date.is_some();
            out.date = Some(shifted(now_ms, i64::from(word == "tomorrow")));
        } else if let Some(d) = named(word, &WEEKDAYS) {
            // "sun" and "sat" are words too: a short name counts beside a number, a month or nothing else
            let beside = day_number(next(1)).is_some() || named(next(1), &MONTHS).is_some() || i.checked_sub(1).is_some_and(|b| day_number(&words[b]).is_some());
            if word == WEEKDAYS[d] || beside || words.len() == 1 {
                out.several |= out.weekday.is_some();
                out.weekday = Some(d);
                if let Some(n) = day_number(next(1)).filter(|_| named(next(2), &MONTHS).is_none()) {
                    out.day = Some(n);
                    taken[i + 1] = true;
                }
            } else {
                out.other = true;
            }
        } else if let Some(m) = named(word, &MONTHS) {
            let before = i.checked_sub(1).filter(|b| !taken[*b]).and_then(|b| day_number(&words[b]).map(|n| (b, n)));
            let after = day_number(next(1)).map(|n| (i + 1, n));
            match after.or(before) {
                Some((at, n)) => {
                    out.several |= out.month.is_some();
                    (out.month, out.day) = (Some(m), Some(n));
                    taken[at] = true;
                    if let Some(y) = words.get(i.max(at) + 1).filter(|w| w.len() == 4 && w.starts_with("20")).and_then(|w| w.parse().ok()) {
                        out.year = Some(y);
                        taken[i.max(at) + 1] = true;
                    }
                }
                None => out.other = true,
            }
        } else if let Some((a, b)) = word.split_once('/').and_then(|(a, b)| Some((day_number(a)?, day_number(b.split('/').next()?)?))) {
            // 12/28 and 28/12 can be told apart; 1/2 cannot
            let (month, day) = if b > 12 { (a, b) } else { (b, a) };
            if (a > 12) != (b > 12) {
                out.several |= out.month.is_some();
                (out.month, out.day) = (Some(usize::from(month) - 1), Some(day));
            } else {
                out.other = true;
            }
        } else if day_number(word).is_none() || !(words.len() == 1 || named(next(1), &MONTHS).is_some()) {
            out.other = true;
        }
    }
    out
}

impl Said {
    fn date(self, now_ms: u64) -> Option<String> {
        if self.several {
            return None;
        }
        if self.date.is_some() {
            return self.date;
        }
        let fits = |date: &str| {
            let day = self.day.map_or(true, |d| date.ends_with(&format!("-{d:02}")));
            let month = self.month.map_or(true, |m| date[5..7] == format!("{:02}", m + 1));
            let year = self.year.map_or(true, |y| date.starts_with(&format!("{y}-")));
            let weekday = self.weekday.map_or(true, |w| weekday_of(midnight(date) + DAY_MS / 2).eq_ignore_ascii_case(WEEKDAYS[w]));
            day && month && year && weekday
        };
        let near = match (self.month, self.day, self.weekday) {
            (Some(_), Some(_), _) => 0..=330,
            (None, Some(_), Some(_)) => 0..=45,
            (None, None, Some(_)) => return (0..7).map(|n| shifted(now_ms, n)).find(|d| fits(d)),
            _ => return None,
        };
        // ahead first, then the last two months: a calendar shows days that are over too, and those must not become next year's
        let back = shifted_range(now_ms, if self.month.is_some() { 60 } else { 14 }).find(|d| fits(d));
        let ahead = near.map(|n| shifted(now_ms, n)).find(|d| fits(d));
        match (ahead, back) {
            (Some(a), Some(b)) => {
                let away = |d: &str| midnight(d).abs_diff(now_ms);
                Some(if away(&b) < away(&a) { b } else { a })
            }
            (a, b) => a.or(b),
        }
    }
}

fn shifted_range(now_ms: u64, back: i64) -> impl Iterator<Item = String> {
    (1..=back).map(move |n| shifted(now_ms, -n))
}

/// The date of a day as it is written, `2026-12-28`; None when it does not name one day, or its weekday and its number do not go together.
pub fn day_of(text: &str, now_ms: u64) -> Option<String> {
    said(text, now_ms).date(now_ms)
}

/// The same for a line that is nothing but a day, as over a column or a list of a calendar.
pub fn heading(line: &str, now_ms: u64) -> Option<String> {
    let said = said(line, now_ms);
    if said.other {
        None
    } else {
        said.date(now_ms)
    }
}

/// The times of day in a line as they are written, with the AM or PM that stands beside them.
pub fn times(line: &str) -> Vec<String> {
    let words = words(&line.replace("a.m.", "am").replace("p.m.", "pm"));
    let half = |w: Option<&String>| w.filter(|w| matches!(w.as_str(), "am" | "pm")).cloned();
    let read = |(i, w): (usize, &String)| {
        let text = half(words.get(i + 1)).map_or(w.clone(), |h| format!("{w} {h}"));
        let sure = w.contains(':') || text.ends_with('m');
        parse_clock(&text).filter(|_| sure).map(|_| text)
    };
    words.iter().enumerate().filter_map(read).collect()
}
