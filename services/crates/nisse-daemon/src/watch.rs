// SPDX-License-Identifier: GPL-2.0-or-later
//! Reading the windows of the watched apps (N-940): every 30 seconds the daemon reads the text of each listed app's windows, and when the text changed asks a model for one
//! line (who, and what) and adds it to New Messages. Only listed apps are read (`nisse_inbox::watchlist::read_watched`), and only while the mode below allows it.
use std::collections::HashMap;

use nisse_inbox::watchlist::{read_watched, WatchList, WindowReader};
use nisse_inbox::{day_of, item_id, Item, Kind, State, Store};
use nisse_screen::frame::{changed_fraction, is_blank, png_encode, shrink, Frame};

use crate::window_picture::Camera;

/// Turns the text of a window into the line an item shows. The real one asks a model; tests answer with the first sentence.
pub trait Summarizer {
    /// (sender, one line) for the text, or None when there is nothing worth an item.
    fn summarize(&self, app_id: &str, text: &str) -> Option<(String, String)>;
}

/// What was last seen per app, so unchanged text is not read twice. A restart forgets it; the item ids (same app, sender and line on the same day) keep the store from
/// holding the same line again.
#[derive(Default)]
pub struct PollState {
    seen: HashMap<String, u64>,
    /// The apps that gave no text worth reading in the last round: a picture may (N-940f).
    wordless: Vec<String>,
    pictures: HashMap<String, Frame>,
    /// The text of every listed app in this round, for whoever has another question about it (the Schedule box).
    pub texts: Vec<(String, String)>,
}

/// Less text than this is a window's title and nothing of what is in it.
const WORTH_READING: usize = 80;

fn fingerprint(text: &str) -> u64 {
    // FNV-1a, enough to tell two window texts apart
    let mut h: u64 = 0xcbf29ce484222325;
    for b in text.bytes() {
        h ^= u64::from(b);
        h = h.wrapping_mul(0x100000001b3);
    }
    h
}

/// What was found in a window: the app, who, and one line.
pub type Found = (String, String, String);

/// Adds what was found as items; returns how many are new. Apart from the reading, because a model may think for minutes and the store must not be locked meanwhile (the shell
/// waits for it).
pub fn note_all(store: &mut Store, found: Vec<Found>, now_ms: u64) -> usize {
    let mut added = 0;
    for (app, sender, line) in found {
        let line: String = line.chars().take(160).collect();
        if line.trim().is_empty() {
            continue;
        }
        // the id leaves out the minute, so a restart on the same day does not add the same line again
        let id = item_id(&app, &sender, day_of(now_ms), &line);
        added += usize::from(store.add(Item { id, source: app, sender, summary: line, at_ms: now_ms, state: State::New, kind: Kind::Message, decided_ms: 0, label: None }));
    }
    added
}

/// Reads a picture of a window. The real one is a vision model on this computer.
pub trait PictureReader {
    /// (sender, one line) for what the picture shows, or None when there is nothing worth an item.
    fn read_picture(&self, app_id: &str, png: &[u8]) -> Option<(String, String)>;
}

/// The longer edge of the picture the model gets: small text is still legible, and a larger one costs a small computer minutes.
const PICTURE_EDGE: u32 = 1120;
/// The longer edge of what is kept to see whether a window changed, and the share of it that has to: one new line of a chat does, a blinking cursor does not.
const TRACE_EDGE: u32 = 160;
const CHANGED: f64 = 0.002;

/// The second half of a round (N-940f): the apps that gave no text have their window looked at instead, when it changed since the last look. `is_calendar` sees each picture
/// first: what is planned in a calendar is for the Schedule, and a small model makes messages of it that are not there. None is for no answer: the window is then looked at again
/// in the next round, changed or not.
pub fn look_once(camera: &dyn Camera, eye: &dyn PictureReader, state: &mut PollState, is_calendar: &mut dyn FnMut(&str, &[u8]) -> Option<bool>) -> Vec<Found> {
    let mut found = Vec::new();
    for app in state.wordless.clone() {
        let Some(frame) = camera.picture(&app).filter(|f| !is_blank(f)) else { continue };
        let trace = shrink(&frame, TRACE_EDGE);
        if state.pictures.get(&app).is_some_and(|old| changed_fraction(old, &trace) < CHANGED) {
            continue;
        }
        state.pictures.insert(app.clone(), trace);
        let Ok(png) = png_encode(&shrink(&frame, PICTURE_EDGE)) else { continue };
        match is_calendar(&app, &png) {
            Some(false) => {}
            Some(true) => continue,
            None => {
                state.pictures.remove(&app);
                continue;
            }
        }
        if let Some((sender, line)) = eye.read_picture(&app, &png) {
            found.push((app, sender, line));
        }
    }
    found
}

/// What the packed-in model needs to read a picture beside what is running, in kilobytes: 2.75 GB at its highest. With less (a 4 GB computer with a browser open, measured
/// 2026-12-26) the computer swaps until its swap is full, and is of no use to anybody for ten minutes.
const PICTURE_ROOM_KB: u64 = 3_000_000;

/// Whether there is room to read a picture: `meminfo` is /proc/meminfo, and `model_bytes` what the model's service has already, which is free for it to use. Yes when the numbers
/// cannot be read.
pub fn room_for_a_picture(meminfo: &str, model_bytes: u64) -> bool {
    let available = meminfo.lines().find_map(|l| l.strip_prefix("MemAvailable:")?.trim().strip_suffix("kB")?.trim().parse::<u64>().ok());
    available.is_none_or(|kb| kb + model_bytes / 1024 >= PICTURE_ROOM_KB)
}

/// The same, for this computer now.
pub fn has_room_for_a_picture() -> bool {
    let model = std::fs::read_to_string("/sys/fs/cgroup/system.slice/nisse-local-model.service/memory.current").ok().and_then(|t| t.trim().parse().ok()).unwrap_or(0);
    room_for_a_picture(&std::fs::read_to_string("/proc/meminfo").unwrap_or_default(), model)
}

/// The question to the model for the picture of one window; the answer has the form of `summary_prompt`'s.
pub fn picture_prompt(app_id: &str) -> String {
    format!(
        "This is the window of the application {app_id}. Read it. Say whether anything in it needs the person's attention (a message to answer, a request, a deadline, an event). \
Reply with exactly one line in the form SENDER | LINE: who it is from (or the app's name) and one plain sentence of at most 20 words. If nothing needs attention, reply NONE."
    )
}

/// One round: reads the listed apps and summarizes the ones whose text changed, except a calendar's.
pub fn read_once(list: &WatchList, reader: &dyn WindowReader, summarizer: &dyn Summarizer, state: &mut PollState, is_calendar: &dyn Fn(&str) -> bool) -> Vec<Found> {
    let mut found = Vec::new();
    state.wordless = list.list();
    state.texts.clear();
    for (app, text) in read_watched(list, reader) {
        let worth_reading = text.chars().count() >= WORTH_READING;
        if worth_reading {
            state.wordless.retain(|a| *a != app);
        }
        state.texts.push((app.clone(), text.clone()));
        let print = fingerprint(&text);
        if state.seen.get(&app) == Some(&print) {
            continue;
        }
        state.seen.insert(app.clone(), print);
        // of a title alone a small model makes something up; the picture has more to say
        if !worth_reading || is_calendar(&text) {
            continue;
        }
        if let Some((sender, line)) = summarizer.summarize(&app, &text) {
            found.push((app, sender, line));
        }
    }
    found
}

/// How good the local model on this computer is for reading windows.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum LocalModel {
    /// Big enough to read quickly (the same test as "this model may use tools").
    Capable,
    /// One runs, but it is small and slow.
    Slow,
    /// None is installed.
    None,
}

/// The person's answer to "may a cloud AI read the windows you watch?", asked once.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum CloudChoice {
    Unasked,
    Yes,
    No,
}

/// Which model reads, if any.
#[derive(Debug, Clone, Copy, PartialEq)]
pub enum ReadMode {
    /// The local model, every 30 seconds.
    Local,
    /// A cloud AI (the person said yes), every 30 seconds.
    Cloud,
    /// A small local model, slowly (the person said no to the cloud).
    SlowLocal,
    /// A small computer and the question has not been asked yet: nothing is read until it is.
    AskFirst,
    /// Nothing is read; notifications are all New Messages gets.
    Off,
}

impl ReadMode {
    pub fn reads(self) -> bool {
        matches!(self, ReadMode::Local | ReadMode::Cloud | ReadMode::SlowLocal)
    }

    pub fn interval_secs(self) -> u64 {
        match self {
            ReadMode::SlowLocal => 300,
            _ => 30,
        }
    }

    pub fn as_str(self) -> &'static str {
        match self {
            ReadMode::Local => "local",
            ReadMode::Cloud => "cloud",
            ReadMode::SlowLocal => "slow-local",
            ReadMode::AskFirst => "ask",
            ReadMode::Off => "off",
        }
    }
}

/// The rule for who reads (design 2026-12-23): a capable local model always; otherwise a cloud AI only after a yes; with no answer yet, nothing until the person is asked once;
/// after a no, whatever local model runs, slowly, and with none, notifications only.
pub fn decide_mode(local: LocalModel, choice: CloudChoice) -> ReadMode {
    match (local, choice) {
        (LocalModel::Capable, _) => ReadMode::Local,
        (_, CloudChoice::Yes) => ReadMode::Cloud,
        (_, CloudChoice::Unasked) => ReadMode::AskFirst,
        (LocalModel::Slow, CloudChoice::No) => ReadMode::SlowLocal,
        (LocalModel::None, CloudChoice::No) => ReadMode::Off,
    }
}

/// The question to the model for one window: who, and one line, or NONE. The window text is cut so a huge document costs little.
pub fn summary_prompt(app_id: &str, text: &str) -> String {
    let text: String = text.chars().take(6000).collect();
    format!(
        "Here is the text now shown in the windows of the application {app_id}. Say whether anything in it needs the person's attention (a message to answer, a request, a \
deadline, an event). Reply with exactly one line in the form SENDER | LINE: who it is from (or the app's name) and one plain sentence of at most 20 words. If nothing needs \
attention, reply NONE.\n\n{text}"
    )
}

/// Reads a model's answer to `summary_prompt`: (sender, line), or None for NONE and for anything not in the form.
pub fn parse_summary(answer: &str) -> Option<(String, String)> {
    let line = answer.lines().map(str::trim).find(|l| !l.is_empty() && !l.starts_with("```"))?;
    // a small model may copy the form in front of its answer (the packed-in one did, on a live system): "SENDER | LINE: Dana | ..."
    let form = "sender | line";
    let line = match line.get(..form.len()) {
        Some(start) if start.eq_ignore_ascii_case(form) => line[form.len()..].trim_start_matches([':', '|', ' ']),
        _ => line,
    };
    let (sender, text) = line.split_once('|')?;
    let (sender, text) = (sender.trim(), text.trim());
    if sender.is_empty() || text.is_empty() || sender.eq_ignore_ascii_case("none") {
        return None;
    }
    Some((sender.chars().take(60).collect(), text.chars().take(160).collect()))
}

/// The person's answer about cloud reading, from its file; anything but a plain yes or no is not an answer.
pub fn read_choice(file: &std::path::Path) -> CloudChoice {
    match std::fs::read_to_string(file).map(|t| t.trim().to_string()).as_deref() {
        Ok("yes") => CloudChoice::Yes,
        Ok("no") => CloudChoice::No,
        _ => CloudChoice::Unasked,
    }
}

pub fn write_choice(file: &std::path::Path, choice: CloudChoice) -> std::io::Result<()> {
    if let Some(dir) = file.parent() {
        std::fs::create_dir_all(dir)?;
    }
    let word = match choice {
        CloudChoice::Yes => "yes",
        CloudChoice::No => "no",
        CloudChoice::Unasked => return std::fs::remove_file(file).or_else(|e| if e.kind() == std::io::ErrorKind::NotFound { Ok(()) } else { Err(e) }),
    };
    std::fs::write(file, word)
}
