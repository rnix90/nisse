// SPDX-License-Identifier: GPL-2.0-or-later
//! The entries of the Schedule box (N-940i): events found in the windows of watched apps, and ones the person added, here or on a paired device. No calendar account is read.
//! They have a file and a sync of their own (`EntriesSince`, `ApplyEntries`; docs/sync.md), so a launcher or a computer from before them is not sent something it does not know.
use crate::item::item_id;
use crate::notify::{clean, cut};
use crate::store::{new_book_name, KEPT_MS};
use crate::sync::{Applied, MAX_PAGE};
use serde::{Deserialize, Serialize};
use std::fs;
use std::io::{self, Write};
use std::path::{Path, PathBuf};
use time::{Date, Month};

/// The version of an entry's format, on the wire and in the file.
pub const VERSION: u32 = 1;

const HOUR_MS: u64 = 3_600_000;
const DAY_MS: u64 = 24 * HOUR_MS;
const MAX_NAME: usize = 80;
/// How much of what the person hid is remembered: enough to teach by, and the series that must stay away.
const MAX_HIDES: usize = 200;
/// A time after this (the year 2200) is a mistake.
const LAST_MS: u64 = 7_258_118_400_000;

/// Where an entry came from: seen in a watched app, or written by the person.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum Origin {
    Caught,
    Person,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq, PartialOrd, Ord, Serialize, Deserialize)]
#[serde(rename_all = "snake_case")]
pub enum EntryState {
    Shown,
    Hidden,
}

/// One entry. With a time it has `start_ms`, and `end_ms` unless the end was not seen (0); an all-day one has dates instead, so the day does not move with the time zone.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct Entry {
    pub id: String,
    pub title: String,
    #[serde(default)]
    pub all_day: bool,
    #[serde(default)]
    pub start_ms: u64,
    #[serde(default)]
    pub end_ms: u64,
    /// The first and the last day of an all-day entry, `2026-12-28`; empty for one with a time.
    #[serde(default)]
    pub first_day: String,
    #[serde(default)]
    pub last_day: String,
    pub origin: Origin,
    /// The app it was seen in, and that app's name for people; both empty for one the person added.
    #[serde(default)]
    pub source: String,
    #[serde(default)]
    pub app: String,
    /// It looks like one that repeats.
    #[serde(default)]
    pub recurring: bool,
    pub state: EntryState,
    /// When the person last hid it or brought it back; 0 when they have not.
    #[serde(default)]
    pub decided_ms: u64,
    /// When what it says (the title, the times) last changed.
    #[serde(default)]
    pub changed_ms: u64,
}

/// When something is.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum When {
    Time { start_ms: u64, end_ms: u64 },
    Days { first: String, last: String },
}

/// An event as it was found in a watched window.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Caught {
    pub source: String,
    pub app: String,
    pub title: String,
    pub when: When,
    pub recurring: bool,
}

/// An entry as it stands and the revision of its last change, as a device gets it.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct EntryChange {
    pub v: u32,
    #[serde(flatten)]
    pub entry: Entry,
    pub rev: u64,
}

/// The answer to `EntriesSince`; read like the page of `ItemsSince`, with a book and revisions of its own.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
pub struct EntryPage {
    pub book: String,
    pub entries: Vec<EntryChange>,
    pub next: u64,
    pub has_more: bool,
}

/// What the person hid. Kept after the entry itself is gone: a series must stay away, and the AI that judges is shown these.
#[derive(Debug, Clone, PartialEq, Eq, Serialize, Deserialize)]
struct Hide {
    source: String,
    title: String,
    recurring: bool,
}

#[derive(Serialize, Deserialize)]
struct Kept {
    v: u32,
    book: String,
    last_rev: u64,
    entries: Vec<serde_json::Value>,
    #[serde(default)]
    hides: Vec<Hide>,
}

#[derive(Clone, Default)]
struct Rows {
    last_rev: u64,
    entries: Vec<(u64, Entry)>,
    hides: Vec<Hide>,
}

/// The entries, in one small file that is written anew at every change.
pub struct Schedule {
    file: PathBuf,
    book: String,
    rows: Rows,
}

/// The day number of a date like `2026-12-28`, counted from 1970-01-01; None when there is no such day.
fn day_number(date: &str) -> Option<u64> {
    let mut parts = date.split('-');
    let (y, m, d) = (parts.next()?, parts.next()?, parts.next()?);
    if parts.next().is_some() || (y.len(), m.len(), d.len()) != (4, 2, 2) {
        return None;
    }
    let date = Date::from_calendar_date(y.parse().ok()?, Month::try_from(m.parse::<u8>().ok()?).ok()?, d.parse().ok()?).ok()?;
    u64::try_from(date.to_julian_day() - 2_440_588).ok() // the Julian day of 1970-01-01
}

/// A title without case, punctuation and extra spaces: how one is known again.
pub fn plain(title: &str) -> String {
    let words = title.to_lowercase().split(|c: char| !c.is_alphanumeric()).filter(|w| !w.is_empty()).collect::<Vec<_>>().join(" ");
    if words.is_empty() {
        title.trim().to_string()
    } else {
        words
    }
}

fn same_title(a: &str, b: &str) -> bool {
    plain(a) == plain(b)
}

fn name(text: &str) -> String {
    clean(text).chars().take(MAX_NAME).collect()
}

impl Entry {
    /// When it is over: its end, or its start when no end is known; for days, midnight UTC after the last one.
    fn over_ms(&self) -> u64 {
        match self.all_day {
            true => (day_number(&self.last_day).unwrap_or(0) + 1) * DAY_MS,
            false => self.end_ms.max(self.start_ms),
        }
    }

    /// Seven days after it ended, or after it was hidden if that is later. A paired device has the same rule.
    fn is_old(&self, now_ms: u64) -> bool {
        let hidden = if self.state == EntryState::Hidden { self.decided_ms } else { 0 };
        self.over_ms().max(hidden).saturating_add(KEPT_MS) <= now_ms
    }

    fn same_start(&self, other: &Entry) -> bool {
        (self.all_day, self.start_ms, &self.first_day) == (other.all_day, other.start_ms, &other.first_day)
    }

    /// What it says, in the order that settles two versions of the same moment.
    fn content(&self) -> (&str, bool, u64, u64, &str, &str, bool) {
        (&self.title, self.all_day, self.start_ms, self.end_ms, &self.first_day, &self.last_day, self.recurring)
    }

    /// Held to what this computer would have written itself; None for what is not an entry.
    fn checked(self, now_ms: u64) -> Option<Entry> {
        let id_ok = self.id.len() == 32 && self.id.bytes().all(|b| matches!(b, b'0'..=b'9' | b'a'..=b'f'));
        let title = cut(&clean(&self.title));
        if !id_ok || title.is_empty() {
            return None;
        }
        // a device whose clock is ahead must not win every disagreement from now on
        let mut e = Entry { title, decided_ms: self.decided_ms.min(now_ms), changed_ms: self.changed_ms.min(now_ms), ..self };
        if e.all_day {
            if day_number(&e.first_day)? > day_number(&e.last_day)? {
                return None;
            }
            (e.start_ms, e.end_ms) = (0, 0);
        } else {
            if e.start_ms == 0 || e.start_ms.max(e.end_ms) > LAST_MS {
                return None;
            }
            if e.end_ms <= e.start_ms {
                e.end_ms = 0;
            }
            (e.first_day, e.last_day) = (String::new(), String::new());
        }
        (e.source, e.app) = match e.origin {
            Origin::Caught => (name(&e.source), name(&e.app)),
            Origin::Person => (String::new(), String::new()),
        };
        Some(e)
    }

    fn new(id: String, title: &str, when: When, now_ms: u64) -> Entry {
        let (all_day, start_ms, end_ms, first_day, last_day) = match when {
            When::Time { start_ms, end_ms } => (false, start_ms, end_ms, String::new(), String::new()),
            When::Days { first, last } => (true, 0, 0, first, last),
        };
        Entry {
            id,
            title: title.into(),
            all_day,
            start_ms,
            end_ms,
            first_day,
            last_day,
            origin: Origin::Person,
            source: String::new(),
            app: String::new(),
            recurring: false,
            state: EntryState::Shown,
            decided_ms: 0,
            changed_ms: now_ms,
        }
    }
}

impl Rows {
    fn put(&mut self, entry: Entry) {
        self.last_rev += 1;
        match self.entries.iter_mut().find(|(_, e)| e.id == entry.id) {
            Some(row) => *row = (self.last_rev, entry),
            None => self.entries.push((self.last_rev, entry)),
        }
    }

    fn get(&self, id: &str) -> Option<&Entry> {
        self.entries.iter().map(|(_, e)| e).find(|e| e.id == id)
    }

    /// The person hid an entry or brought it back, at `decided_ms`; for one that repeats that is said of all of them (Bert, 2026-12-25).
    fn decide(&mut self, id: &str, state: EntryState, decided_ms: u64) {
        let Some(one) = self.get(id).cloned() else { return };
        let caught = one.origin == Origin::Caught;
        let of_it = |e: &Entry| e.id == id || (caught && one.recurring && e.origin == Origin::Caught && e.source == one.source && same_title(&e.title, &one.title));
        let theirs: Vec<Entry> = self.entries.iter().map(|(_, e)| e).filter(|e| of_it(e) && (decided_ms, state) > (e.decided_ms, e.state)).cloned().collect();
        for e in theirs {
            self.put(Entry { state, decided_ms, ..e });
        }
        if caught {
            self.hides.retain(|h| h.source != one.source || !same_title(&h.title, &one.title));
            if state == EntryState::Hidden {
                self.hides.push(Hide { source: one.source, title: one.title, recurring: one.recurring });
                let extra = self.hides.len().saturating_sub(MAX_HIDES);
                self.hides.drain(..extra);
            }
        }
    }
}

impl Schedule {
    pub fn open(dir: &Path) -> io::Result<Schedule> {
        fs::create_dir_all(dir)?;
        let file = dir.join("schedule.json");
        let mut schedule = Schedule { file, book: new_book_name(), rows: Rows::default() };
        let text = match fs::read_to_string(&schedule.file) {
            Ok(text) => text,
            Err(e) if e.kind() == io::ErrorKind::NotFound => {
                schedule.write(&Rows::default())?;
                return Ok(schedule);
            }
            Err(e) if e.kind() == io::ErrorKind::InvalidData => String::new(),
            Err(e) => return Err(e),
        };
        match serde_json::from_str::<Kept>(&text) {
            Ok(kept) if kept.v == VERSION => {
                schedule.book = kept.book;
                schedule.rows.hides = kept.hides;
                for change in kept.entries.into_iter().filter_map(|v| serde_json::from_value::<EntryChange>(v).ok()) {
                    schedule.rows.entries.push((change.rev, change.entry));
                }
                schedule.rows.last_rev = schedule.rows.entries.iter().map(|(rev, _)| *rev).max().unwrap_or(0).max(kept.last_rev);
            }
            _ => {
                fs::rename(&schedule.file, schedule.file.with_extension("json.broken"))?;
                schedule.write(&Rows::default())?;
            }
        }
        Ok(schedule)
    }

    pub fn book(&self) -> &str {
        &self.book
    }

    fn write(&self, rows: &Rows) -> io::Result<()> {
        let mut entries = Vec::new();
        for (rev, entry) in &rows.entries {
            entries.push(serde_json::to_value(EntryChange { v: VERSION, entry: entry.clone(), rev: *rev }).map_err(io::Error::other)?);
        }
        let kept = Kept { v: VERSION, book: self.book.clone(), last_rev: rows.last_rev, entries, hides: rows.hides.clone() };
        let new = self.file.with_extension("new");
        let mut out = fs::File::create(&new)?;
        out.write_all(serde_json::to_string(&kept).map_err(io::Error::other)?.as_bytes())?;
        out.sync_all()?;
        fs::rename(&new, &self.file)
    }

    /// Takes the new rows once they are written; what is in memory and what is in the file are always the same.
    fn keep(&mut self, rows: Rows) -> io::Result<()> {
        if rows.last_rev != self.rows.last_rev || rows.hides != self.rows.hides || rows.entries.len() != self.rows.entries.len() {
            self.write(&rows)?;
            self.rows = rows;
        }
        Ok(())
    }

    /// Notes what was seen in one round. All of an app's findings come together: two meetings of one name on the screen at once are two, and one that shows at another time than
    /// before has moved. Returns how many entries are new or changed.
    pub fn note(&mut self, found: Vec<Caught>, now_ms: u64) -> usize {
        let mut rows = self.rows.clone();
        let mut done = 0;
        let mut seen: Vec<Entry> = Vec::new();
        for c in found {
            let mut e = Entry::new(String::new(), &c.title, c.when, now_ms);
            e.id = item_id(&c.source, &e.first_day, e.start_ms, &plain(&c.title));
            (e.origin, e.source, e.app, e.recurring) = (Origin::Caught, c.source, c.app, c.recurring);
            seen.extend(e.checked(now_ms));
        }
        for e in &seen {
            // a day is over somewhat later in the west than in UTC, and a call without a known end goes on for a while
            let more = match (e.all_day, e.end_ms) {
                (true, _) => 12 * HOUR_MS,
                (false, 0) => HOUR_MS,
                _ => 0,
            };
            if e.over_ms() + more <= now_ms || rows.hides.iter().any(|h| h.recurring && h.source == e.source && same_title(&h.title, &e.title)) {
                continue;
            }
            let of_name: Vec<&Entry> = rows.entries.iter().map(|(_, o)| o).filter(|o| same_title(&o.title, &e.title)).collect();
            let moved = |o: &Entry| {
                let near = !o.all_day && !e.all_day && o.start_ms.abs_diff(e.start_ms) < DAY_MS / 2;
                near && o.origin == Origin::Caught && o.source == e.source && !seen.iter().any(|s| s.same_start(o) && same_title(&s.title, &o.title))
            };
            let known = of_name.iter().copied().find(|o| o.same_start(e)).or_else(|| of_name.iter().copied().find(|o| moved(o)));
            let next = match known {
                // a time that has gone by with no end beside it is when something was sent or done, not an event ahead
                None if !e.all_day && e.end_ms == 0 && e.start_ms <= now_ms => continue,
                // one of the same name on another day is known: it repeats, whether the window says so or not
                None => {
                    let days: Vec<Entry> = of_name.iter().filter(|o| o.origin == Origin::Caught && o.source == e.source && !o.same_start(e)).map(|o| (*o).clone()).collect();
                    let recurring = e.recurring || days.iter().any(|o| o.start_ms.abs_diff(e.start_ms) >= DAY_MS / 2 || o.all_day);
                    if recurring {
                        for o in days.into_iter().filter(|o| !o.recurring) {
                            rows.put(Entry { recurring, changed_ms: now_ms, ..o });
                            done += 1;
                        }
                    }
                    Entry { recurring, ..e.clone() }
                }
                // another app's, or the person's own, of the same name and time: they have it already
                Some(o) if o.origin != Origin::Caught || o.source != e.source => continue,
                Some(o) => {
                    let end_ms = if e.end_ms == 0 && o.same_start(e) { o.end_ms } else { e.end_ms };
                    let next = Entry { start_ms: e.start_ms, end_ms, last_day: e.last_day.clone(), recurring: o.recurring || e.recurring, ..o.clone() };
                    if next.content() == o.content() {
                        continue;
                    }
                    next
                }
            };
            rows.put(Entry { changed_ms: now_ms, ..next });
            done += 1;
        }
        if self.keep(rows).is_ok() {
            done
        } else {
            0
        }
    }

    /// The person adds an entry; its id, or None when there is no title or no such time.
    pub fn add(&mut self, title: &str, when: When, now_ms: u64) -> Option<String> {
        let id = new_book_name(); // 128 bits of chance: the same thing asked for twice is two entries, on any device
        let entry = Entry::new(id.clone(), title, when, now_ms).checked(now_ms)?;
        let mut rows = self.rows.clone();
        rows.put(entry);
        self.keep(rows).ok().map(|()| id)
    }

    /// The person hides an entry, or brings it back; with one that repeats, all of them. False for one that is not there.
    pub fn set_hidden(&mut self, id: &str, hidden: bool, now_ms: u64) -> bool {
        let Some(old) = self.rows.get(id) else { return false };
        let state = if hidden { EntryState::Hidden } else { EntryState::Shown };
        if old.state == state {
            return true;
        }
        let of_name = self.rows.entries.iter().map(|(_, e)| e).filter(|e| e.source == old.source && same_title(&e.title, &old.title));
        let latest = of_name.map(|e| e.decided_ms).max().unwrap_or(0);
        let mut rows = self.rows.clone();
        rows.decide(id, state, now_ms.max(latest + 1));
        self.keep(rows).is_ok()
    }

    /// The titles of the last `n` caught entries the person hid, newest last: what the judge learns from.
    pub fn hidden_titles(&self, n: usize) -> Vec<String> {
        let skip = self.rows.hides.len().saturating_sub(n);
        self.rows.hides[skip..].iter().map(|h| h.title.clone()).collect()
    }

    /// What is shown and not over, in order. `today` is the person's own date and `midnight` gives the moment a date begins where they are.
    pub fn upcoming(&self, now_ms: u64, today: &str, midnight: &dyn Fn(&str) -> u64) -> Vec<Entry> {
        let ahead = |e: &Entry| match (e.all_day, e.end_ms) {
            (true, _) => e.last_day.as_str() >= today,
            (false, 0) => now_ms < e.start_ms + HOUR_MS,
            (false, end_ms) => now_ms < end_ms,
        };
        let shown = self.rows.entries.iter().map(|(_, e)| e).filter(|e| e.state == EntryState::Shown && ahead(e));
        let mut out: Vec<(u64, bool, Entry)> = shown.map(|e| (if e.all_day { midnight(&e.first_day) } else { e.start_ms }, !e.all_day, e.clone())).collect();
        out.sort_by(|a, b| (a.0, a.1, &a.2.title).cmp(&(b.0, b.1, &b.2.title)));
        out.into_iter().map(|(_, _, e)| e).collect()
    }

    /// The changes after revision `after`, oldest first; `limit` 0 means 100.
    pub fn since(&self, after: u64, limit: usize) -> EntryPage {
        let limit = if limit == 0 { 100 } else { limit.min(MAX_PAGE) };
        let mut all: Vec<&(u64, Entry)> = self.rows.entries.iter().filter(|(rev, _)| *rev > after).collect();
        all.sort_by_key(|(rev, _)| *rev);
        let has_more = all.len() > limit;
        let entries: Vec<EntryChange> = all.into_iter().take(limit).map(|(rev, e)| EntryChange { v: VERSION, entry: e.clone(), rev: *rev }).collect();
        EntryPage { book: self.book.clone(), next: entries.last().map_or(after, |c| c.rev), entries, has_more }
    }

    /// Takes in what a paired device sent. The person's Hide and what the entry says are settled apart, each by its own time, so a Hide on one device and a new time from the
    /// other both hold, whatever arrives first.
    pub fn apply(&mut self, entries: Vec<Entry>, now_ms: u64) -> Applied {
        let mut done = Applied::default();
        for entry in entries {
            let Some(entry) = entry.checked(now_ms) else {
                done.refused += 1;
                continue;
            };
            // this computer has forgotten it, and takes it back from nobody
            if entry.is_old(now_ms) {
                done.unchanged += 1;
                continue;
            }
            let mut rows = self.rows.clone();
            let count = match self.rows.get(&entry.id) {
                None => {
                    rows.put(Entry { state: EntryState::Shown, decided_ms: 0, ..entry.clone() });
                    &mut done.added
                }
                Some(here) => {
                    if (entry.changed_ms, entry.content()) > (here.changed_ms, here.content()) {
                        let (state, decided_ms, origin) = (here.state, here.decided_ms, here.origin);
                        rows.put(Entry { state, decided_ms, origin, source: here.source.clone(), app: here.app.clone(), ..entry.clone() });
                    }
                    &mut done.updated
                }
            };
            if rows.get(&entry.id).is_some_and(|e| (entry.decided_ms, entry.state) > (e.decided_ms, e.state)) {
                rows.decide(&entry.id, entry.state, entry.decided_ms);
            }
            if rows.last_rev == self.rows.last_rev {
                done.unchanged += 1;
            } else if self.keep(rows).is_ok() {
                *count += 1;
            } else {
                done.refused += 1;
            }
        }
        done
    }

    /// Removes what ended (or was hidden) more than seven days ago; returns how many.
    pub fn forget_old(&mut self, now_ms: u64) -> io::Result<usize> {
        let mut rows = self.rows.clone();
        rows.entries.retain(|(_, e)| !e.is_old(now_ms));
        let gone = self.rows.entries.len() - rows.entries.len();
        self.keep(rows)?;
        Ok(gone)
    }
}
